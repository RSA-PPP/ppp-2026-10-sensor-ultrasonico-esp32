#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "driver/ledc.h"
#include "driver/adc.h"
#include "esp_rom_sys.h"
#include <math.h>

// Pines del adaptador ESP32-S3
constexpr gpio_num_t PIN_TX = GPIO_NUM_18;
constexpr int PIN_RX = 7;       // GPIO7 = ADC1_CH6 en ESP32-S3
constexpr int PIN_TEMP = 4;     // DS18B20, bus 1-Wire

// Parametros del transductor y de la captura
constexpr uint32_t TX_HZ = 40000;
// Mas energia para ayudar a detectar ecos debiles a distancia media.
constexpr uint8_t TX_CYCLES = 16;
// Ignora el acoplamiento inicial antes de empezar a escuchar.
constexpr uint32_t BLANKING_US = 1100;
// Evita aceptar la recuperacion/ringing inmediato del receptor justo al
// terminar el blanking; el eco medido a 20 cm empieza desde ~1212 us.
constexpr uint32_t MIN_ECHO_TOF_US = 1260;
constexpr uint32_t MAX_TOF_US = 12000;  // Alcance teorico aproximado: 2 m
// La captura ya escucha hasta 12 ms por disparo; una pausa corta separa los
// pulsos sin añadir 55 ms de espera innecesaria entre cada uno.
constexpr uint32_t SHOT_PAUSE_MS = 15;
constexpr int UMBRAL_MIN_ADC = 80;
constexpr int ENVELOPE_WINDOW_SAMPLES = 4;
constexpr int MIN_ENVELOPE_P2P_ADC = 145;
constexpr int MIN_ENVELOPE_WINDOWS = 2;
// El eco puede tener valles breves entre ciclos; agruparlos evita que el
// detector confunda un lóbulo posterior del mismo paquete con otro eco.
constexpr int MAX_ECHO_GAP_WINDOWS = 6;
constexpr int STARTUP_REJECT_SAMPLES = 2;
constexpr int OFFSET_TOF_US = 0; // Calibrar con una distancia conocida si hace falta
constexpr int NUM_SHOTS = 7;
constexpr int MIN_VALID_SHOTS = 4;
// En adquisicion inicial se admite 4/7 solo si el mismo grupo reaparece en
// dos tandas consecutivas; despues se usa seguimiento anclado.
constexpr int MIN_INITIAL_CLUSTER_SHOTS = 4;
constexpr int INITIAL_CONFIRMATION_BATCHES = 2;
constexpr int MIN_CONSENSUS_SHOTS = 5;
// Consenso estrecho: 35 mm permitia mezclar los dos paquetes observados a
// 40 cm (aprox. 2.4 ms y 2.55 ms). A 25 C, 18 mm equivalen a unos 104 us:
// conserva la variacion de cada grupo sin unir esos ecos alternativos.
constexpr float MAX_CONSENSUS_SPREAD_MM = 18.0f;
constexpr int TRACK_MIN_CONSENSUS_SHOTS = 4;
// Seguimiento estricto dentro de cada punto; despues de R se permite una
// transicion de hasta 90 mm para pasar al siguiente punto de calibracion.
constexpr float MAX_TRACK_DELTA_MM = 30.0f;
constexpr float MAX_REACQUIRE_DELTA_MM = 90.0f;
constexpr int AUTO_REACQUIRE_AFTER_INVALID_BATCHES = 2;
constexpr int FILTER_WINDOW = 3;
constexpr uint32_t TRACE_RATE_HZ = 80000;
constexpr size_t TRACE_DMA_BYTES = 4096;
// Calibracion lineal con ecos principales medidos en referencias de 20, 30 y 40 cm:
// RAW aproximado 224.8, 331.0 y 438.9 mm, respectivamente.
constexpr float CAL_SCALE = 0.9339f;
constexpr float CAL_OFFSET_MM = -9.65f;
// Correccion local obtenida al repetir la prueba a 25 cm. Los puntos de
// 20 y 30 cm quedan anclados a la calibracion lineal original.
constexpr float CAL_LOCAL_START_MM = 224.9f;  // referencia de 20 cm
constexpr float CAL_LOCAL_PEAK_MM = 261.6f;   // eco repetido a 25 cm
constexpr float CAL_LOCAL_END_MM = 333.0f;    // referencia de 30 cm
constexpr float CAL_LOCAL_CORRECTION_MM = 15.4f;

float distanceHistory[FILTER_WINDOW];
int distanceHistoryCount = 0;
int distanceHistoryNext = 0;
float lastConsensusRawMm = 0.0f;
bool hasLastConsensusRaw = false;
bool allowRangeTransition = false;
int consecutiveInvalidBatches = 0;
float acquisitionCandidateRawMm = 0.0f;
int acquisitionCandidateBatches = 0;

OneWire oneWire(PIN_TEMP);
DallasTemperature tempSensor(&oneWire);

struct EchoResult {
    bool valid;
    uint32_t tofUs;
    int peak;
    int threshold;
};

bool configureTransmitter() {
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_8_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = TX_HZ;
    timer.clk_cfg = LEDC_AUTO_CLK;
    if (ledc_timer_config(&timer) != ESP_OK) return false;

    ledc_channel_config_t channel = {};
    channel.gpio_num = PIN_TX;
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = LEDC_CHANNEL_0;
    channel.intr_type = LEDC_INTR_DISABLE;
    channel.timer_sel = LEDC_TIMER_0;
    channel.duty = 0;
    channel.hpoint = 0;
    return ledc_channel_config(&channel) == ESP_OK;
}

void transmitBurst() {
    const uint32_t burstUs = (TX_CYCLES * 1000000UL) / TX_HZ;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 128);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    esp_rom_delay_us(burstUs);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    digitalWrite((int)PIN_TX, LOW);
}

void measureBaseline(int &baseline, int &threshold) {
    constexpr int N = 64;
    uint32_t sum = 0;
    for (int i = 0; i < N; ++i) {
        sum += analogRead(PIN_RX);
        esp_rom_delay_us(8);
    }
    baseline = (int)(sum / N);

    uint32_t squaredError = 0;
    for (int i = 0; i < N; ++i) {
        const int error = analogRead(PIN_RX) - baseline;
        squaredError += (uint32_t)(error * error);
        esp_rom_delay_us(8);
    }
    const int noiseRms = (int)sqrtf((float)squaredError / N);
    // RX2/ADC_IN llega atenuada por el adaptador; el piso se adapta al ruido
    // medido sin disparo para no perder ecos de menor amplitud.
    threshold = max(UMBRAL_MIN_ADC, noiseRms * 4 + 20);
}

EchoResult measureOneEcho() {
    EchoResult result = {false, 0, 0, UMBRAL_MIN_ADC};
    int baseline = 0;
    int threshold = UMBRAL_MIN_ADC;
    measureBaseline(baseline, threshold);
    result.threshold = threshold;

    // Captura toda la ventana con el ADC DMA. A 80 kS/s se obtienen 12.5 us
    // entre muestras; se busca la primera ventana coherente tras el blanking,
    // no el paquete tardio de mayor amplitud.
    adc_digi_init_config_t init = {};
    init.max_store_buf_size = TRACE_DMA_BYTES;
    init.conv_num_each_intr = 256;
    init.adc1_chan_mask = 1U << ADC1_CHANNEL_6;
    init.adc2_chan_mask = 0;

    adc_digi_pattern_config_t pattern = {};
    pattern.atten = ADC_ATTEN_DB_12;
    pattern.channel = ADC1_CHANNEL_6;
    pattern.unit = 0; // ADC_NUM_1 en la API DMA heredada de ESP-IDF 4.4
    pattern.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;

    adc_digi_configuration_t config = {};
    config.conv_limit_en = false;
    config.pattern_num = 1;
    config.adc_pattern = &pattern;
    config.sample_freq_hz = TRACE_RATE_HZ;
    config.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    config.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;

    esp_err_t err = adc_digi_initialize(&init);
    if (err == ESP_OK) err = adc_digi_controller_configure(&config);
    if (err != ESP_OK) {
        adc_digi_deinitialize();
        return result;
    }

    static uint8_t dmaData[TRACE_DMA_BYTES];
    uint32_t bytesRead = 0;
    err = adc_digi_start();
    if (err == ESP_OK) {
        const uint32_t shotStart = micros();
        transmitBurst();
        while ((uint32_t)(micros() - shotStart) < MAX_TOF_US) {
            esp_rom_delay_us(10);
        }
        adc_digi_stop();
        err = adc_digi_read_bytes(dmaData, sizeof(dmaData), &bytesRead, 20);
    }
    adc_digi_deinitialize();
    if (err != ESP_OK) return result;

    const adc_digi_output_data_t *samples =
        (const adc_digi_output_data_t *)dmaData;
    const int count = min((int)(bytesRead / sizeof(adc_digi_output_data_t)),
                          (int)(sizeof(dmaData) / sizeof(adc_digi_output_data_t)));
    const uint32_t listenStartUs = max(BLANKING_US, MIN_ECHO_TOF_US);
    // Redondear hacia arriba: con division entera por truncamiento, 1260 us
    // se convertia en la muestra de 1250 us y aceptaba cruces anteriores.
    const int firstIndex = (int)(((uint64_t)listenStartUs * TRACE_RATE_HZ +
                                  999999ULL) / 1000000ULL);
    int maxObserved = 0;
    for (int i = 0; i < count; ++i) {
        const int amplitude = abs((int)samples[i].type2.data - baseline);
        if (amplitude > maxObserved) maxObserved = amplitude;
    }
    result.peak = maxObserved;

    int envelopeWindows = 0;
    int envelopeStartIndex = 0;
    int envelopeGapWindows = 0;
    int envelopePeak = 0;
    bool envelopeConfirmed = false;
    const int envelopeThreshold = max(MIN_ENVELOPE_P2P_ADC, threshold + threshold / 2);
    for (int end = max(firstIndex + ENVELOPE_WINDOW_SAMPLES - 1,
                       ENVELOPE_WINDOW_SAMPLES - 1);
         end < count; ++end) {
        int windowMin = 4095;
        int windowMax = 0;
        int windowPeak = 0;
        for (int j = end - ENVELOPE_WINDOW_SAMPLES + 1; j <= end; ++j) {
            const int sample = samples[j].type2.data;
            if (sample < windowMin) windowMin = sample;
            if (sample > windowMax) windowMax = sample;
            const int amplitude = abs(sample - baseline);
            if (amplitude > windowPeak) windowPeak = amplitude;
        }

        const bool active = (windowMax - windowMin) >= envelopeThreshold;
        // Pico a pico detecta la envolvente aunque la portadora cambie de
        // polaridad. Tras confirmar el paquete, tolera valles breves para no
        // desplazar el TOF a un lóbulo posterior de la misma ráfaga.
        if (active) {
            if (envelopeWindows == 0 && !envelopeConfirmed) {
                envelopeStartIndex = end - ENVELOPE_WINDOW_SAMPLES + 1;
            }
            ++envelopeWindows;
            envelopeGapWindows = 0;
            envelopePeak = max(envelopePeak, windowPeak);
            if (!envelopeConfirmed && envelopeWindows >= MIN_ENVELOPE_WINDOWS) {
                envelopeConfirmed = true;
                // Si la actividad ya estaba presente en el límite de escucha,
                // el inicio está censurado. Descarta esa ráfaga completa.
                if (envelopeStartIndex <= firstIndex + STARTUP_REJECT_SAMPLES) {
                    envelopeWindows = 0;
                    envelopeGapWindows = 0;
                    envelopePeak = 0;
                    envelopeConfirmed = false;
                    continue;
                }
            }
        } else {
            if (envelopeConfirmed) {
                ++envelopeGapWindows;
                if (envelopeGapWindows > MAX_ECHO_GAP_WINDOWS) {
                    result.valid = true;
                    result.tofUs = (uint32_t)((uint64_t)envelopeStartIndex *
                                              1000000ULL / TRACE_RATE_HZ);
                    result.peak = envelopePeak;
                    return result;
                }
            } else {
                envelopeWindows = 0;
                envelopePeak = 0;
            }
        }
    }
    if (envelopeConfirmed && envelopeStartIndex > firstIndex + STARTUP_REJECT_SAMPLES) {
        result.valid = true;
        result.tofUs = (uint32_t)((uint64_t)envelopeStartIndex *
                                  1000000ULL / TRACE_RATE_HZ);
        result.peak = envelopePeak;
    }
    return result;
}

float median(float values[], int count) {
    for (int i = 0; i < count - 1; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (values[j] < values[i]) {
                const float temp = values[i];
                values[i] = values[j];
                values[j] = temp;
            }
        }
    }
    return values[count / 2];
}

bool robustShotMedian(float distances[], float tofs[], int count,
                      float &distanceOut, float &tofOut, int &acceptedOut) {
    float sortedDistances[NUM_SHOTS];
    for (int i = 0; i < count; ++i) sortedDistances[i] = distances[i];
    // Encontrar el grupo mas numeroso en una banda estrecha. El MAD anterior
    // podia crecer cuando coexistian ecos directos y reflexiones, aceptando
    // ambas distancias en un mismo consenso.
    for (int i = 0; i < count - 1; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (sortedDistances[j] < sortedDistances[i]) {
                const float temp = sortedDistances[i];
                sortedDistances[i] = sortedDistances[j];
                sortedDistances[j] = temp;
            }
        }
    }

    int bestStart = 0;
    int bestCount = 0;
    for (int start = 0; start < count; ++start) {
        int end = start;
        while (end < count &&
               sortedDistances[end] - sortedDistances[start] <= MAX_CONSENSUS_SPREAD_MM) {
            ++end;
        }
        if (end - start > bestCount) {
            bestStart = start;
            bestCount = end - start;
        }
    }

    int selectedStart = bestStart;
    int selectedCount = bestCount;
    int selectedMinimum = MIN_INITIAL_CLUSTER_SHOTS;
    bool foundTrackedCluster = false;
    if (hasLastConsensusRaw) {
        const float maxTrackDelta = allowRangeTransition
                                        ? MAX_REACQUIRE_DELTA_MM
                                        : MAX_TRACK_DELTA_MM;
        float nearestDelta = maxTrackDelta + 1.0f;
        for (int start = 0; start < count; ++start) {
            int end = start;
            while (end < count &&
                   sortedDistances[end] - sortedDistances[start] <= MAX_CONSENSUS_SPREAD_MM) {
                ++end;
            }
            const int clusterCount = end - start;
            if (clusterCount < TRACK_MIN_CONSENSUS_SHOTS) continue;

            float clusterValues[NUM_SHOTS];
            for (int i = 0; i < clusterCount; ++i) {
                clusterValues[i] = sortedDistances[start + i];
            }
            const float clusterMedian = median(clusterValues, clusterCount);
            const float delta = fabsf(clusterMedian - lastConsensusRawMm);
            if (delta <= maxTrackDelta && delta < nearestDelta) {
                nearestDelta = delta;
                selectedStart = start;
                selectedCount = clusterCount;
                selectedMinimum = TRACK_MIN_CONSENSUS_SHOTS;
                foundTrackedCluster = true;
            }
        }
        // Una vez fijada la distancia, no caer a otro grupo remoto (por
        // ejemplo, ringing a ~1.3 ms). El usuario puede enviar R para volver
        // a adquirir al cambiar el blanco de distancia.
        if (!foundTrackedCluster) {
            acceptedOut = bestCount;
            return false;
        }
    }

    if (selectedCount < selectedMinimum) {
        acceptedOut = bestCount;
        return false;
    }

    const float clusterMin = sortedDistances[selectedStart];
    const float clusterMax = sortedDistances[selectedStart + selectedCount - 1];

    float inlierDistances[NUM_SHOTS];
    float inlierTofs[NUM_SHOTS];
    acceptedOut = 0;
    for (int i = 0; i < count; ++i) {
        if (distances[i] >= clusterMin && distances[i] <= clusterMax) {
            inlierDistances[acceptedOut] = distances[i];
            inlierTofs[acceptedOut] = tofs[i];
            ++acceptedOut;
        }
    }
    if (acceptedOut < selectedMinimum) return false;

    distanceOut = median(inlierDistances, acceptedOut);
    tofOut = median(inlierTofs, acceptedOut);
    return true;
}

float smoothDistance(float currentMm) {
    // Mediana móvil simple: elimina picos aislados sin bloquear un cambio real.
    distanceHistory[distanceHistoryNext] = currentMm;
    distanceHistoryNext = (distanceHistoryNext + 1) % FILTER_WINDOW;
    if (distanceHistoryCount < FILTER_WINDOW) ++distanceHistoryCount;

    float recent[FILTER_WINDOW];
    for (int i = 0; i < distanceHistoryCount; ++i) recent[i] = distanceHistory[i];
    return median(recent, distanceHistoryCount);
}

float calibrateDistanceMm(float rawMm) {
    float correctionMm = 0.0f;
    if (rawMm > CAL_LOCAL_START_MM && rawMm <= CAL_LOCAL_PEAK_MM) {
        const float fraction = (rawMm - CAL_LOCAL_START_MM) /
                              (CAL_LOCAL_PEAK_MM - CAL_LOCAL_START_MM);
        correctionMm = fraction * CAL_LOCAL_CORRECTION_MM;
    } else if (rawMm > CAL_LOCAL_PEAK_MM && rawMm < CAL_LOCAL_END_MM) {
        const float fraction = (CAL_LOCAL_END_MM - rawMm) /
                              (CAL_LOCAL_END_MM - CAL_LOCAL_PEAK_MM);
        correctionMm = fraction * CAL_LOCAL_CORRECTION_MM;
    }
    float rangeCorrectionMm = 0.0f;
    // Recalibracion local para el detector por inicio de paquete: las nuevas
    // referencias dieron RAW=296.7 mm a 30 cm, RAW=370..381 mm a 35 cm y
    // RAW~439 mm a 40 cm. Mantiene intacta la referencia local de 25 cm y
    // vuelve gradualmente a cero antes de la referencia de 40 cm.
    if (rawMm > CAL_LOCAL_PEAK_MM && rawMm <= 296.7f) {
        const float fraction = (rawMm - CAL_LOCAL_PEAK_MM) /
                               (296.7f - CAL_LOCAL_PEAK_MM);
        rangeCorrectionMm = fraction * 24.8f;
    } else if (rawMm > 296.7f && rawMm <= 370.0f) {
        const float fraction = (rawMm - 296.7f) / (370.0f - 296.7f);
        rangeCorrectionMm = 24.8f + fraction * (14.1f - 24.8f);
    } else if (rawMm > 370.0f && rawMm <= 381.0f) {
        const float fraction = (rawMm - 370.0f) / (381.0f - 370.0f);
        rangeCorrectionMm = 14.1f + fraction * (3.9f - 14.1f);
    } else if (rawMm > 381.0f && rawMm < 439.0f) {
        const float fraction = (439.0f - rawMm) / (439.0f - 381.0f);
        rangeCorrectionMm = fraction * 3.9f;
    }
    return rawMm * CAL_SCALE + CAL_OFFSET_MM + correctionMm + rangeCorrectionMm;
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    pinMode((int)PIN_TX, OUTPUT);
    digitalWrite((int)PIN_TX, LOW);
    pinMode(PIN_RX, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_RX, ADC_11db);

    tempSensor.begin();
    tempSensor.setResolution(10);
    tempSensor.setWaitForConversion(false);
    tempSensor.requestTemperatures();

    configureTransmitter();
}

void loop() {
    while (Serial.available() > 0) {
        const char command = (char)Serial.read();
        if (command == 'R' || command == 'r') {
            // Reinicia solo el suavizado. Conserva la ultima distancia valida
            // como ancla para adquirir el siguiente punto sin caer al eco
            // alternativo lejano observado en las pruebas a 40 cm.
            distanceHistoryCount = 0;
            distanceHistoryNext = 0;
            allowRangeTransition = hasLastConsensusRaw;
            consecutiveInvalidBatches = 0;
            acquisitionCandidateBatches = 0;
        }
        if (command == 'N' || command == 'n') {
            hasLastConsensusRaw = false;
            allowRangeTransition = false;
            consecutiveInvalidBatches = 0;
            acquisitionCandidateBatches = 0;
            distanceHistoryCount = 0;
            distanceHistoryNext = 0;
        }
    }

    const float measuredTempC = tempSensor.getTempCByIndex(0);
    const bool tempValid = measuredTempC != DEVICE_DISCONNECTED_C &&
                           measuredTempC > -10.0f && measuredTempC < 85.0f;
    tempSensor.requestTemperatures();
    const float tempC = tempValid ? measuredTempC : 20.0f;
    const float soundSpeedMps = 331.45f * sqrtf(1.0f + tempC / 273.15f);

    float distancesMm[NUM_SHOTS];
    float tofValuesUs[NUM_SHOTS];
    int validShots = 0;

    for (int i = 0; i < NUM_SHOTS; ++i) {
        const EchoResult echo = measureOneEcho();

        if (echo.valid && echo.tofUs > (uint32_t)OFFSET_TOF_US) {
            const float netTimeUs = (float)(echo.tofUs - OFFSET_TOF_US);
            tofValuesUs[validShots] = (float)echo.tofUs;
            distancesMm[validShots] = netTimeUs * soundSpeedMps * 0.0005f;
            ++validShots;
        }
        delay(SHOT_PAUSE_MS);
    }

    float rawDistanceMm = 0.0f;
    float medianTofUs = 0.0f;
    int acceptedShots = 0;
    if (validShots >= MIN_VALID_SHOTS &&
        robustShotMedian(distancesMm, tofValuesUs, validShots,
                         rawDistanceMm, medianTofUs, acceptedShots)) {
        if (!hasLastConsensusRaw) {
            if (acquisitionCandidateBatches > 0 &&
                fabsf(rawDistanceMm - acquisitionCandidateRawMm) <= MAX_TRACK_DELTA_MM) {
                acquisitionCandidateRawMm =
                    (acquisitionCandidateRawMm + rawDistanceMm) * 0.5f;
                ++acquisitionCandidateBatches;
            } else {
                acquisitionCandidateRawMm = rawDistanceMm;
                acquisitionCandidateBatches = 1;
            }
            if (acquisitionCandidateBatches < INITIAL_CONFIRMATION_BATCHES) return;
        }
        lastConsensusRawMm = rawDistanceMm;
        hasLastConsensusRaw = true;
        allowRangeTransition = false;
        consecutiveInvalidBatches = 0;
        acquisitionCandidateBatches = 0;
        const float calibratedDistanceMm = calibrateDistanceMm(rawDistanceMm);
        const float filteredDistanceMm = smoothDistance(calibratedDistanceMm);
        Serial.printf("Distancia: %.2f cm | Temperatura: ",
                      filteredDistanceMm / 10.0f);
        if (tempValid) Serial.printf("%.2f C\n", measuredTempC);
        else Serial.println("ERROR");
    } else {
        if (!hasLastConsensusRaw) acquisitionCandidateBatches = 0;
        if (hasLastConsensusRaw) {
            ++consecutiveInvalidBatches;
            if (consecutiveInvalidBatches >= AUTO_REACQUIRE_AFTER_INVALID_BATCHES) {
                // Amplia la busqueda automaticamente si el eco seguido deja
                // de producir un consenso, sin requerir que se envie R.
                allowRangeTransition = true;
            }
        }
    }
}

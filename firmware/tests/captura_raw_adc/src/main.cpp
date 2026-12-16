#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "driver/ledc.h"
#if __has_include("esp_adc/adc_continuous.h")
#define USE_ADC_CONTINUOUS_V2 1
#include "esp_adc/adc_continuous.h"
#else
#define USE_ADC_CONTINUOUS_V2 0
#include "driver/adc.h"
#endif
#include "esp_rom_sys.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// Pines del adaptador ESP32-S3 (consistentes con docs/hardware/pinout_dspic_esp32.md)
constexpr gpio_num_t PIN_TX = GPIO_NUM_18;
constexpr int PIN_RX = 7;    // GPIO7 = ADC1_CHANNEL_6 en ESP32-S3
constexpr int PIN_TEMP = 4;  // DS18B20, bus 1-Wire

// Parametros de excitacion y muestreo crudo
constexpr uint32_t TX_HZ = 40000;
constexpr uint32_t TRACE_RATE_HZ = 80000;        // dt = 12.5 us
constexpr int NUM_SAMPLES = 400;                 // Ventana exacta de 5.0 ms
constexpr uint32_t CAPTURE_WAIT_US = 6000;       // 6.0 ms -> garantiza >= 448 muestras en DMA
constexpr size_t TRACE_DMA_BYTES = 4096;         // 1024 muestras max (4 bytes/muestra TYPE2)
constexpr uint32_t SHOT_PAUSE_MS = 50;           // Pausa entre disparos para extinguir ecos
constexpr uint32_t DS18B20_CONV_WAIT_MS = 200;   // Tiempo suficiente para resolucion de 10 bits

constexpr int DEFAULT_SHOTS = 10;
constexpr int MIN_SHOTS = 1;
constexpr int MAX_SHOTS = 20;

constexpr int DEFAULT_TX_CYCLES = 5;
constexpr int MIN_TX_CYCLES = 1;
constexpr int MAX_TX_CYCLES = 20;

OneWire oneWire(PIN_TEMP);
DallasTemperature tempSensor(&oneWire);

bool txReady = false;
char cmdBuffer[64];
size_t cmdLength = 0;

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

void transmitBurst(uint8_t txCycles) {
    const uint32_t burstUs = ((uint32_t)txCycles * 1000000UL) / TX_HZ;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 128);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    esp_rom_delay_us(burstUs);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

bool captureRawShot(uint8_t txCycles, uint16_t *outSamples, int expectedSamples) {
    static uint8_t dmaData[TRACE_DMA_BYTES];
    uint32_t bytesRead = 0;

#if USE_ADC_CONTINUOUS_V2
    adc_continuous_handle_t handle = nullptr;
    adc_continuous_handle_cfg_t hdlCfg = {};
    hdlCfg.max_store_buf_size = TRACE_DMA_BYTES;
    hdlCfg.conv_frame_size = 128;  // 32 muestras por frame DMA

    esp_err_t err = adc_continuous_new_handle(&hdlCfg, &handle);
    if (err != ESP_OK || handle == nullptr) {
        return false;
    }

    adc_digi_pattern_config_t pattern = {};
    pattern.atten = ADC_ATTEN_DB_12;
    pattern.channel = ADC_CHANNEL_6;  // GPIO7 = ADC1_CHANNEL_6 en ESP32-S3
    pattern.unit = ADC_UNIT_1;
    pattern.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;

    adc_continuous_config_t digCfg = {};
    digCfg.pattern_num = 1;
    digCfg.adc_pattern = &pattern;
    digCfg.sample_freq_hz = TRACE_RATE_HZ;
    digCfg.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    digCfg.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;

    err = adc_continuous_config(handle, &digCfg);
    if (err == ESP_OK) {
        err = adc_continuous_start(handle);
    }
    if (err == ESP_OK) {
        const uint32_t shotStart = micros();
        transmitBurst(txCycles);
        while ((uint32_t)(micros() - shotStart) < CAPTURE_WAIT_US) {
            esp_rom_delay_us(10);
        }
        adc_continuous_stop(handle);
        err = adc_continuous_read(handle, dmaData, sizeof(dmaData), &bytesRead, 25);
    }
    adc_continuous_deinit(handle);
#else
    adc_digi_init_config_t init = {};
    init.max_store_buf_size = TRACE_DMA_BYTES;
    init.conv_num_each_intr = 128;  // 32 muestras por interrupcion DMA
    init.adc1_chan_mask = 1U << ADC1_CHANNEL_6;
    init.adc2_chan_mask = 0;

    adc_digi_pattern_config_t pattern = {};
    pattern.atten = ADC_ATTEN_DB_12;
    pattern.channel = ADC1_CHANNEL_6;
    pattern.unit = 0;  // ADC_NUM_1 en API DMA de ESP-IDF 4.4
    pattern.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;

    adc_digi_configuration_t config = {};
    config.conv_limit_en = false;
    config.pattern_num = 1;
    config.adc_pattern = &pattern;
    config.sample_freq_hz = TRACE_RATE_HZ;
    config.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    config.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;

    esp_err_t err = adc_digi_initialize(&init);
    if (err == ESP_OK) {
        err = adc_digi_controller_configure(&config);
    }
    if (err != ESP_OK) {
        adc_digi_deinitialize();
        return false;
    }

    err = adc_digi_start();
    if (err == ESP_OK) {
        const uint32_t shotStart = micros();
        transmitBurst(txCycles);
        while ((uint32_t)(micros() - shotStart) < CAPTURE_WAIT_US) {
            esp_rom_delay_us(10);
        }
        adc_digi_stop();
        err = adc_digi_read_bytes(dmaData, sizeof(dmaData), &bytesRead, 25);
    }
    adc_digi_deinitialize();
#endif

    if (err != ESP_OK) return false;

    const adc_digi_output_data_t *samples =
        (const adc_digi_output_data_t *)dmaData;
    const int count = (int)(bytesRead / sizeof(adc_digi_output_data_t));
    if (count < expectedSamples) return false;

    for (int i = 0; i < expectedSamples; ++i) {
        outSamples[i] = (uint16_t)samples[i].type2.data;
    }
    return true;
}

void handleCaptureCommand(int numShots, int txCycles) {
    if (!txReady) {
        Serial.println("ERROR,TX_INIT,Transmisor LEDC no inicializado");
        return;
    }
    if (numShots < MIN_SHOTS || numShots > MAX_SHOTS) {
        Serial.printf("ERROR,BAD_SHOTS,num_shots fuera de rango (%d..%d)\n",
                      MIN_SHOTS, MAX_SHOTS);
        return;
    }
    if (txCycles < MIN_TX_CYCLES || txCycles > MAX_TX_CYCLES) {
        Serial.printf("ERROR,BAD_CYCLES,tx_cycles fuera de rango (%d..%d)\n",
                      MIN_TX_CYCLES, MAX_TX_CYCLES);
        return;
    }

    // Lectura fresca del DS18B20 antes de iniciar la tanda de disparos
    tempSensor.requestTemperatures();
    delay(DS18B20_CONV_WAIT_MS);
    const float measuredTempC = tempSensor.getTempCByIndex(0);
    const bool tempValid = (measuredTempC != DEVICE_DISCONNECTED_C) &&
                           isfinite(measuredTempC) &&
                           (measuredTempC > -10.0f) &&
                           (measuredTempC < 85.0f);

    const float dtUs = 1000000.0f / (float)TRACE_RATE_HZ;

    Serial.println("BEGIN_CAPTURE");
    Serial.printf("META,temp_valid,%d\n", tempValid ? 1 : 0);
    Serial.printf("META,temp_c,%.2f\n", tempValid ? measuredTempC : 0.0f);
    Serial.printf("META,fs_hz,%lu\n", (unsigned long)TRACE_RATE_HZ);
    Serial.printf("META,dt_us,%.3f\n", dtUs);
    Serial.printf("META,tx_hz,%lu\n", (unsigned long)TX_HZ);
    Serial.printf("META,tx_cycles,%d\n", txCycles);
    Serial.printf("META,num_samples,%d\n", NUM_SAMPLES);
    Serial.printf("META,num_shots,%d\n", numShots);
    Serial.println("META,adc_bits,12");

    static uint16_t shotBuf[NUM_SAMPLES];
    for (int s = 1; s <= numShots; ++s) {
        if (!captureRawShot((uint8_t)txCycles, shotBuf, NUM_SAMPLES)) {
            Serial.printf("ERROR,DMA_FAIL,Fallo en captura DMA en disparo %d\n", s);
            return;
        }
        Serial.printf("SHOT,%02d", s);
        for (int i = 0; i < NUM_SAMPLES; ++i) {
            Serial.print(',');
            Serial.print(shotBuf[i]);
        }
        Serial.println();

        if (s < numShots) {
            delay(SHOT_PAUSE_MS);
        }
    }

    Serial.println("END_CAPTURE,OK");
}

void processCommandLine(const char *line) {
    if (strcmp(line, "PING") == 0 || strcmp(line, "ping") == 0) {
        Serial.println("PONG,RSA-PPP-2026-10,ESP32-S3");
        return;
    }

    if (strncmp(line, "CAP", 3) == 0 || strncmp(line, "cap", 3) == 0) {
        int numShots = DEFAULT_SHOTS;
        int txCycles = DEFAULT_TX_CYCLES;
        const char *p = line + 3;
        if (*p == ',') {
            ++p;
            numShots = atoi(p);
            const char *comma2 = strchr(p, ',');
            if (comma2 != nullptr) {
                txCycles = atoi(comma2 + 1);
            }
        }
        handleCaptureCommand(numShots, txCycles);
        return;
    }

    Serial.printf("ERROR,UNKNOWN_CMD,Comando no reconocido: %s\n", line);
}

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode((int)PIN_TX, OUTPUT);
    digitalWrite((int)PIN_TX, LOW);
    pinMode(PIN_RX, INPUT);

    tempSensor.begin();
    tempSensor.setResolution(10);
    tempSensor.setWaitForConversion(false);

    txReady = configureTransmitter();
    Serial.println("READY,RSA-PPP-2026-10,CAPTURA_RAW_ADC");
}

void loop() {
    while (Serial.available() > 0) {
        const char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            cmdBuffer[cmdLength] = '\0';
            if (cmdLength > 0) {
                processCommandLine(cmdBuffer);
            }
            cmdLength = 0;
        } else if (cmdLength < sizeof(cmdBuffer) - 1) {
            cmdBuffer[cmdLength++] = c;
        }
    }
}

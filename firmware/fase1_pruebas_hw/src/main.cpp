#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "driver/ledc.h"
#include "esp_rom_sys.h"
#include <math.h>

// Pines definidos para el prototipo ESP32-S3 actual.
constexpr int PIN_TX = 18;
constexpr int PIN_RX = 7;  // ADC1_CH6
constexpr int PIN_TEMP = 4;

constexpr uint32_t TX_FREQUENCY_HZ = 40000;
constexpr uint8_t TX_BURST_CYCLES = 10;
constexpr uint8_t TX_DUTY = 128; // Aproximadamente 50 % en resolucion de 8 bits.
constexpr size_t RX_SAMPLE_COUNT = 128;

OneWire oneWire(PIN_TEMP);
DallasTemperature tempSensor(&oneWire);
bool txReady = false;

bool configureTx() {
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_8_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = TX_FREQUENCY_HZ;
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

void sendTxBurst() {
    if (!txReady) {
        Serial.println("ERROR: no se pudo configurar TX");
        return;
    }

    const uint32_t burstUs = TX_BURST_CYCLES * 1000000UL / TX_FREQUENCY_HZ;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, TX_DUTY);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    esp_rom_delay_us(burstUs);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    digitalWrite(PIN_TX, LOW);

    Serial.printf("TX: rafaga de %u ciclos a %lu Hz (%lu us) en GPIO%d\n",
                  TX_BURST_CYCLES, (unsigned long)TX_FREQUENCY_HZ,
                  (unsigned long)burstUs, PIN_TX);
}

void readRxAdc() {
    uint32_t sum = 0;
    uint16_t minimum = 4095;
    uint16_t maximum = 0;

    for (size_t i = 0; i < RX_SAMPLE_COUNT; ++i) {
        const uint16_t value = (uint16_t)analogRead(PIN_RX);
        sum += value;
        minimum = min(minimum, value);
        maximum = max(maximum, value);
        delayMicroseconds(250);
    }

    const float average = (float)sum / RX_SAMPLE_COUNT;
    const uint32_t millivolts = analogReadMilliVolts(PIN_RX);
    Serial.printf("RX GPIO%d: n=%u min=%u max=%u promedio=%.1f ADC; lectura_actual=%lu mV\n",
                  PIN_RX, (unsigned)RX_SAMPLE_COUNT, minimum, maximum,
                  average, (unsigned long)millivolts);
}

void readTemperature() {
    tempSensor.requestTemperatures();
    delay(190); // Tiempo suficiente para la conversion configurada a 10 bits.
    const float temperatureC = tempSensor.getTempCByIndex(0);
    if (temperatureC == DEVICE_DISCONNECTED_C || !isfinite(temperatureC)) {
        Serial.println("DS18B20: ERROR, sensor desconectado o lectura invalida");
        return;
    }
    Serial.printf("DS18B20 GPIO%d: %.2f C\n", PIN_TEMP, temperatureC);
}

void printMenu() {
    Serial.println();
    Serial.println("=== FASE 1: PRUEBAS DE HARDWARE ESP32-S3 ===");
    Serial.println("P: enviar una rafaga TX de 10 ciclos a 40 kHz");
    Serial.println("A: capturar 128 lecturas ADC de RX GPIO7");
    Serial.println("T: leer temperatura del DS18B20 en GPIO4");
    Serial.println("H: mostrar este menu");
    Serial.println("Ejecuta una prueba y observa la senal con el instrumento correspondiente.");
}

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(PIN_TX, OUTPUT);
    digitalWrite(PIN_TX, LOW);
    pinMode(PIN_RX, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_RX, ADC_11db);

    tempSensor.begin();
    tempSensor.setResolution(10);
    tempSensor.setWaitForConversion(false);

    txReady = configureTx();
    printMenu();
    Serial.printf("TX GPIO%d: %s | RX GPIO%d (ADC1) | DS18B20 GPIO%d\n",
                  PIN_TX, txReady ? "listo" : "ERROR", PIN_RX, PIN_TEMP);
}

void loop() {
    if (!Serial.available()) return;

    const char command = (char)Serial.read();
    switch (command) {
        case 'P':
        case 'p':
            sendTxBurst();
            break;
        case 'A':
        case 'a':
            readRxAdc();
            break;
        case 'T':
        case 't':
            readTemperature();
            break;
        case 'H':
        case 'h':
            printMenu();
            break;
        case '\r':
        case '\n':
            break;
        default:
            Serial.println("Comando no reconocido; envia H para ver las opciones.");
            break;
    }
}



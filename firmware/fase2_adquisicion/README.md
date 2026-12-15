# Fase 2: adquisición y procesamiento integrado

Firmware PlatformIO para el ESP32-S3 que combina la ráfaga ultrasónica, la lectura del DS18B20, la captura ADC por DMA y el cálculo de distancia con compensación por temperatura.

## Hardware configurado

- ESP32-S3 (`esp32-s3-devkitc-1`)
- TX a 40 kHz: GPIO18
- RX: GPIO7 (ADC1)
- DS18B20: GPIO4

## Compilar y cargar por USB

Abre esta carpeta como proyecto PlatformIO y ejecuta:

```sh
pio run
pio run -t upload
pio device monitor -b 115200
```

El firmware mide automáticamente y muestra distancia y temperatura cuando las detecciones alcanzan consenso. `R` permite iniciar la transición al siguiente punto de distancia; `N` borra el ancla de seguimiento.

## Adquisición y procesamiento actuales

- 7 disparos por tanda y selección robusta por consenso.
- ADC1 mediante DMA a 80 kS/s, con una ventana de captura de hasta 12 ms.
- Detector digital de envolvente por amplitud pico a pico; no usa detector analógico externo.
- Conversión TOF a distancia con velocidad del sonido compensada mediante DS18B20.
- Calibración por tramos basada en las pruebas realizadas en la maqueta.

Esta versión conserva el firmware que ya se utilizó en las mediciones. El plan original menciona una tasa de ADC de al menos 200 kS/s y procesamiento con `ulab`/FFT; esta versión usa 80 kS/s y C++/PlatformIO, así que esos puntos quedan como diferencias técnicas pendientes de validar con el tutor. La calibración actual no demuestra por sí sola exactitud milimétrica.

# Firmware ESP32-S3 para PlatformIO

Proyecto PlatformIO para el sensor ultrasónico de la maqueta RSA. El punto de entrada del firmware es `src/main.cpp`.

## Hardware configurado

- ESP32-S3 (`esp32-s3-devkitc-1`)
- TX ultrasónico: GPIO18
- RX analógico: GPIO7 (ADC1)
- DS18B20: GPIO4
- Portadora ultrasónica: 40 kHz

## Compilar y cargar por USB

Desde esta carpeta, abrir una terminal y ejecutar:

```sh
pio run
pio run -t upload
pio device monitor -b 115200
```

El firmware toma mediciones automáticamente y muestra distancia y temperatura cuando consigue un consenso válido. `R` reinicia el filtro para cambiar de punto de medición; `N` inicia una adquisición nueva.

## Procesamiento y framework

La detección de envolvente se hace por software a partir de la señal capturada con ADC DMA. Este proyecto usa PlatformIO como sistema de compilación y el framework Arduino (`framework = arduino` en `platformio.ini`). La calibración actual se basa en las referencias y pruebas documentadas durante el desarrollo; requiere validación independiente antes de atribuirle exactitud milimétrica.

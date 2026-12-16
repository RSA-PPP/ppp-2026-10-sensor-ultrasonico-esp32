# Firmware de Captura Cruda ADC (`ESP32-S3` — PlatformIO)

Firmware oficial para adquirir muestras crudas del ADC DMA del `ESP32-S3` sin filtros ni calibraciones artificiales, destinado al barrido experimental de **250 mm a 400 mm en pasos de 1 mm**.

## Hardware configurado
* **Placa:** `esp32-s3-devkitc-1` (`framework = arduino`)
* **TX ultrasónico (40 kHz):** `GPIO18` (por defecto `5` ciclos = `125 µs`, configurable por comando)
* **RX analógico (salida TL974):** `GPIO7` (`ADC1_CHANNEL_6`, 12 bits, atenuación 12 dB)
* **Temperatura (`DS18B20`):** `GPIO4` (bus 1-Wire, resolución 10 bits)
* **Adquisición:** `80000` Hz (`dt = 12.5 µs`), `400` muestras por disparo (`5.0 ms`), `10` disparos por defecto.

## Compilar y cargar en el ESP32-S3
Desde esta carpeta (`firmware/tests/captura_raw_adc/`):

```powershell
pio run
pio run -t upload
```

## Prueba rápida por Monitor Serial (`115200` bps)
```powershell
pio device monitor -b 115200
```
1. Enviar `PING` → debe responder `PONG,RSA-PPP-2026-10,ESP32-S3`.
2. Enviar `CAP,2,5` → debe emitir un bloque `BEGIN_CAPTURE ... END_CAPTURE,OK` con 2 disparos de 400 muestras cada uno.

Para ejecutar el barrido completo de 151 posiciones, cerrar el monitor serial y usar `python/capturar_barrido.py`.

# Fase 1: pruebas iniciales de hardware

Proyecto PlatformIO para verificar por separado las señales básicas del prototipo ESP32-S3 antes de usar el firmware integrado.

## Pines configurados

- GPIO18: salida TX con ráfaga de 10 ciclos a 40 kHz.
- GPIO7 / ADC1: lectura analógica de 128 muestras, con mínimo, máximo, promedio y voltaje estimado por el ADC.
- GPIO4: lectura del DS18B20.

Estos pines corresponden al prototipo actual. Completa `docs/hardware/pinout_dspic_esp32.md` con el mapeo real del zócalo después de verificar continuidad y señales en la maqueta.

## Uso

Abre esta carpeta como proyecto PlatformIO, compila y carga por USB. Abre el monitor serial a 115200 baudios y envía:

- `P`: genera una sola ráfaga TX; repetir el comando para observarla en el osciloscopio.
- `A`: toma una captura breve del ADC en RX.
- `T`: lee la temperatura.
- `H`: muestra el menú.

## Seguridad de conexión

Antes de conectar GPIO7, verifica en el punto de salida del acondicionador que la señal permanezca entre 0 y 3.3 V respecto a GND. El programa no protege eléctricamente la entrada ni reemplaza esa comprobación. GPIO18 debe conectarse únicamente a la entrada lógica prevista del driver; no conectes el ESP32 directamente a la etapa de alta tensión del transductor.

Las lecturas del ADC sirven para diagnóstico inicial y no son una calibración metrológica. Guarda por separado las mediciones de tensión, osciloscopio y continuidad exigidas para la auditoría de hardware.

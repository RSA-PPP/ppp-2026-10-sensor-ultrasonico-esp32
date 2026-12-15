# Mapeo de pines del zócalo DIP-28 al ESP32-S3

Placa adaptadora para sensor ultrasónico. Los números de la segunda columna corresponden al zócalo de la placa base, vistos desde arriba. Los GPIO corresponden a la ESP32-S3-DevKitC-1.

| Señal / función | Pin del zócalo | Pin del ESP32-S3 | Nivel / acondicionamiento | Observaciones |
| --- | :---: | :---: | --- | --- |
| SGN · Disparo ultrasónico | 6 | GPIO18 | PWM de 3,3 V al driver | Ráfaga de 40 kHz |
| ADC · Recepción del eco (TL974) | 3 | GPIO7 | R1 de 10 kΩ en serie y R2 de 20 kΩ a GND | La unión va a ADC1_CH6 |
| TMP · Temperatura (DS18B20) | 2 | GPIO4 | Bus 1-Wire a 3,3 V | Pull-up de referencia: 4,7 kΩ a 3,3 V. Confirmar si está instalado en la placa base |
| T1 · Indicador LED 1 | 12 | GPIO1 | Conexión a T1 de la placa base | Salida de control |
| T2 · Indicador LED 2 | 11 | GPIO2 | Conexión a T2 de la placa base | Salida de control |
| EE · Habilitación del MAX481 | 14 | GPIO5 | Conexión directa | Control de dirección RS-485 |
| ETX · Transmisión al MAX481 | 15 | GPIO16 | Conexión directa | TX desde el ESP32-S3 |
| ERX · Recepción del MAX481 | 16 | GPIO17 | R3 de 10 kΩ en serie y R4 de 20 kΩ a GND | La unión va a RX del ESP32-S3 |
| Alimentación de 3,3 V | 28 | 3V3 | Conexión entre las líneas de 3,3 V | La fuente de alimentación está pendiente de documentar |
| Masa común | 8, 19 y 27 | GND | Referencia común | Incluye el retorno de ambos divisores |

Cada divisor entrega nominalmente dos tercios de su tensión de entrada. El esquema del adaptador no documenta una conexión de 5 V entre el zócalo y el ESP32-S3.

[Esquema editable en KiCad](kicad/interfaz_sensor.kicad_sch) · [Esquema en PDF](kicad/interfaz_sensor.pdf)

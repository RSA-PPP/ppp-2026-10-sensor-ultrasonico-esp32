# Mapeo de Pines: Zócalo DIP-28 (dsPIC33FJ32MC202) ↔ ESP32

> Documento a completar por el practicante en consistencia con el esquemático en KiCad (`docs/hardware/kicad/`).

| Señal / Función | Pin Zócalo DIP-28 (dsPIC33) | Pin GPIO ESP32 | Nivel / Acondicionamiento | Observaciones |
| :--- | :---: | :---: | :--- | :--- |
| Disparo Ultrasónico Tx (PWM 40 kHz) | *Por completar* | *Por completar* | 3.3 V -> Driver | Tren de 5–10 ciclos |
| Recepción de Eco Rx (Salida TL974) | *Por completar* | *Por completar* | Acondicionado a 0–3.3 V | Usar canal `ADC1` |
| Bus 1-Wire (DS18B20) | *Por completar* | *Por completar* | Pull-up 4.7 kΩ a 3.3 V | Lectura de temperatura |
| Alimentación +5V / +3.3V | *Por completar* | *Por completar* | Regulación / Protección | Indicar fuente usada |
| Masa Común (GND) | *Por completar* | *Por completar* | Referencia común | Común entre placa base y ESP32 |

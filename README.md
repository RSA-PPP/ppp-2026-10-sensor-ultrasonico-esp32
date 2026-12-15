# ppp-2026-10-sensor-ultrasonico-esp32

> **Red Sísmica del Austro (RSA) — Universidad de Cuenca**  
> Prácticas Preprofesionales (PPP) • Sistemas Embebidos, DSP, MicroPython e Instrumentación Geotécnica

---

## 📋 Ficha Técnica del Proyecto

| Campo | Detalle |
| :--- | :--- |
| **Código Institucional** | `RSA-PPP-2026-10` |
| **Nombre del Proyecto** | Sensor Ultrasónico de Nivel de Alta Precisión para Vertederos y Filtraciones de Presas (Migración dsPIC33 a ESP32 con MicroPython) |
| **Practicante** | Franklin Andrade (`franklin.andrade@ucuenca.edu.ec`) |
| **Carrera / Institución** | Ingeniería en Telecomunicaciones — Universidad de Cuenca |
| **Tutor Institucional** | Ing. Milton Muñoz (`milton.munozc@ucuenca.edu.ec`) — RSA |
| **Duración / Horas** | 96 horas (6 semanas originales) • Presencial |
| **Fecha de Ejecución** | `2026-08-24` al `2026-10-05` *(reprogramado de cierre: `2026-12-23`)* |
| **Estado** | `En Ejecución (Alcance Modificado v1.1)` |

> [!IMPORTANT]
> **Modificación de Alcance (v1.1 — 2026-12-15):** Debido al desfase en el cronograma y a que las pruebas en maqueta presentaron una precisión cercana a $\sim 1\text{ cm}$ (sin alcanzar la meta original de $\sigma \le 1.5\text{ mm}$), el alcance de cierre para el **23 de diciembre de 2026** se ajustó para priorizar el **esquemático electrónico en KiCad** y un **dataset CSV de muestras crudas del ADC del ESP32 con gráficas de validación** (sin mediciones de osciloscopio). Consulta los detalles en la Sección 6 del [Plan de Trabajo Oficial](docs/planificacion.md).

---

## 🎯 Descripción General y Objetivos

Este proyecto aborda la modernización del sistema de medición ultrasónica de nivel utilizado en la maqueta experimental de filtraciones de presas de la Red Sísmica del Austro (RSA), migrando el control y procesamiento desde un microcontrolador `dsPIC33FJ32MC202` hacia una plataforma **ESP32** programada en **MicroPython**, manteniendo la etapa analógica original (driver piezoeléctrico a 40 kHz, acondicionamiento receptor `TL974` y sensor térmico `DS18B20`).

### Entregables de Cierre Vigentes (v1.1 — Plazo: 2026-12-23)
1. **Scripts de Firmware y Soporte:** Código desarrollado por el practicante en MicroPython para las distintas fases (emisión PWM 40 kHz, lectura `DS18B20`, captura ADC) y scripts de apoyo en Python para PC.
2. **Esquemático Electrónico en KiCad:** Proyecto completo en `docs/hardware/kicad/` (sin errores ERC + exportación en PDF) documentando la interfaz entre el circuito analógico original / zócalo DIP-28, el acondicionamiento a 3.3V, el `DS18B20` y el `ESP32`.
3. **Dataset CSV de Muestras Crudas del ADC:** Capturas crudas adquiridas directamente desde el ESP32 en la maqueta RSA bajo dos protocolos:
   * **Barrido grueso:** 250 mm a 400 mm en pasos de 5 mm (31 posiciones).
   * **Barrido fino:** 250 mm a 300 mm en pasos de 1 mm (51 posiciones).
4. **Gráficas de Validación e Informe Final:** Gráficas generadas a partir de los archivos CSV y memoria técnica final de prácticas preprofesionales.

> 📄 Para consultar las fases originales (1 a 4) y la adenda completa de modificación de alcance (Sección 6), revisa el [Plan de Trabajo Oficial](docs/planificacion.md).

---

## 🏗️ Arquitectura del Sistema

```text
+------------------------------------------------------------------------+
|                         DIAGRAMA DEL SISTEMA                           |
+------------------------------------------------------------------------+
|                                                                        |
|  [Transductor 40 kHz] <=== [Driver 40 kHz] <--- PWM (40 kHz)           |
|           |                                          ^                 |
|     (Eco Acústico)                                   |                 |
|           v                                          |                 |
|  [Acondicionador TL974] ---> [Protección 3.3V] ---> [ESP32 MicroPython]|
|                                                      ^   |             |
|  [Sensor Temp. DS18B20] -------- 1-Wire -------------+   | UART / USB  |
|                                                          v             |
|                                         [Scripts PC -> CSV y Gráficas] |
+------------------------------------------------------------------------+
```

### Especificación Técnica Principal
* **Emisión ultrasónica:** Tren de pulsos PWM a 40 kHz (5–10 ciclos).
* **Compensación térmica:** Sensor `DS18B20` por bus 1-Wire para cálculo de velocidad del sonido $v(T)$.
* **Adquisición:** ADC interno del ESP32 (12 bits) capturando la envolvente/señal acondicionada por `TL974`.
* **Formato del Dataset:** Archivos CSV con metadatos en encabezados `#` y múltiples disparos por columna. Ver especificaciones en [data/raw_samples/README.md](data/raw_samples/README.md) y [PLANTILLA_b5mm_d250mm.csv](data/raw_samples/PLANTILLA_b5mm_d250mm.csv).

---

## 📂 Estructura del Repositorio

> [!IMPORTANT]
> **Estructura Raíz Inmutable:** Para mantener la coherencia con los lineamientos de la RSA, la estructura de carpetas raíz no debe ser alterada ni renombrada sin previa coordinación con el tutor.

```text
ppp-2026-10-sensor-ultrasonico-esp32/
├── data/
│   ├── evidence/                        # Gráficas finales generadas desde los CSV y fotos del montaje
│   └── raw_samples/
│       ├── README.md                    # Reglas de nomenclatura y formato CSV obligatorio
│       ├── PLANTILLA_b5mm_d250mm.csv    # Plantilla oficial del formato de mediciones
│       ├── barrido_5mm_250_400mm/       # 31 archivos CSV (b5mm_d250mm.csv ... b5mm_d400mm.csv)
│       └── barrido_1mm_250_300mm/       # 51 archivos CSV (b1mm_d250mm.csv ... b1mm_d300mm.csv)
│
├── docs/
│   ├── hardware/
│   │   ├── kicad/                       # Proyecto KiCad (.kicad_pro, .kicad_sch) + PDF exportado
│   │   └── pinout_dspic_esp32.md        # Mapeo de pines zócalo DIP-28 -> ESP32
│   ├── informe_final/                   # Informe Técnico Final de prácticas preprofesionales
│   ├── troubleshooting/                 # Guía de problemas técnicos detectados y soluciones
│   └── planificacion.md                 # Documento rector del plan de trabajo (v1.1) y checkpoints
│
├── firmware/                            # Scripts MicroPython desarrollados para el ESP32
│   ├── fase1_pruebas_hw/                # Scripts de verificación inicial de pines y señales
│   ├── fase2_adquisicion/               # Scripts individuales (PWM, DS18B20, ADC)
│   ├── src/                             # Firmware modular integrado (main.py, drivers, dsp)
│   └── tests/                           # Scripts de prueba de captura cruda en maqueta
│
├── python/                              # Scripts de PC para captura serial a CSV y graficación
├── README.md                            # Este documento
└── .gitignore                           # Exclusiones de Git (Python, MicroPython, KiCad, SO)
```

---

## 🛠️ Herramientas y Requisitos de Desarrollo

* **Hardware:** Tarjeta de desarrollo Espressif `ESP32` / `ESP32-S3`, maqueta experimental de filtraciones RSA (etapa `TL974` + transductor 40 kHz), sensor `DS18B20`.
* **Firmware:** MicroPython oficial + Thonny IDE (REPL).
* **Diseño Electrónico:** KiCad (captura de esquemático y verificación ERC).
* **Herramientas de PC:** Python 3.10+ (`numpy`, `pandas`, `matplotlib`, `pyserial`).

---

## 🛡️ Reglas de Trabajo y Control de Versiones

Para asegurar la calidad y trazabilidad del proyecto durante las prácticas:

1. **Rama Principal:** La rama activa de trabajo es **`main`**. Realiza commits frecuentes y atómicos al finalizar cada bloque o jornada de trabajo.
2. **Formato de Commits:** Utiliza la convención estándar en minúsculas:
   - `feat: [nueva funcionalidad o script implementado]`
   - `fix: [corrección de bug en firmware, circuito o script]`
   - `docs: [actualización de documentación, esquemático KiCad o bitácora]`
   - `data: [incorporación de barridos CSV o gráficas de validación]`
   - `test: [incorporación o ejecución de pruebas experimentales]`
3. **Integridad de Archivos:** No subas archivos temporales, respaldos de KiCad (`*.bak`, `*-backups/`) ni carpetas de entorno virtual (`.venv/`). Apóyate en el archivo `.gitignore`.
4. **Control de Hitos por Git Tags:** Al culminar cada fase o hito de entrega, el practicante creará una etiqueta fija (*tag*) para facilitar las revisiones:
   ```bash
   git tag -a v0.1.0 -m "Fase 1 completada: Mapeo de pines zocalo dsPIC a ESP32 y acondicionamiento a 3.3V"
   git push origin v0.1.0
   ```
   * **Segundo dígito (`v0.x.0`):** Avance por fase (`v0.1.0`, `v0.2.0`, etc.).
   * **Tercer dígito (`v0.x.y`):** Correcciones tras revisión del tutor.
   * **Primer dígito (`v1.0.0`):** Entrega final completa de cierre (`2026-12-23`).

---

## 📞 Contacto y Soporte Institucional

* **Tutor Institucional:** Ing. Milton Muñoz (`milton.munozc@ucuenca.edu.ec`)
* **Institución:** [Red Sísmica del Austro (RSA)](https://redsismicaaustro.github.io/RSA-Metodologias) — Universidad de Cuenca

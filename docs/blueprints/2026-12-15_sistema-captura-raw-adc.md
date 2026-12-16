# Plan de Implementación: Sistema de Captura Cruda ADC (ESP32-S3 + Python)

**Fecha**: 2026-12-15  
**Proyecto**: `ppp-2026-10-sensor-ultrasonico-esp32` (`RSA-PPP-2026-10`)  
**Objetivo**: Diseñar e implementar un sistema de adquisición "llave en mano" compuesto por un firmware de captura cruda por DMA en `ESP32-S3` (PlatformIO/Arduino) y dos scripts en Python (`capturar_barrido.py` y `graficar_barrido.py`), permitiendo al practicante ejecutar el barrido experimental de **250 mm a 400 mm en pasos de 1 mm (151 posiciones)** sin posibilidad de errores de formato ni pérdida de integridad en los datos.

---

## Contexto Técnico Verificado (Codebase y Referencia `Vertedero-PCh`)

A partir de la auditoría de `firmware/src/esp32_platformio/src/main.cpp`, `docs/hardware/pinout_dspic_esp32.md` y del sistema original de referencia `Vertedero-PCh` (`SensorNivel.c`):

| Parámetro | Hardware/Firmware Actual (`ESP32-S3`) | Referencia Original (`dsPIC33`) | Decisión para el Sistema de Captura |
| :--- | :--- | :--- | :--- |
| **Placa / Framework** | `esp32-s3-devkitc-1` + PlatformIO (`arduino`) | `dsPIC33FJ32MC202` (MikroC) | Mantener **PlatformIO (`arduino`)** en `firmware/tests/captura_raw_adc/` sin alterar `firmware/src/`. |
| **Pines físicos** | TX=`GPIO18`, RX=`GPIO7` (`ADC1_CH6`), TEMP=`GPIO4` | `RB2`, `AN1`, `RA0` | Mantener exactamente `GPIO18`, `GPIO7` (`ADC1_CHANNEL_6`) y `GPIO4`. |
| **Ciclos TX (40 kHz)** | `16` ciclos (400 µs) | **`5` ciclos** (125 µs) | Usar **`5` ciclos por defecto** (eco más compacto y menor *ringing*), **configurable por comando serial** (`1..20`) para ajustar en maqueta sin recompilar. |
| **Frecuencia ADC DMA** | `80000` Hz (`dt = 12.5 µs`) — tope ESP32-S3 `adc_digi`: `83333` Hz | `200000` Hz (`dt = 5.0 µs`) | Usar **`80000` Hz** (`dt_us = 12.500`), ya validado estable en el hardware del practicante. |
| **Ventana de captura** | `12.0 ms` (`960` muestras) | `1.75 ms` tras `T1 = 1375 µs` | **`5.0 ms` (`400` muestras exactas)** desde `t = 0`: incluye pulso inicial, zona ciega y margen hasta ~850 mm. |
| **Disparos por punto** | `7` disparos con consenso/calibración artificial | `30` (TOF) / `1` (correlación) | **`10` disparos crudos** por posición (permite $\sigma$ real y promediado coherente +10 dB; ~2.5 s/posición). |

> **Regla de no regresión:** No se modifica ni elimina ningún archivo de `firmware/fase1_pruebas_hw/`, `firmware/fase2_adquisicion/` ni `firmware/src/esp32_platformio/`.

---

## Diagrama de Arquitectura

```text
+-----------------------------------------------------------------------------+
|                    SISTEMA DE CAPTURA CRUDA (RSA-PPP-2026-10)               |
+-----------------------------------------------------------------------------+
|                                                                             |
|  [Maqueta RSA: Blanco en d mm (250..400 mm, paso 1 mm)]                     |
|         |                                                                   |
|         v                                                                   |
|  [ESP32-S3: firmware/tests/captura_raw_adc/]                                |
|    - Espera comando USB Serial (115200 bps): "CAP,10,5\n"                   |
|    - Lee DS18B20 (GPIO4, 10 bits, espera 200 ms)                            |
|    - Repite 10 disparos (pausa 50 ms entre disparos):                       |
|        * Arranca ADC1_CH6 DMA (GPIO7, 80 kS/s, 12 bits, 12 dB atten)        |
|        * Emite 5 ciclos PWM 40 kHz (GPIO18, LEDC)                           |
|        * Espera 5.5 ms -> extrae exactamente 400 muestras crudas            |
|    - Envía bloque textual estructurado (BEGIN_CAPTURE ... END_CAPTURE,OK)   |
|         |                                                                   |
|         v (USB Serial 115200 bps)                                           |
|  [PC: python/capturar_barrido.py]                                           |
|    - Detecta archivos existentes y reanuda en el siguiente mm faltante      |
|    - Valida integridad (temp válida, 10x400 muestras, alerta saturación)    |
|    - Guarda: data/raw_samples/barrido_1mm_250_400mm/b1mm_dXXXmm.csv         |
|         |                                                                   |
|         v                                                                   |
|  [PC: python/graficar_barrido.py]                                           |
|    - Genera mapa B-scan 2D y superposición de ecos en data/evidence/        |
+-----------------------------------------------------------------------------+
```

---

## Prerequisitos

1. **Toolchain de firmware:** PlatformIO CLI (`pio`) o extensión PlatformIO en VS Code instalada en Windows.
2. **Entorno Python PC:** Python `3.10+` con acceso a `pip` para instalar `python/requirements.txt` (`pyserial>=3.5`, `numpy>=1.26`, `matplotlib>=3.8`).
3. **Hardware conectado:** Tarjeta `ESP32-S3-DevKitC-1` montada en la placa adaptadora sobre la maqueta de filtraciones RSA, conectada por USB a la PC.

---

## Fase 1: Configuración Base y Sincronización de Plantilla CSV

**Objetivo**: Proteger el repositorio contra temporales de PlatformIO (`.pio/`) y alinear la plantilla CSV y documentación de `data/raw_samples/` con los parámetros reales del ESP32-S3 (`80 kS/s`, `400` muestras, `10` disparos, `5` ciclos TX).

### Esquema Oficial de Archivo CSV (`b1mm_d<DDD>mm.csv`)

* **Ruta de salida:** `data/raw_samples/barrido_1mm_250_400mm/b1mm_d<DDD>mm.csv` (`d250mm` a `d400mm`, 151 archivos).
* **Metadatos obligatorios** (líneas prefijadas con `# `):

| Clave | Tipo / Formato | Ejemplo | Origen |
| :--- | :--- | :--- | :--- |
| `codigo_proyecto` | `str` | `RSA-PPP-2026-10` | Constante |
| `barrido` | `str` | `b1mm` | Constante |
| `distancia_real_mm` | `float` (1 decimal) | `250.0` | Consola (`capturar_barrido.py`) |
| `temperatura_c` | `float` (2 decimales) | `20.50` | `DS18B20` (ESP32-S3) |
| `velocidad_sonido_ms` | `float` (2 decimales) | `343.42` | $331.45\sqrt{1 + T/273.15}$ |
| `fs_real_hz` | `int` | `80000` | Configurado en DMA ESP32-S3 |
| `dt_us` | `float` (3 decimales) | `12.500` | `1_000_000 / fs_real_hz` |
| `tx_hz` | `int` | `40000` | LEDC ESP32-S3 |
| `tx_cycles` | `int` | `5` | Comando `CAP` |
| `num_muestras` | `int` | `400` | Constante firmware (`5.0 ms`) |
| `num_disparos` | `int` | `10` | Comando `CAP` |
| `adc_resolucion_bits` | `int` | `12` | ADC1 ESP32-S3 (`0..4095`) |
| `fecha_hora` | `ISO 8601` | `2026-12-18T10:30:00` | Reloj de PC |

* **Columnas tabulares:** `sample_idx,time_us,shot_01,shot_02,shot_03,shot_04,shot_05,shot_06,shot_07,shot_08,shot_09,shot_10`

### Acciones
1. Editar `.gitignore` para agregar la sección de PlatformIO (`.pio/`).
2. Actualizar `data/raw_samples/PLANTILLA_b1mm_d250mm.csv` con las 10 columnas `shot_01..shot_10`, `fs_real_hz: 80000`, `dt_us: 12.500`, `tx_hz: 40000`, `tx_cycles: 5` y `num_muestras: 400`.
3. Actualizar `data/raw_samples/README.md` reflejando los metadatos finales (`tx_hz`, `tx_cycles`, `10` disparos) y el flujo de ejecución mediante `python/capturar_barrido.py`.

### Comprobación (Checkpoint)
```powershell
python -c "import csv; r=list(csv.reader(l for l in open('data/raw_samples/PLANTILLA_b1mm_d250mm.csv') if not l.startswith('#'))); print('Columnas:', len(r[0]), r[0])"
```
Debe imprimir `Columnas: 12` (`sample_idx`, `time_us`, `shot_01`..`shot_10`).

---

## Fase 2: Firmware de Captura Cruda en PlatformIO (`ESP32-S3`)

**Objetivo**: Crear un proyecto PlatformIO independiente en `firmware/tests/captura_raw_adc/` que responda a comandos seriales desde la PC enviando los vectores crudos del ADC DMA sin filtros ni calibraciones artificiales.

### Protocolo Serial (`115200` bps, `8N1`, fin de línea `\n`)

**Comandos PC → ESP32-S3:**
* `PING\n` → Verifica conexión.
* `CAP,<num_disparos>,<tx_cycles>\n` → Ejecuta una captura (ej. `CAP,10,5\n`). Validación en firmware: `1 <= num_disparos <= 20`, `1 <= tx_cycles <= 20`.

**Respuestas ESP32-S3 → PC:**
* Para `PING`:
  ```text
  PONG,RSA-PPP-2026-10,ESP32-S3
  ```
* Para `CAP,10,5` (éxito):
  ```text
  BEGIN_CAPTURE
  META,temp_valid,1
  META,temp_c,20.50
  META,fs_hz,80000
  META,dt_us,12.500
  META,tx_hz,40000
  META,tx_cycles,5
  META,num_samples,400
  META,num_shots,10
  META,adc_bits,12
  SHOT,01,2048,2051,2049,...
  ...
  SHOT,10,2047,2050,2048,...
  END_CAPTURE,OK
  ```
* En caso de error (parámetros inválidos o fallo DMA):
  ```text
  ERROR,<codigo>,<detalle>
  ```

### Reglas de Diseño del Firmware (`src/main.cpp`)
1. **Pines y periféricos idénticos al hardware probado:** `PIN_TX = GPIO_NUM_18` (LEDC 40 kHz, 8 bits, duty 128), `PIN_RX = 7` (`ADC1_CHANNEL_6`, `ADC_ATTEN_DB_12`, `SOC_ADC_DIGI_MAX_BITWIDTH`), `PIN_TEMP = 4` (`DS18B20`, 10 bits).
2. **Lectura térmica fresca:** Antes de iniciar los disparos, invocar `tempSensor.requestTemperatures()`, esperar `200 ms` y leer `tempSensor.getTempCByIndex(0)`. Reportar `temp_valid = 0` si el sensor devuelve `DEVICE_DISCONNECTED_C` o está fuera de `[-10, 85] °C`.
3. **Captura DMA determinista por disparo:**
   * Inicializar `adc_digi` con `max_store_buf_size = 4096`, `conv_num_each_intr = 256`, `sample_freq_hz = 80000`, `format = ADC_DIGI_OUTPUT_FORMAT_TYPE2`.
   * Ejecutar `adc_digi_start()`, emitir la ráfaga `transmitBurst(txCycles)`, esperar `5500 µs` (`5.5 ms`) para garantizar $\ge 400$ muestras (`1600` bytes) en el buffer DMA, ejecutar `adc_digi_stop()` y `adc_digi_read_bytes(...)`, y liberar con `adc_digi_deinitialize()`.
   * Verificar que `count >= 400`; copiar exactamente las primeras `400` muestras (`samples[i].type2.data`) a un buffer de disparo (`uint16_t shotBuf[400]`) y enviarlo inmediatamente como línea `SHOT,XX,...` para minimizar uso de RAM.
   * Esperar `50 ms` (`SHOT_PAUSE_MS = 50`) entre disparos para extinción de ecos múltiples.

### Acciones
1. Crear `firmware/tests/captura_raw_adc/platformio.ini` (idéntico al `platformio.ini` validado de `esp32_platformio`).
2. Crear `firmware/tests/captura_raw_adc/src/main.cpp` implementando el protocolo y las reglas de captura anteriores.
3. Crear `firmware/tests/captura_raw_adc/README.md` con instrucciones de compilación y carga (`pio run -t upload`) y prueba rápida por monitor serial (`PING` y `CAP,2,5`).

### Comprobación (Checkpoint)
```powershell
cd firmware/tests/captura_raw_adc
pio run
```
El proyecto debe compilar con `SUCCESS` sin errores para `esp32-s3-devkitc-1`. Al cargarlo en la placa y enviar `PING` por monitor serial (`115200` bps), debe responder `PONG,RSA-PPP-2026-10,ESP32-S3`.

---

## Fase 3: Script Interactivo de Captura en PC (`python/capturar_barrido.py`)

**Objetivo**: Proveer al practicante una herramienta guiada que automatice la comunicación serial, valide cada captura y guarde los 151 archivos CSV sin intervención manual en nombres ni formatos.

### Comportamiento y Reglas de Validación
1. **Argumentos CLI:**
   * `--port COMx` (obligatorio o selección interactiva listando puertos disponibles con `serial.tools.list_ports`).
   * `--start 250`, `--end 400`, `--step 1` (valores por defecto del barrido oficial).
   * `--shots 10`, `--tx-cycles 5` (valores por defecto recomendados).
   * `--baud 115200`.
2. **Reanudación automática:** Al arrancar, escanea `data/raw_samples/barrido_1mm_250_400mm/` y salta automáticamente las distancias que ya tienen archivo válido, mostrando el progreso (`[12/151] Siguiente distancia: 261 mm`).
3. **Flujo interactivo por punto:**
   * Muestra: `>>> Coloque el blanco en 250 mm y presione [Enter] (r=repetir anterior, s=saltar, q=salir):`
   * Al presionar `Enter`, envía `CAP,10,5\n` y lee hasta `END_CAPTURE,OK` (timeout `10 s`).
   * **Validaciones obligatorias antes de escribir a disco:**
     1. `temp_valid == 1` (si falla, avisa al practicante que revise el cable del `DS18B20` y **no guarda**).
     2. Recibidos exactamente `num_shots` disparos (`10`) y `num_samples` muestras (`400`) en cada uno.
     3. Reporta en consola: temperatura (°C), amplitud min/max global del ADC y **alerta visible** si detecta saturación (`min == 0` o `max == 4095`).
   * Guarda atómicamente el archivo `b1mm_d<DDD>mm.csv` y avanza al siguiente milímetro.

### Acciones
1. Crear `python/requirements.txt` con `pyserial>=3.5`, `numpy>=1.26`, `matplotlib>=3.8`.
2. Crear `python/capturar_barrido.py` implementando el flujo, validaciones y guardado exacto del esquema de Fase 1.

### Comprobación (Checkpoint)
```powershell
python -m py_compile python/capturar_barrido.py
python python/capturar_barrido.py --help
```
Debe compilar sin errores de sintaxis y mostrar las opciones CLI (`--port`, `--start`, `--end`, `--step`, `--shots`, `--tx-cycles`).

---

## Fase 4: Script de Validación Visual (`python/graficar_barrido.py`)

**Objetivo**: Generar automáticamente las gráficas de validación en `data/evidence/` a partir de los CSV capturados para auditar visualmente la calidad del barrido milímetro a milímetro.

### Gráficas a Generar
1. **`data/evidence/bscan_barrido_1mm_250_400mm.png`**:
   * Mapa de calor 2D (B-scan): eje X = tiempo ($\mu\text{s}$), eje Y = distancia real (mm), color = magnitud de la señal centrada promedio $|\bar{x}(t) - \text{media}|$ (en cuentas ADC).
   * Superpone una línea punteada teórica $\text{TOF}(d) = \frac{2d}{v(\bar{T})}$ para comprobar visualmente la linealidad del eco frente al modelo físico.
2. **`data/evidence/ecos_superpuestos_250_400mm.png`**:
   * Subgráficas o curvas superpuestas del promedio coherente de los 10 disparos para 4 distancias representativas disponibles (objetivo: `250`, `300`, `350` y `400 mm`, o las 4 equidistantes disponibles si el barrido está en curso).

### Acciones
1. Crear `python/graficar_barrido.py` usando únicamente `csv`, `pathlib`, `numpy` y `matplotlib`.
2. Incluir un reporte resumen en consola: total de archivos leídos (de 151 esperados), distancias faltantes (si hay), rango de temperaturas registradas y conteo de archivos con saturación ADC.

### Comprobación (Checkpoint)
```powershell
python -m py_compile python/graficar_barrido.py
python python/graficar_barrido.py --help
```
Debe compilar sin errores y permitir ejecutarse sobre la carpeta `data/raw_samples/barrido_1mm_250_400mm/` (o sobre un subconjunto de prueba).

---

## Decisiones Pendientes
Ninguna decisión abierta para el ejecutor: todos los parámetros (`TX_CYCLES = 5` configurable, `NUM_SHOTS = 10`, `FS = 80000 Hz`, `NUM_SAMPLES = 400`, `115200 bps`, rango `250–400 mm` paso `1 mm`) quedan definidos en este blueprint. Si durante la primera prueba en maqueta el eco a 400 mm resulta débil con `5` ciclos, el tutor puede ajustar el parámetro `--tx-cycles 8` o `--tx-cycles 10` directamente en `capturar_barrido.py` sin modificar el firmware.

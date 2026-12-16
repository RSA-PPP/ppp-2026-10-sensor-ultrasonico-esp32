# Guía de Formato y Nomenclatura del Dataset CSV (`raw_samples/`)

Esta carpeta almacena las **muestras crudas adquiridas directamente desde el ADC DMA del ESP32-S3** en la maqueta de filtraciones de la RSA. Su propósito es permitir el diseño, simulación y validación *offline* de algoritmos DSP sin depender físicamente de la maqueta.

> [!IMPORTANT]
> **No se incluyen mediciones de osciloscopio.** Todos los archivos deben generarse ejecutando el script oficial [`python/capturar_barrido.py`](../../python/capturar_barrido.py) junto con el firmware [`firmware/tests/captura_raw_adc/`](../../firmware/tests/captura_raw_adc/), cumpliendo exactamente el formato de [`PLANTILLA_b1mm_d250mm.csv`](PLANTILLA_b1mm_d250mm.csv).

---

## 1. Carpeta y Barrido Obligatorio

| Carpeta | Barrido | Rango de Distancias | Incremento | Cantidad de Archivos |
| :--- | :---: | :---: | :---: | :---: |
| `barrido_1mm_250_400mm/` | `b1mm` | 250 mm a 400 mm | 1 mm | **151 archivos** |

---

## 2. Convención Obligatoria de Nombres de Archivo

El nombre del archivo **no lleva temperatura** (la temperatura exacta se guarda en los metadatos internos del CSV) ni puntos decimales antes de `.csv`:

```text
b1mm_d<distancia_3_digitos>mm.csv
```

* **Ejemplos en `barrido_1mm_250_400mm/`:**
  * `b1mm_d250mm.csv`
  * `b1mm_d251mm.csv`
  * `b1mm_d252mm.csv`
  * ...
  * `b1mm_d400mm.csv`

---

## 3. Estructura Interna del Archivo CSV

Cada archivo CSV tiene **dos partes**:

### A. Encabezado de Metadatos (líneas comentadas con `#`)
Todas las líneas de metadatos comienzan con `# ` para poder leerse automáticamente o ignorarse fácilmente con `pandas.read_csv(ruta, comment='#')` o el módulo `csv` estándar:

| Campo | Unidad / Formato | Descripción |
| :--- | :--- | :--- |
| `codigo_proyecto` | Texto | Siempre `RSA-PPP-2026-10` |
| `barrido` | `b1mm` | Identificador del barrido (paso de 1 mm) |
| `distancia_real_mm` | Número (mm) | Distancia física medida en la maqueta (ej. `250.0`) |
| `temperatura_c` | Número (°C) | Temperatura leída del sensor `DS18B20` al capturar (ej. `20.50`) |
| `velocidad_sonido_ms` | Número (m/s) | Velocidad calculada $v(T) = 331.45\sqrt{1 + T/273.15}$ |
| `fs_real_hz` | Entero (Hz) | Frecuencia de muestreo del ADC DMA (`80000` Hz en ESP32-S3) |
| `dt_us` | Número (µs) | Periodo entre muestras ($10^6 / f_s = 12.500\text{ }\mu\text{s}$) |
| `tx_hz` | Entero (Hz) | Frecuencia de la portadora ultrasónica (`40000` Hz) |
| `tx_cycles` | Entero | Número de ciclos emitidos en la ráfaga TX (por defecto `5`) |
| `num_muestras` | Entero | Cantidad total de muestras por disparo (`400`, ventana de `5.0 ms`) |
| `num_disparos` | Entero | Cantidad de disparos consecutivos guardados (por defecto `10`) |
| `adc_resolucion_bits` | Entero | Resolución del ADC del ESP32-S3 (`12`, rango `0..4095`) |
| `fecha_hora` | ISO 8601 | Fecha y hora de captura (ej. `2026-12-18T10:30:00`) |

### B. Tabla de Datos (separada por comas `,`)
* **`sample_idx`**: Índice entero de la muestra (`0`, `1`, ..., `399`).
* **`time_us`**: Tiempo transcurrido en microsegundos desde el inicio de la captura (`sample_idx * dt_us`).
* **`shot_01` .. `shot_10`**: Valor entero crudo entregado por el ADC del ESP32-S3 (`0..4095`) en cada disparo consecutivo realizado en la misma posición física.

---

## 4. Ejecución de la Captura y Lectura Rápida

### Captura automatizada (para el practicante)
```powershell
pip install -r python/requirements.txt
python python/capturar_barrido.py --port COM5
```
*(El script detecta los archivos ya guardados y reanuda automáticamente desde la siguiente distancia faltante).*

### Ejemplo básico de lectura en Python
```python
import pandas as pd

df = pd.read_csv("data/raw_samples/PLANTILLA_b1mm_d250mm.csv", comment="#")
print(df.head())
```

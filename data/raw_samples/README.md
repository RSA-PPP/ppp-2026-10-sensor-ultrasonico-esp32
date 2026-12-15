# Guía de Formato y Nomenclatura del Dataset CSV (`raw_samples/`)

Esta carpeta almacena las **muestras crudas adquiridas directamente desde el ADC del ESP32** en la maqueta de filtraciones de la RSA. Su propósito es permitir el diseño, simulación y validación *offline* de algoritmos DSP sin depender físicamente de la maqueta.

> [!IMPORTANT]
> **No se incluyen mediciones de osciloscopio.** Todos los archivos deben provenir directamente de la captura digital del ADC del ESP32 y cumplir estrictamente el formato de la plantilla [`PLANTILLA_b5mm_d250mm.csv`](PLANTILLA_b5mm_d250mm.csv).

---

## 1. Estructura de Subcarpetas y Barridos Obligatorios

| Carpeta | Barrido | Rango de Distancias | Incremento | Cantidad de Archivos |
| :--- | :---: | :---: | :---: | :---: |
| `barrido_5mm_250_400mm/` | `b5mm` | 250 mm a 400 mm | 5 mm (0.5 cm) | **31 archivos** |
| `barrido_1mm_250_300mm/` | `b1mm` | 250 mm a 300 mm | 1 mm | **51 archivos** |

---

## 2. Convención Obligatoria de Nombres de Archivo

El nombre del archivo **no lleva temperatura** (la temperatura exacta se guarda en los metadatos internos del CSV) ni puntos decimales antes de `.csv`:

```text
<barrido>_d<distancia_3_digitos>mm.csv
```

* **Ejemplos en `barrido_5mm_250_400mm/`:**
  * `b5mm_d250mm.csv`
  * `b5mm_d255mm.csv`
  * `b5mm_d260mm.csv`
  * ...
  * `b5mm_d400mm.csv`
* **Ejemplos en `barrido_1mm_250_300mm/`:**
  * `b1mm_d250mm.csv`
  * `b1mm_d251mm.csv`
  * `b1mm_d252mm.csv`
  * ...
  * `b1mm_d300mm.csv`

---

## 3. Estructura Interna del Archivo CSV

Cada archivo CSV tiene **dos partes**:

### A. Encabezado de Metadatos (líneas comentadas con `#`)
Todas las líneas de metadatos comienzan con `# ` para que puedan leerse automáticamente o ignorarse fácilmente con `pandas.read_csv(ruta, comment='#')`:

| Campo | Unidad / Formato | Descripción |
| :--- | :--- | :--- |
| `codigo_proyecto` | Texto | Siempre `RSA-PPP-2026-10` |
| `barrido` | `b5mm` o `b1mm` | Identificador del barrido |
| `distancia_real_mm` | Número (mm) | Distancia física medida en la maqueta (ej. `250.0`) |
| `temperatura_c` | Número (°C) | Temperatura leída del sensor `DS18B20` al capturar (ej. `20.50`) |
| `velocidad_sonido_ms` | Número (m/s) | Velocidad calculada $v(T) = 331.45\sqrt{1 + T/273.15}$ |
| `fs_real_hz` | Número (Hz) | Frecuencia real de muestreo del ADC medida en el ESP32 |
| `dt_us` | Número (µs) | Periodo real entre muestras ($10^6 / f_s$) |
| `num_muestras` | Entero | Cantidad total de muestras por disparo |
| `num_disparos` | Entero | Cantidad de disparos consecutivos guardados (mínimo 5) |
| `adc_resolucion_bits` | Entero | Resolución del ADC del ESP32 (por defecto `12`, rango 0–4095) |
| `fecha_hora` | ISO 8601 | Fecha y hora de captura (ej. `2026-12-18T10:30:00`) |

### B. Tabla de Datos (separada por comas `,`)
* **`sample_idx`**: Índice entero de la muestra (`0`, `1`, `2`, ..., `N-1`).
* **`time_us`**: Tiempo transcurrido en microsegundos desde el inicio de la captura (`sample_idx * dt_us`).
* **`shot_01`, `shot_02`, ..., `shot_05`** *(o hasta `shot_10`)*: Valor entero crudo entregado por el ADC del ESP32 en cada disparo consecutivo realizado en la misma posición física.

---

## 4. Ejemplo de Lectura en Python

```python
import pandas as pd

df = pd.read_csv("data/raw_samples/PLANTILLA_b5mm_d250mm.csv", comment="#")
print(df.head())
```

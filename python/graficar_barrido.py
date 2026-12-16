#!/usr/bin/env python3
"""
Script de auditoria y validacion visual del barrido de muestras crudas ADC.
Proyecto: RSA-PPP-2026-10 (Sensor Ultrasonico de Nivel - Maqueta RSA)

Genera en data/evidence/:
  1. bscan_barrido_1mm_250_400mm.png  -> Mapa B-scan 2D + linea teorica TOF(d)
  2. ecos_superpuestos_250_400mm.png  -> Formas de onda promedio en 4 distancias clave

Uso:
    python python/graficar_barrido.py
"""

import argparse
import csv
import math
import sys
from pathlib import Path

try:
    import numpy as np
    import matplotlib.pyplot as plt
except ImportError:
    print("ERROR: Faltan librerias ('numpy' y/o 'matplotlib'). Instalalas con:")
    print("    pip install -r python/requirements.txt")
    sys.exit(1)

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_IN_DIR = REPO_ROOT / "data" / "raw_samples" / "barrido_1mm_250_400mm"
DEFAULT_OUT_DIR = REPO_ROOT / "data" / "evidence"


def leer_csv_crudo(ruta: Path) -> dict:
    """Lee metadatos (# clave: valor) y la matriz de disparos de un CSV oficial."""
    meta: dict[str, str] = {}
    filas_datos: list[list[float]] = []

    with ruta.open("r", encoding="utf-8") as f:
        lineas_sin_comentarios = []
        for linea in f:
            s = linea.strip()
            if not s:
                continue
            if s.startswith("#"):
                contenido = s.lstrip("#").strip()
                if ":" in contenido:
                    clave, valor = contenido.split(":", 1)
                    meta[clave.strip()] = valor.strip()
            else:
                lineas_sin_comentarios.append(s)

    reader = csv.reader(lineas_sin_comentarios)
    encabezado = next(reader, None)
    if not encabezado or len(encabezado) < 3:
        raise ValueError(f"Encabezado invalido en {ruta.name}")

    for fila in reader:
        filas_datos.append([float(x) for x in fila])

    matriz = np.asarray(filas_datos, dtype=np.float64)
    time_us = matriz[:, 1]
    shots = matriz[:, 2:]  # shape: (num_samples, num_shots)

    adc_bits = int(meta.get("adc_resolucion_bits", "12"))
    adc_max = (1 << adc_bits) - 1
    saturado = bool(np.min(shots) <= 0 or np.max(shots) >= adc_max)

    return {
        "ruta": ruta,
        "distancia_mm": float(meta["distancia_real_mm"]),
        "temperatura_c": float(meta["temperatura_c"]),
        "velocidad_sonido_ms": float(meta.get("velocidad_sonido_ms", 331.45 * math.sqrt(1.0 + float(meta["temperatura_c"]) / 273.15))),
        "time_us": time_us,
        "shots": shots,
        "saturado": saturado,
    }


def generar_bscan(registros: list[dict], out_path: Path) -> None:
    """Genera el mapa B-scan 2D (tiempo vs distancia) con la curva teorica TOF(d)."""
    distancias = np.array([r["distancia_mm"] for r in registros], dtype=np.float64)
    time_us = registros[0]["time_us"]

    # Matriz de magnitud de la senal centrada promediada coherentemente sobre los disparos
    filas_env = []
    for r in registros:
        promedio = np.mean(r["shots"], axis=1)
        centrada = np.abs(promedio - np.mean(promedio))
        filas_env.append(centrada)
    matriz_bscan = np.vstack(filas_env)

    temp_media = float(np.mean([r["temperatura_c"] for r in registros]))
    v_media = 331.45 * math.sqrt(1.0 + temp_media / 273.15)
    tof_teorico_us = (2.0 * (distancias / 1000.0) / v_media) * 1e6

    fig, ax = plt.subplots(figsize=(11, 6), dpi=150)
    vmax = float(np.percentile(matriz_bscan, 99.0))
    im = ax.pcolormesh(
        time_us,
        distancias,
        matriz_bscan,
        shading="auto",
        cmap="viridis",
        vmin=0.0,
        vmax=max(vmax, 1.0),
    )
    ax.plot(
        tof_teorico_us,
        distancias,
        color="red",
        linestyle="--",
        linewidth=1.5,
        label=f"TOF teorico 2d/v (T_media={temp_media:.2f} C, v={v_media:.2f} m/s)",
    )
    ax.axvline(1375.0, color="white", linestyle=":", linewidth=1.1, label="Referencia zona ciega T1 = 1375 us")

    cbar = fig.colorbar(im, ax=ax)
    cbar.set_label("|Senal promedio centrada| [cuentas ADC]")

    ax.set_title("Mapa B-Scan: Barrido Crudo ADC ESP32-S3 (RSA-PPP-2026-10)")
    ax.set_xlabel("Tiempo desde disparo [us]")
    ax.set_ylabel("Distancia real en maqueta [mm]")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(alpha=0.2, color="white")

    fig.tight_layout()
    fig.savefig(out_path)
    plt.close(fig)


def seleccionar_cuatro_registros(registros: list[dict]) -> list[dict]:
    """Selecciona 250, 300, 350 y 400 mm si existen; caso contrario, 4 equidistantes."""
    objetivos = [250.0, 300.0, 350.0, 400.0]
    por_dist = {round(r["distancia_mm"], 1): r for r in registros}
    if all(d in por_dist for d in objetivos):
        return [por_dist[d] for d in objetivos]

    n = len(registros)
    if n <= 4:
        return registros
    indices = np.linspace(0, n - 1, 4, dtype=int)
    return [registros[int(i)] for i in indices]


def generar_ecos_superpuestos(registros: list[dict], out_path: Path) -> None:
    """Grafica las formas de onda promedio centradas en 4 distancias representativas."""
    seleccion = seleccionar_cuatro_registros(registros)
    fig, axes = plt.subplots(len(seleccion), 1, figsize=(11, 2.4 * len(seleccion)), sharex=True, dpi=150)
    if len(seleccion) == 1:
        axes = [axes]

    for ax, r in zip(axes, seleccion):
        promedio = np.mean(r["shots"], axis=1)
        centrada = promedio - np.mean(promedio)
        tof_us = (2.0 * (r["distancia_mm"] / 1000.0) / r["velocidad_sonido_ms"]) * 1e6

        ax.plot(r["time_us"], centrada, linewidth=0.9, color="#1f77b4", label="Promedio coherente")
        ax.axvline(tof_us, color="red", linestyle="--", linewidth=1.2, label=f"TOF teorico = {tof_us:.1f} us")
        ax.set_ylabel("ADC (centrado)")
        ax.set_title(
            f"d = {r['distancia_mm']:.1f} mm | T = {r['temperatura_c']:.2f} C | "
            f"v = {r['velocidad_sonido_ms']:.2f} m/s ({r['shots'].shape[1]} disparos)",
            fontsize=9,
        )
        ax.legend(loc="upper right", fontsize=8)
        ax.grid(alpha=0.3)

    axes[-1].set_xlabel("Tiempo desde disparo [us]")
    fig.suptitle("Formas de Onda Crudas Promedio en Distancias Representativas", fontsize=11)
    fig.tight_layout()
    fig.savefig(out_path)
    plt.close(fig)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Genera graficas de validacion (B-scan y ecos promedio) a partir de los CSV crudos."
    )
    parser.add_argument("--input-dir", type=Path, default=DEFAULT_IN_DIR, help="Carpeta con archivos b1mm_d*.csv.")
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUT_DIR, help="Carpeta de salida para las graficas PNG.")
    parser.add_argument("--start", type=int, default=250, help="Distancia inicial esperada en mm (defecto: 250).")
    parser.add_argument("--end", type=int, default=400, help="Distancia final esperada en mm (defecto: 400).")
    args = parser.parse_args()

    archivos = sorted(args.input_dir.glob("b1mm_d*mm.csv"))
    if not archivos:
        print(f"ERROR: No se encontraron archivos 'b1mm_d*mm.csv' en {args.input_dir}")
        sys.exit(1)

    registros = []
    for ruta in archivos:
        try:
            registros.append(leer_csv_crudo(ruta))
        except Exception as exc:
            print(f"[!] Omitiendo {ruta.name} por error de lectura: {exc}")

    if not registros:
        print("ERROR: No se pudo cargar ningun CSV valido.")
        sys.exit(1)

    registros.sort(key=lambda r: r["distancia_mm"])

    # Reporte de auditoria en consola
    esperadas = set(range(args.start, args.end + 1))
    presentes = {int(round(r["distancia_mm"])) for r in registros}
    faltantes = sorted(esperadas - presentes)
    temps = [r["temperatura_c"] for r in registros]
    saturados = [r["ruta"].name for r in registros if r["saturado"]]

    print("\n=== REPORTE DE AUDITORIA DEL DATASET ===")
    print(f"Archivos leidos     : {len(registros)} / {len(esperadas)} esperados ({args.start}..{args.end} mm)")
    print(f"Temperatura (C)     : min={min(temps):.2f} | media={np.mean(temps):.2f} | max={max(temps):.2f}")
    print(f"Archivos saturados  : {len(saturados)}")
    if saturados:
        print(f"  Ejemplos saturados: {', '.join(saturados[:10])}")
    if faltantes:
        muestra_falt = ", ".join(str(d) for d in faltantes[:15])
        sufijo = "..." if len(faltantes) > 15 else ""
        print(f"Distancias faltantes ({len(faltantes)}): {muestra_falt}{sufijo}")
    else:
        print("Distancias faltantes: Ninguna (barrido completo)")

    args.output_dir.mkdir(parents=True, exist_ok=True)
    ruta_bscan = args.output_dir / "bscan_barrido_1mm_250_400mm.png"
    ruta_ecos = args.output_dir / "ecos_superpuestos_250_400mm.png"

    generar_bscan(registros, ruta_bscan)
    generar_ecos_superpuestos(registros, ruta_ecos)

    print("\nGraficas generadas:")
    print(f"  - {ruta_bscan}")
    print(f"  - {ruta_ecos}")


if __name__ == "__main__":
    main()

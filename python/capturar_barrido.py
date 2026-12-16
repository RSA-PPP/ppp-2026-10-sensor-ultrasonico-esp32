#!/usr/bin/env python3
"""
Script interactivo de adquisicion de muestras crudas ADC desde ESP32-S3.
Proyecto: RSA-PPP-2026-10 (Sensor Ultrasonico de Nivel - Maqueta RSA)

Uso rapido:
    python python/capturar_barrido.py --port COM5
    python python/capturar_barrido.py                  # selector interactivo de puerto COM
"""

import argparse
import csv
import math
import sys
import time
from datetime import datetime
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("ERROR: Falta la libreria 'pyserial'. Instalala con:")
    print("    pip install -r python/requirements.txt")
    sys.exit(1)

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT_DIR = REPO_ROOT / "data" / "raw_samples" / "barrido_1mm_250_400mm"


def seleccionar_puerto() -> str:
    """Lista los puertos COM disponibles y permite seleccionar uno por indice."""
    puertos = list(list_ports.comports())
    if not puertos:
        print("ERROR: No se encontro ningun puerto serial/COM conectado.")
        sys.exit(1)

    print("\nPuertos seriales detectados:")
    for idx, p in enumerate(puertos, start=1):
        print(f"  [{idx}] {p.device} - {p.description}")

    while True:
        eleccion = input("Seleccione el numero de puerto (o 'q' para salir): ").strip()
        if eleccion.lower() == "q":
            sys.exit(0)
        if eleccion.isdigit():
            i = int(eleccion)
            if 1 <= i <= len(puertos):
                return puertos[i - 1].device
        print("Seleccion invalida. Intente nuevamente.")


def verificar_conexion(ser: serial.Serial) -> bool:
    """Envia PING al ESP32-S3 y verifica la respuesta PONG del firmware oficial."""
    time.sleep(1.5)  # Esperar posible reinicio del ESP32-S3 al abrir el puerto
    ser.reset_input_buffer()

    for _ in range(3):
        ser.write(b"PING\n")
        ser.flush()
        deadline = time.time() + 2.0
        while time.time() < deadline:
            linea = ser.readline().decode("utf-8", errors="ignore").strip()
            if linea.startswith("PONG,RSA-PPP-2026-10"):
                print(f"Conexion verificada: {linea}")
                return True
    return False


def solicitar_captura(ser: serial.Serial, num_shots: int, tx_cycles: int, timeout_s: float = 15.0):
    """Envia CAP,<num_shots>,<tx_cycles> y parsea el bloque estructurado de respuesta."""
    ser.reset_input_buffer()
    cmd = f"CAP,{num_shots},{tx_cycles}\n".encode("ascii")
    ser.write(cmd)
    ser.flush()

    meta: dict[str, str] = {}
    shots: list[list[int]] = []
    en_captura = False
    deadline = time.time() + timeout_s

    while time.time() < deadline:
        raw = ser.readline()
        if not raw:
            continue
        linea = raw.decode("utf-8", errors="ignore").strip()
        if not linea:
            continue

        if linea.startswith("ERROR,"):
            raise RuntimeError(f"ESP32-S3 reporto error: {linea}")

        if linea == "BEGIN_CAPTURE":
            en_captura = True
            meta.clear()
            shots.clear()
            continue

        if not en_captura:
            continue

        if linea.startswith("META,"):
            partes = linea.split(",", 2)
            if len(partes) == 3:
                meta[partes[1]] = partes[2]
        elif linea.startswith("SHOT,"):
            partes = linea.split(",")
            valores = [int(v) for v in partes[2:]]
            shots.append(valores)
        elif linea == "END_CAPTURE,OK":
            return meta, shots

    raise TimeoutError(f"Tiempo agotado ({timeout_s:.0f} s) esperando END_CAPTURE,OK del ESP32-S3.")


def validar_captura(meta: dict[str, str], shots: list[list[int]], expected_shots: int) -> dict:
    """Valida integridad de metadatos, temperatura, longitud de disparos y saturacion ADC."""
    temp_valid = int(meta.get("temp_valid", "0"))
    if temp_valid != 1:
        raise ValueError("Sensor DS18B20 sin lectura valida (temp_valid=0). Revise el cableado en GPIO4.")

    temp_c = float(meta["temp_c"])
    fs_hz = int(meta["fs_hz"])
    dt_us = float(meta["dt_us"])
    tx_hz = int(meta["tx_hz"])
    tx_cycles = int(meta["tx_cycles"])
    num_samples = int(meta["num_samples"])
    num_shots = int(meta["num_shots"])
    adc_bits = int(meta["adc_bits"])

    if num_shots != expected_shots or len(shots) != expected_shots:
        raise ValueError(f"Se esperaban {expected_shots} disparos, se recibieron {len(shots)}.")

    for idx, s in enumerate(shots, start=1):
        if len(s) != num_samples:
            raise ValueError(f"Disparo {idx} incompleto: {len(s)} de {num_samples} muestras.")

    adc_max_val = (1 << adc_bits) - 1
    min_adc = min(min(s) for s in shots)
    max_adc = max(max(s) for s in shots)
    saturado = (min_adc <= 0) or (max_adc >= adc_max_val)

    return {
        "temp_c": temp_c,
        "fs_hz": fs_hz,
        "dt_us": dt_us,
        "tx_hz": tx_hz,
        "tx_cycles": tx_cycles,
        "num_samples": num_samples,
        "num_shots": num_shots,
        "adc_bits": adc_bits,
        "min_adc": min_adc,
        "max_adc": max_adc,
        "saturado": saturado,
    }


def guardar_csv(ruta_csv: Path, distancia_mm: int, info: dict, shots: list[list[int]]) -> None:
    """Guarda el CSV en el formato oficial de RSA-PPP-2026-10 de manera atomica."""
    ruta_csv.parent.mkdir(parents=True, exist_ok=True)
    v_sonido = 331.45 * math.sqrt(1.0 + info["temp_c"] / 273.15)
    fecha_hora = datetime.now().strftime("%Y-%m-%dT%H:%M:%S")

    metadatos = [
        ("codigo_proyecto", "RSA-PPP-2026-10"),
        ("barrido", "b1mm"),
        ("distancia_real_mm", f"{float(distancia_mm):.1f}"),
        ("temperatura_c", f"{info['temp_c']:.2f}"),
        ("velocidad_sonido_ms", f"{v_sonido:.2f}"),
        ("fs_real_hz", str(info["fs_hz"])),
        ("dt_us", f"{info['dt_us']:.3f}"),
        ("tx_hz", str(info["tx_hz"])),
        ("tx_cycles", str(info["tx_cycles"])),
        ("num_muestras", str(info["num_samples"])),
        ("num_disparos", str(info["num_shots"])),
        ("adc_resolucion_bits", str(info["adc_bits"])),
        ("fecha_hora", fecha_hora),
    ]

    num_shots = info["num_shots"]
    num_samples = info["num_samples"]
    dt_us = info["dt_us"]
    columnas = ["sample_idx", "time_us"] + [f"shot_{i:02d}" for i in range(1, num_shots + 1)]

    ruta_tmp = ruta_csv.with_suffix(".csv.tmp")
    with ruta_tmp.open("w", newline="", encoding="utf-8") as f:
        for clave, valor in metadatos:
            f.write(f"# {clave}: {valor}\n")
        writer = csv.writer(f)
        writer.writerow(columnas)
        for idx in range(num_samples):
            time_us = f"{idx * dt_us:.3f}"
            fila = [idx, time_us] + [shots[d][idx] for d in range(num_shots)]
            writer.writerow(fila)

    ruta_tmp.replace(ruta_csv)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Captura guiada del barrido de muestras crudas ADC desde ESP32-S3 (RSA-PPP-2026-10)."
    )
    parser.add_argument("--port", type=str, default=None, help="Puerto serial (ej. COM5). Si se omite, se selecciona interactivamente.")
    parser.add_argument("--baud", type=int, default=115200, help="Velocidad serial en bps (defecto: 115200).")
    parser.add_argument("--start", type=int, default=250, help="Distancia inicial en mm (defecto: 250).")
    parser.add_argument("--end", type=int, default=400, help="Distancia final en mm inclusive (defecto: 400).")
    parser.add_argument("--step", type=int, default=1, help="Incremento entre posiciones en mm (defecto: 1).")
    parser.add_argument("--shots", type=int, default=10, help="Numero de disparos por posicion (defecto: 10).")
    parser.add_argument("--tx-cycles", type=int, default=5, help="Ciclos de rafaga TX a 40 kHz (defecto: 5).")
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUT_DIR, help="Carpeta de salida para los archivos CSV.")
    args = parser.parse_args()

    if args.step <= 0 or args.end < args.start:
        print("ERROR: Rango de distancias invalido (--start, --end, --step).")
        sys.exit(1)

    puerto = args.port or seleccionar_puerto()
    distancias = list(range(args.start, args.end + 1, args.step))
    total = len(distancias)

    args.output_dir.mkdir(parents=True, exist_ok=True)

    print(f"\nAbriendo puerto {puerto} a {args.baud} bps...")
    try:
        ser = serial.Serial(puerto, args.baud, timeout=0.5)
    except serial.SerialException as exc:
        print(f"ERROR al abrir {puerto}: {exc}")
        sys.exit(1)

    with ser:
        if not verificar_conexion(ser):
            print("ERROR: El ESP32-S3 no respondio a PING. Verifique que tiene cargado el firmware 'captura_raw_adc'.")
            sys.exit(1)

        # Detectar progreso previo para reanudacion automatica
        idx = 0
        while idx < total:
            ruta_existente = args.output_dir / f"b1mm_d{distancias[idx]:03d}mm.csv"
            if ruta_existente.exists() and ruta_existente.stat().st_size > 200:
                idx += 1
            else:
                break

        if idx == total:
            print(f"\nTodas las {total} posiciones ({args.start}..{args.end} mm) ya existen en {args.output_dir}.")
            return

        if idx > 0:
            print(f"Reanudando barrido: {idx}/{total} posiciones ya capturadas. Siguiente: {distancias[idx]} mm.")

        print("\nControles: [Enter]=Capturar | r=Repetir anterior | s=Saltar | q=Salir\n")

        while idx < total:
            dist = distancias[idx]
            ruta_csv = args.output_dir / f"b1mm_d{dist:03d}mm.csv"
            prompt = f">>> [{idx + 1}/{total}] Coloque el blanco en {dist} mm y presione [Enter] (r/s/q): "
            accion = input(prompt).strip().lower()

            if accion == "q":
                print("Sesion finalizada por el usuario. Puede reanudar luego ejecutando el mismo comando.")
                break
            if accion == "r":
                if idx > 0:
                    idx -= 1
                    print(f"Retrocediendo a {distancias[idx]} mm para repetir la captura.")
                else:
                    print("Ya se encuentra en la primera posicion.")
                continue
            if accion == "s":
                print(f"Posicion {dist} mm omitida temporalmente.")
                idx += 1
                continue
            if accion != "":
                print("Opcion no reconocida. Use [Enter], 'r', 's' o 'q'.")
                continue

            print(f"    Capturando {args.shots} disparos (TX={args.tx_cycles} ciclos) en {dist} mm...", end=" ", flush=True)
            try:
                meta, shots = solicitar_captura(ser, args.shots, args.tx_cycles)
                info = validar_captura(meta, shots, args.shots)
                guardar_csv(ruta_csv, dist, info, shots)
            except Exception as exc:
                print("FALLO")
                print(f"    [!] {exc}")
                print("    Archivo NO guardado. Corrija el problema e intente de nuevo en esta misma posicion.")
                continue

            alerta = " | [ALERTA: SATURACION ADC]" if info["saturado"] else ""
            print(
                f"OK -> {ruta_csv.name} | Temp: {info['temp_c']:.2f} C | "
                f"ADC min/max: {info['min_adc']}/{info['max_adc']}{alerta}"
            )
            idx += 1

        print("\nCaptura finalizada.")


if __name__ == "__main__":
    main()

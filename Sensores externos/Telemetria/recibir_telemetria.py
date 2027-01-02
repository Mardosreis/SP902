import argparse
import csv
import struct
import sys
import time
import serial

# Cabecera de sincronismo definida en test_telemetria_lora.ino
HEADER = b"\xAA\x55"

# Formato little-endian (<) equivalente a TramaTelemetria (16 bytes):
# B (hdr1), B (hdr2), I (timestamp_ms), H (rpm), H (freno_del),
# H (freno_tras), h (temp_agua), B (marcha), B (checksum)
FRAME_FMT = "<2BI3Hh2B"
FRAME_SIZE = struct.calcsize(FRAME_FMT)  # 16 bytes


def calcular_checksum(data: bytes) -> int:
    """XOR de todos los bytes excepto el último (el propio checksum)."""
    chk = 0
    for b in data:
        chk ^= b
    return chk


def main():
    parser = argparse.ArgumentParser(
        description="Receptor de telemetría LoRa (DX-LR31-433T22S) - FIUBA Racing Team"
    )
    parser.add_argument("--port", required=True, help="Puerto serie (ej. COM4 o /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=115200, help="Baudrate UART (default: 115200)")
    parser.add_argument("--csv", default="", help="Ruta de archivo CSV para guardar el log (opcional)")
    parser.add_argument(
        "--rssi",
        action="store_true",
        help="Activar si el receptor tiene AT+DRSSI1 (lee 1 byte extra de RSSI al final)",
    )
    args = parser.parse_args()

    packet_size = FRAME_SIZE + (1 if args.rssi else 0)

    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.5)
    except serial.SerialException as e:
        print(f"[ERROR] No se pudo abrir el puerto {args.port}: {e}")
        sys.exit(1)

    csv_file = None
    csv_writer = None
    if args.csv:
        csv_file = open(args.csv, "w", newline="", encoding="utf-8")
        csv_writer = csv.writer(csv_file)
        csv_writer.writerow(
            ["pc_time_s", "timestamp_ms", "rpm", "freno_del_bar", "freno_tras_bar", "temp_agua_c", "marcha", "rssi_dbm"]
        )

    print(f"[OK] Escuchando {args.port} a {args.baud} bps | Frame={FRAME_SIZE} B | RSSI={'ON' if args.rssi else 'OFF'}")
    print("Presioná Ctrl+C para salir.\n")

    buffer = bytearray()
    recibidos = 0
    errores_chk = 0
    t_inicio = time.time()

    try:
        while True:
            chunk = ser.read(64)
            if chunk:
                buffer.extend(chunk)

            # Buscar cabecera 0xAA 0x55 y procesar paquetes completos
            while len(buffer) >= packet_size:
                idx = buffer.find(HEADER)
                if idx == -1:
                    # Conservar el último byte por si es el inicio (0xAA) de la próxima cabecera
                    if buffer.endswith(b"\xAA"):
                        buffer = bytearray(b"\xAA")
                    else:
                        buffer.clear()
                    break

                if idx > 0:
                    # Descartar bytes basura previos a la cabecera
                    del buffer[:idx]

                if len(buffer) < packet_size:
                    break

                raw_frame = bytes(buffer[:FRAME_SIZE])
                rssi_dbm = None
                if args.rssi:
                    rssi_byte = buffer[FRAME_SIZE]
                    rssi_dbm = -(0xFF - rssi_byte)

                del buffer[:packet_size]

                # Validar checksum
                chk_calc = calcular_checksum(raw_frame[:-1])
                chk_recv = raw_frame[-1]
                if chk_calc != chk_recv:
                    errores_chk += 1
                    print(f"[WARN] Checksum inválido (calc=0x{chk_calc:02X}, recv=0x{chk_recv:02X}) | err={errores_chk}")
                    continue

                # Desempaquetar datos
                _, _, ts_ms, rpm, p_del, p_tras, t_agua, marcha, _ = struct.unpack(FRAME_FMT, raw_frame)
                p_del_bar = p_del / 10.0
                p_tras_bar = p_tras / 10.0
                t_agua_c = t_agua / 10.0
                recibidos += 1

                rssi_str = f" | RSSI={rssi_dbm:4d} dBm" if rssi_dbm is not None else ""
                print(
                    f"[#{recibidos:04d}] t={ts_ms:7d} ms | RPM={rpm:5d} | "
                    f"FrenoD={p_del_bar:5.1f} bar | FrenoT={p_tras_bar:5.1f} bar | "
                    f"Agua={t_agua_c:5.1f} °C | Marcha={marcha}{rssi_str}"
                )

                if csv_writer:
                    csv_writer.writerow(
                        [f"{time.time() - t_inicio:.3f}", ts_ms, rpm, p_del_bar, p_tras_bar, t_agua_c, marcha, rssi_dbm]
                    )

    except KeyboardInterrupt:
        print(f"\n[FIN] Tramas válidas: {recibidos} | Errores checksum: {errores_chk}")
    finally:
        ser.close()
        if csv_file:
            csv_file.close()
            print(f"[OK] Log guardado en: {args.csv}")


if __name__ == "__main__":
    main()
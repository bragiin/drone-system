#!/usr/bin/env python3
"""Генератор фейкового UDP-трафика телеметрии для теста сервера.

Формат пакета строго совпадает с WireTelemetry из include/telemetry/protocol.hpp:
  big-endian, 32 байта: magic(I) version(H) drone_id(I) lat_e7(i) lon_e7(i)
                        alt_mm(i) battery_centi(H) timestamp_ms(Q)

Запуск:  python fake_traffic.py [host] [port] [drones] [hz]
"""
import math
import socket
import struct
import sys
import time

MAGIC, VERSION = 0x55415654, 1
HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 9000
DRONES = int(sys.argv[3]) if len(sys.argv) > 3 else 50
HZ = float(sys.argv[4]) if len(sys.argv) > 4 else 5.0

# '>' = big-endian (network order). Сумма размеров = 32 == sizeof(WireTelemetry).
FMT = ">IHIiiiHQ"
assert struct.calcsize(FMT) == 32, struct.calcsize(FMT)

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
base_lat, base_lon = 50.4501, 30.5234  # окрестности Киева
phase = 0.0

print(f"Sending telemetry for {DRONES} drones to {HOST}:{PORT} at {HZ} Hz each. Ctrl+C to stop.")
try:
    while True:
        for did in range(1, DRONES + 1):
            a = phase + did * 0.3
            pkt = struct.pack(
                FMT,
                MAGIC, VERSION, did,
                round((base_lat + 0.05 * math.sin(a)) * 1e7),        # latitude_e7
                round((base_lon + 0.05 * math.cos(a)) * 1e7),        # longitude_e7
                round((100.0 + 20.0 * math.sin(a * 2)) * 1e3),       # altitude_mm
                round((20.0 + 80.0 * abs(math.cos(a * 0.1))) * 100), # battery_centi
                int(time.time() * 1000),                             # timestamp_ms
            )
            sock.sendto(pkt, (HOST, PORT))
        phase += 0.05
        time.sleep(1.0 / HZ)
except KeyboardInterrupt:
    print("\nstopped")

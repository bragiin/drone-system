# ============================================================
#  C++ телеметрия: telemetry_server (backend) + traffic_gen.
#
#  Сборка строго g++ (НЕ clang): на корутинах Boost.Asio clang давал
#  runtime access violation — проверено в прошлом этапе. GCC работает.
#
#  Один образ переиспользуется двумя сервисами docker-compose (backend и
#  traffic-gen) — отличаются только командой запуска.
#
#  Зависимости берём из apt Ubuntu 24.04: Boost 1.83 (важно: тут есть
#  asio::as_tuple, недоступный в старых Boost), sqlite3, nlohmann-json.
# ============================================================
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        g++ cmake ninja-build \
        libboost-dev libboost-system-dev \
        libsqlite3-dev nlohmann-json3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
# Копируем только то, что нужно для сборки (см. .dockerignore — build/ исключён).
COPY CMakeLists.txt ./
COPY include ./include
COPY src ./src
COPY tools ./tools

# Сборка обоих бинарников. Явно фиксируем компилятор g++.
RUN cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_COMPILER=g++ \
    && cmake --build build

RUN mkdir -p /data

# 9000 — приём UDP-телеметрии, 9001 — раздача WebSocket.
EXPOSE 9000/udp 9001/tcp

# По умолчанию запускается сервер; traffic-gen переопределяет command в compose.
CMD ["/src/build/telemetry_server", "--udp-port", "9000", "--ws-port", "9001", "--db", "/data/telemetry.db"]

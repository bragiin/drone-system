# drone-telemetry

Асинхронный сервер сбора телеметрии для БПЛА/IoT на **C++20**.

* **Ingress (UDP)** — приём непрерывного бинарного потока от множества бортов (Boost.Asio, корутины).
* **Cache** — потокобезопасный in-memory кэш последних координат (`std::shared_mutex`).
* **Persistence** — батч-запись в SQLite отдельным рабочим потоком (паттерн Batching), за интерфейсом `ITelemetryRepository` (легко заменить на PostgreSQL).
* **Egress (WebSocket)** — раздача JSON со state'ом активных бортов клиентам (Boost.Beast + nlohmann/json).

```
                 UDP :9000                                   WebSocket :9001
  [ дроны ] ───────────────►  UdpServer ──► DroneCache ──────────────────►  [ React / клиенты ]
   (binary)   async_receive     (coro)      (shared_mutex)   broadcast 2 Гц
                                   │
                                   ▼ enqueue (неблокирующе)
                              DbWorker (jthread)
                                   │ батч раз в 1 c / по 256 записей
                                   ▼
                          ITelemetryRepository ──► SQLite (WAL)  [→ PostgreSQL]
```

## Структура проекта

```
drone-telemetry/
├─ CMakeLists.txt            # сборка: telemetry_core + telemetry_server + traffic_gen
├─ CMakePresets.json         # пресеты для VS Code CMake Tools (vcpkg + Ninja)
├─ vcpkg.json                # манифест зависимостей (Boost, nlohmann-json, sqlite3)
├─ .clangd                   # clangd: брать флаги из build/compile_commands.json
├─ include/telemetry/
│  ├─ protocol.hpp           # БИНАРНЫЙ формат (#pragma pack, BE), encode/decode
│  ├─ drone_cache.hpp        # in-memory кэш координат
│  ├─ i_repository.hpp       # абстракция БД (точка подмены на PostgreSQL)
│  ├─ sqlite_repository.hpp  # реализация на sqlite3
│  ├─ db_worker.hpp          # батчинг-воркер (очередь + jthread)
│  ├─ udp_server.hpp         # UDP-приёмник (корутина)
│  └─ ws_server.hpp          # WebSocket-раздача (Beast)
├─ src/                      # .cpp-реализации перечисленного выше + main.cpp
└─ tools/
   └─ traffic_gen.cpp        # генератор фейкового UDP-трафика
```

## Зависимости

* C++20-компилятор (Clang 16+/GCC 12+/MSVC 19.3+), CMake ≥ 3.21, Ninja.
* Boost ≥ 1.81 (Asio, Beast, Endian, System), nlohmann-json, sqlite3.

---

## Сборка

### Вариант A — Windows: winlibs **GCC/MinGW** (рекомендуется vcpkg)

У тебя уже есть `cmake`, `ninja`, `g++`/`gcc`, `git`. Не хватает только библиотек —
ставим их через vcpkg с MinGW-триплетом.

> ⚠️ **Компилятор — g++, не clang++.** На этой связке winlibs (Clang 16 + MinGW/libstdc++)
> clang++ компилирует проект без ошибок, но бинарник падает с access violation
> (`0xC0000005`) в ramp-коде корутин Boost.Asio при первом `co_spawn`. **g++ 12.2**
> работает стабильно и совпадает с компилятором, которым vcpkg собирает Boost.
> Поэтому пресет ниже — `windows-gcc`. (Проверено сборкой и сквозным smoke-тестом.)

```powershell
# 1) Один раз поставить vcpkg
git clone https://github.com/microsoft/vcpkg C:\dev\vcpkg
C:\dev\vcpkg\bootstrap-vcpkg.bat        # скачает готовый vcpkg.exe

# 2) Прописать VCPKG_ROOT (постоянно — setx VCPKG_ROOT C:\dev\vcpkg)
$env:VCPKG_ROOT = "C:\dev\vcpkg"

# 3) Конфигурация: пресет тянет toolchain vcpkg и ставит Boost под MinGW.
#    Первый раз vcpkg собирает Boost ~10-20 мин — это нормально.
cd C:\Users\User\drone-telemetry
cmake --preset windows-gcc

# 4) Сборка
cmake --build build
```

Готовые бинарники: `build\telemetry_server.exe` и `build\traffic_gen.exe`.

> Для запуска рядом с exe нужны DLL (`libsqlite3.dll` и пр.) — vcpkg-интеграция
> копирует их к бинарю автоматически. Плюс каталог winlibs `...\mingw64\bin` должен
> быть в `PATH` (оттуда грузятся `libstdc++-6 / libgcc_s_seh-1 / libwinpthread-1`).

### Вариант B — Linux / macOS (или Windows c MSVC)

```bash
export VCPKG_ROOT=/path/to/vcpkg
cmake --preset default
cmake --build build
```

На Debian/Ubuntu можно и без vcpkg, системными пакетами:

```bash
sudo apt install libboost-all-dev nlohmann-json3-dev libsqlite3-dev ninja-build cmake
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

### VS Code

1. Расширения: **CMake Tools** + **clangd** (отключи IntelliSense от Microsoft C/C++, чтобы не конфликтовал с clangd).
2. Задай `VCPKG_ROOT` в окружении (или в `.vscode/settings.json` → `cmake.environment`).
3. Палитра → **CMake: Select Configure Preset** → `windows-gcc` → **CMake: Configure**.
4. clangd автоматически подхватит `build/compile_commands.json` (см. `.clangd`), и все «красные» подсказки про Boost/`std::span`/`jthread` исчезнут. (clangd как индексатор работает и с проектом, собранным g++.)

---

## Запуск

```powershell
# Терминал 1 — сервер (порты и путь к БД настраиваются флагами)
.\build\telemetry_server.exe --udp-port 9000 --ws-port 9001 --db telemetry.db
```

Останавливается по `Ctrl+C` — сервер дописывает остаток очереди в БД и выходит чисто.

---

## Генерация фейкового UDP-трафика

### Способ 1 — встроенный генератор (тот же wire-формат, что у сервера)

```powershell
# Терминал 2: 100 бортов по 10 пакетов/сек каждый
.\build\traffic_gen.exe 127.0.0.1 9000 100 10
```

### Способ 2 — Python (без сборки; формат строго совпадает с protocol.hpp)

`tools/fake_traffic.py`:

```python
import socket, struct, time, math

MAGIC, VER = 0x55415654, 1
HOST, PORT = "127.0.0.1", 9000
DRONES, HZ = 50, 5.0

# '>' = big-endian; I H I i i i H Q  ->  4+2+4+4+4+4+2+8 = 32 байта (== sizeof(WireTelemetry))
FMT = ">IHIiiiHQ"
assert struct.calcsize(FMT) == 32

s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
phase = 0.0
base_lat, base_lon = 50.4501, 30.5234
while True:
    for did in range(1, DRONES + 1):
        a = phase + did * 0.3
        pkt = struct.pack(
            FMT, MAGIC, VER, did,
            round((base_lat + 0.05*math.sin(a)) * 1e7),   # latitude_e7
            round((base_lon + 0.05*math.cos(a)) * 1e7),   # longitude_e7
            round((100 + 20*math.sin(a*2)) * 1e3),        # altitude_mm
            round((20 + 80*abs(math.cos(a*0.1))) * 100),  # battery_centi
            int(time.time() * 1000),                      # timestamp_ms
        )
        s.sendto(pkt, (HOST, PORT))
    phase += 0.05
    time.sleep(1.0 / HZ)
```

```powershell
python tools\fake_traffic.py
```

---

## Проверка раздачи (WebSocket)

В браузерной консоли (DevTools):

```js
const ws = new WebSocket("ws://127.0.0.1:9001");
ws.onmessage = (e) => console.log(JSON.parse(e.data));
```

Или из CLI через [websocat](https://github.com/vi/websocat):

```powershell
websocat ws://127.0.0.1:9001
```

Формат кадра, который шлёт сервер ~2 раза в секунду:

```json
{
  "type": "drones",
  "count": 50,
  "drones": [
    { "id": 1, "lat": 50.45, "lon": 30.57, "alt": 119.9, "battery": 87.3, "ts": 1717142400123 }
  ]
}
```

## Проверка БД

```powershell
sqlite3 telemetry.db "SELECT drone_id, COUNT(*), MAX(timestamp_ms) FROM telemetry GROUP BY drone_id LIMIT 5;"
```

---

## Замена SQLite на PostgreSQL

1. Реализовать `PgRepository : public ITelemetryRepository` (например, на `libpqxx`);
   в `insert_batch` использовать `COPY ... FROM STDIN` или multi-row `INSERT` в одной транзакции.
2. В `src/main.cpp` поменять одну строку:
   `auto repo = std::make_unique<PgRepository>(conn_string);`
3. Добавить `libpqxx` в `vcpkg.json` и слинковать в `CMakeLists.txt`.

Ни `DbWorker`, ни сетевой слой при этом не меняются — они зависят только от интерфейса.

#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>          // std::unique_lock (нужен явно: <shared_mutex> его не тянет)
#include <shared_mutex>
#include <unordered_map>
#include <vector>

#include "telemetry/protocol.hpp"

namespace telemetry {

// Снимок последнего известного состояния одного борта в in-memory кэше.
struct DroneState {
    std::uint32_t drone_id     = 0;
    double        latitude     = 0.0;
    double        longitude    = 0.0;
    double        altitude_m   = 0.0;
    double        battery      = 0.0;
    std::int64_t  timestamp_ms = 0;   // время измерения (из самого пакета)
    std::chrono::steady_clock::time_point last_seen{};  // когда МЫ приняли пакет
};

// ---------------------------------------------------------------------------
//  DroneCache — потокобезопасный кэш "последних координат" всех бортов.
//
//  Профиль доступа: МНОГО читателей (каждая WebSocket-сессия раз в ~0.5 c строит
//  снимок) и частые точечные записи (поток UDP). Это эталонный кейс для
//  std::shared_mutex:
//    * читатели берут shared-lock и НЕ мешают друг другу;
//    * писатель берёт unique-lock лишь на момент одной вставки в map.
//
//  Альтернатива из ТЗ — boost::asio::strand (сериализовать доступ через strand).
//  Здесь выбран shared_mutex: читателей много и они на разных потоках пула,
//  RW-блокировка даёт меньше contention, чем общий strand-«бутылочное горлышко».
// ---------------------------------------------------------------------------
class DroneCache {
public:
    // Вставка/обновление по drone_id. Вызывается из UDP-корутины (горячий путь).
    void upsert(const Telemetry& t);

    // Снимок бортов, "живых" за последние max_age. Возвращаем КОПИЮ, поэтому
    // дорогую JSON-сериализацию можно делать уже без удержания блокировки.
    [[nodiscard]] std::vector<DroneState> snapshot_active(
        std::chrono::seconds max_age = std::chrono::seconds{15}) const;

    [[nodiscard]] std::size_t size() const;

private:
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::uint32_t, DroneState> drones_;
};

}  // namespace telemetry

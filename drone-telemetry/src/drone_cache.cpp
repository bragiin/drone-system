#include "telemetry/drone_cache.hpp"

#include <mutex>         // std::unique_lock — подключаем явно по месту использования
#include <shared_mutex>  // std::shared_lock

namespace telemetry {

void DroneCache::upsert(const Telemetry& t) {
    DroneState s{
        .drone_id     = t.drone_id,
        .latitude     = t.latitude,
        .longitude    = t.longitude,
        .altitude_m   = t.altitude_m,
        .battery      = t.battery,
        .timestamp_ms = t.timestamp_ms,
        .last_seen    = std::chrono::steady_clock::now(),
    };

    // Эксклюзивная блокировка ТОЛЬКО на момент записи в map — держим максимально
    // коротко, чтобы не тормозить читателей (WS-сессии).
    std::unique_lock lock(mutex_);
    drones_[t.drone_id] = s;
}

std::vector<DroneState> DroneCache::snapshot_active(std::chrono::seconds max_age) const {
    const auto now = std::chrono::steady_clock::now();

    std::vector<DroneState> result;
    {
        // Разделяемая (read) блокировка: несколько WS-сессий читают параллельно,
        // не мешая друг другу. Копируем "живые" борта в локальный вектор.
        std::shared_lock lock(mutex_);
        result.reserve(drones_.size());
        for (const auto& [id, state] : drones_) {
            if (now - state.last_seen <= max_age) {
                result.push_back(state);
            }
        }
    }  // <-- блокировка отпущена здесь; сериализация в JSON идёт уже без неё
    return result;
}

std::size_t DroneCache::size() const {
    std::shared_lock lock(mutex_);
    return drones_.size();
}

}  // namespace telemetry

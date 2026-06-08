#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>

#include <boost/endian/conversion.hpp>

namespace telemetry {

// ---------------------------------------------------------------------------
//  Wire-формат пакета телеметрии (то, что реально летит по UDP).
// ---------------------------------------------------------------------------
//  Данные приходят непрерывным потоком от множества БПЛА в бинарном виде.
//  Чтобы раскладка структуры не зависела от компилятора/ABI, мы:
//    1) упаковываем её в 1 байт (#pragma pack) — без выравнивающих "дыр";
//    2) фиксируем порядок байт как BIG-ENDIAN (network byte order).
//
//  Координаты передаём НЕ как double, а как целые с фиксированной точкой
//  (приём из MAVLink): градусы * 1e7. Это:
//    * убирает неоднозначность сериализации float между платформами;
//    * даёт детерминированную точность ~1.1 см у экватора;
//    * компактно и удобно для CRC/диффов.
//
//  PROD-замечание: в боевом протоколе сюда же стоит добавить CRC16/CRC32 в конец
//  пакета и порядковый номер (seq) для детекции потерь. Опущено для краткости.
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kProtocolMagic   = 0x55415654;  // 'UAVT' — быстрый фильтр "свой/чужой"
inline constexpr std::uint16_t kProtocolVersion = 1;

#pragma pack(push, 1)
struct WireTelemetry {
    std::uint32_t magic;          // kProtocolMagic
    std::uint16_t version;        // версия протокола
    std::uint32_t drone_id;       // уникальный идентификатор борта
    std::int32_t  latitude_e7;    // широта,  градусы * 1e7   (-90e7  .. 90e7)
    std::int32_t  longitude_e7;   // долгота, градусы * 1e7   (-180e7 .. 180e7)
    std::int32_t  altitude_mm;    // высота над эллипсоидом, миллиметры
    std::uint16_t battery_centi;  // заряд батареи, 0..10000 (= 0.00 .. 100.00 %)
    std::uint64_t timestamp_ms;   // момент измерения, Unix-время в миллисекундах
};
#pragma pack(pop)

// Контракт размера: одинаков на отправителе и получателе. Если кто-то случайно
// уберёт #pragma pack — сборка упадёт здесь, а не в рантайме на проде.
static_assert(sizeof(WireTelemetry) == 32, "Wire layout must be exactly 32 bytes (packed)");

// ---------------------------------------------------------------------------
//  Native-представление: с чем удобно работать в коде (SI-единицы, double).
// ---------------------------------------------------------------------------
struct Telemetry {
    std::uint32_t drone_id     = 0;
    double        latitude     = 0.0;   // градусы
    double        longitude    = 0.0;   // градусы
    double        altitude_m   = 0.0;   // метры
    double        battery      = 0.0;   // проценты, 0..100
    std::int64_t  timestamp_ms = 0;     // Unix epoch, миллисекунды
};

// ---------------------------------------------------------------------------
//  decode(): сырые байты из сокета -> Telemetry, с валидацией и конвертацией BE.
//  Возвращает nullopt, если пакет короткий / магия не та / версия чужая.
//  noexcept: горячий путь приёмника не должен бросать на мусорном трафике.
// ---------------------------------------------------------------------------
[[nodiscard]] inline std::optional<Telemetry> decode(std::span<const std::byte> buffer) noexcept {
    namespace be = boost::endian;

    if (buffer.size() < sizeof(WireTelemetry)) {
        return std::nullopt;  // обрезанная датаграмма
    }

    WireTelemetry w{};
    // memcpy — безопасный доступ к, возможно, невыровненным сетевым данным
    // (reinterpret_cast<WireTelemetry*>(buf) был бы UB).
    std::memcpy(&w, buffer.data(), sizeof(w));

    // Все поля на проводе — big-endian; приводим к порядку хоста.
    if (be::big_to_native(w.magic) != kProtocolMagic) {
        return std::nullopt;  // не наш протокол / шум
    }
    if (be::big_to_native(w.version) != kProtocolVersion) {
        return std::nullopt;  // несовместимая версия
    }

    Telemetry t{};
    t.drone_id     = be::big_to_native(w.drone_id);
    t.latitude     = be::big_to_native(w.latitude_e7)  / 1e7;
    t.longitude    = be::big_to_native(w.longitude_e7) / 1e7;
    t.altitude_m   = be::big_to_native(w.altitude_mm)  / 1e3;
    t.battery      = be::big_to_native(w.battery_centi) / 100.0;
    t.timestamp_ms = static_cast<std::int64_t>(be::big_to_native(w.timestamp_ms));
    return t;
}

// ---------------------------------------------------------------------------
//  encode(): Telemetry -> wire-байты (big-endian).
//  Используется генератором трафика и юнит-тестами; гарантирует симметрию с
//  decode() (один источник правды для формата).
// ---------------------------------------------------------------------------
[[nodiscard]] inline std::array<std::byte, sizeof(WireTelemetry)> encode(const Telemetry& t) noexcept {
    namespace be = boost::endian;

    WireTelemetry w{};
    w.magic         = be::native_to_big(kProtocolMagic);
    w.version       = be::native_to_big(kProtocolVersion);
    w.drone_id      = be::native_to_big(t.drone_id);
    w.latitude_e7   = be::native_to_big(static_cast<std::int32_t>(std::llround(t.latitude  * 1e7)));
    w.longitude_e7  = be::native_to_big(static_cast<std::int32_t>(std::llround(t.longitude * 1e7)));
    w.altitude_mm   = be::native_to_big(static_cast<std::int32_t>(std::llround(t.altitude_m * 1e3)));
    w.battery_centi = be::native_to_big(static_cast<std::uint16_t>(std::llround(t.battery * 100.0)));
    w.timestamp_ms  = be::native_to_big(static_cast<std::uint64_t>(t.timestamp_ms));

    std::array<std::byte, sizeof(WireTelemetry)> out{};
    std::memcpy(out.data(), &w, sizeof(w));
    return out;
}

}  // namespace telemetry

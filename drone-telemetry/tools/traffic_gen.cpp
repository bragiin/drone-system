// ---------------------------------------------------------------------------
//  traffic_gen — генератор фейкового UDP-трафика телеметрии для тестов сервера.
//
//  Имитирует N бортов: каждый "летит" по окружности и шлёт пакеты с заданной
//  частотой. Использует ТОТ ЖЕ encode() из protocol.hpp, поэтому wire-формат
//  гарантированно совпадает с приёмником (один источник правды о формате).
//
//  Запуск:  traffic_gen [host] [port] [drones] [hz]
//    host   — адрес сервера    (по умолчанию 127.0.0.1)
//    port   — UDP-порт         (по умолчанию 9000)
//    drones — число бортов     (по умолчанию 50)
//    hz     — пакетов/сек/борт (по умолчанию 5)
// ---------------------------------------------------------------------------

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <thread>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include "telemetry/protocol.hpp"

namespace asio = boost::asio;
using asio::ip::udp;
using namespace telemetry;

static std::int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

int main(int argc, char** argv) {
    const std::string host   = argc > 1 ? argv[1] : "127.0.0.1";
    const std::string port   = argc > 2 ? argv[2] : "9000";
    const int         drones = argc > 3 ? std::atoi(argv[3]) : 50;
    const double      hz     = argc > 4 ? std::atof(argv[4]) : 5.0;

    asio::io_context ioc;
    udp::resolver resolver(ioc);
    const udp::endpoint endpoint = *resolver.resolve(udp::v4(), host, port).begin();
    udp::socket socket(ioc);
    socket.open(udp::v4());

    std::cout << "Sending telemetry for " << drones << " drones to " << host << ":" << port
              << " at " << hz << " Hz each. Ctrl+C to stop.\n";

    const auto period = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::duration<double>(1.0 / hz));

    // Базовая точка — окрестности Киева; борты раскиданы по кругу вокруг неё.
    constexpr double base_lat = 50.4501;
    constexpr double base_lon = 30.5234;
    double phase = 0.0;

    for (;;) {
        for (int id = 1; id <= drones; ++id) {
            const double a = phase + id * 0.3;
            Telemetry t{
                .drone_id     = static_cast<std::uint32_t>(id),
                .latitude     = base_lat + 0.05 * std::sin(a),
                .longitude    = base_lon + 0.05 * std::cos(a),
                .altitude_m   = 100.0 + 20.0 * std::sin(a * 2.0),
                // Заряд: пилообразный разряд 100→0 со сдвигом по борту (id * 11),
                // поэтому в любой момент часть бортов оказывается в критической
                // зоне (<20%) — это позволяет наглядно проверять алерты на фронте.
                .battery      = 100.0 - std::fmod(phase * 1.5 + id * 11.0, 100.0),
                .timestamp_ms = now_ms(),
            };
            const auto bytes = encode(t);  // ровно тот же формат, что ждёт сервер
            try {
                socket.send_to(asio::buffer(bytes.data(), bytes.size()), endpoint);
            } catch (const std::exception&) {
                // Бэкенд мог быть временно недоступен (ICMP port unreachable →
                // WSAECONNRESET). UDP без гарантий — просто пропускаем пакет,
                // а не валим генератор.
            }
        }
        phase += 0.05;
        std::this_thread::sleep_for(period);
    }
    return 0;
}

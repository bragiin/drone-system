#include "telemetry/udp_server.hpp"

#include <array>
#include <cstddef>
#include <exception>
#include <iostream>
#include <span>

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/use_awaitable.hpp>

#include "telemetry/protocol.hpp"

namespace telemetry {

namespace asio = boost::asio;
using asio::ip::udp;

UdpServer::UdpServer(asio::io_context& ioc, std::uint16_t port, DroneCache& cache, DbWorker& db)
    : socket_(ioc, udp::endpoint(udp::v4(), port)), cache_(cache), db_(db) {
    // Увеличиваем приёмный буфер ядра: при всплесках трафика от множества бортов
    // это снижает потери датаграмм на уровне ОС (ENOBUFS/overrun).
    socket_.set_option(asio::socket_base::receive_buffer_size(1 << 20));  // 1 MiB
}

void UdpServer::start() {
    // Запускаем корутину приёма. Completion-токен ловит фатальные исключения,
    // чтобы они не "утекли" и не привели к std::terminate.
    asio::co_spawn(socket_.get_executor(), receive_loop(), [](std::exception_ptr ep) {
        if (ep) {
            try {
                std::rethrow_exception(ep);
            } catch (const std::exception& e) {
                std::cerr << "[udp] receive_loop terminated: " << e.what() << '\n';
            }
        }
    });
}

asio::awaitable<void> UdpServer::receive_loop() {
    std::array<std::byte, 2048> buf{};  // одна датаграмма телеметрии << 2 KiB
    udp::endpoint sender;

    std::cout << "[udp] listening on " << socket_.local_endpoint() << '\n';

    for (;;) {
        // redirect_error: получаем ошибку в ec вместо исключения — так удобнее
        // отличать штатную остановку (operation_aborted) от прочих ошибок.
        boost::system::error_code ec;
        const std::size_t n = co_await socket_.async_receive_from(
            asio::buffer(buf), sender,
            asio::redirect_error(asio::use_awaitable, ec));

        if (ec) {
            if (ec == asio::error::operation_aborted) {
                co_return;  // сокет закрыт при остановке сервера — выходим штатно
            }
            // На Windows UDP может вернуть connection_reset (ICMP "port
            // unreachable" от предыдущего получателя) — это НЕ фатально для
            // приёмника, просто продолжаем слушать.
            continue;
        }

        // Декодируем ровно n принятых байт. Битые/чужие пакеты molча отбрасываем
        // (decode вернёт nullopt) — приёмник устойчив к мусору в сети.
        if (const auto t = decode(std::span(buf.data(), n))) {
            cache_.upsert(*t);   // обновляем in-memory состояние борта (O(1))
            db_.enqueue(*t);     // ставим в очередь на батч-запись в БД (не блокирует)
        }
    }
}

}  // namespace telemetry

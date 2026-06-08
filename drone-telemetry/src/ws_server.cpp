#include "telemetry/ws_server.hpp"

#include <exception>
#include <iostream>
#include <string>
#include <utility>  // std::move
#include <vector>

#include <boost/asio/as_tuple.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <nlohmann/json.hpp>

#include "telemetry/drone_cache.hpp"

namespace telemetry {

namespace asio      = boost::asio;
namespace beast     = boost::beast;
namespace websocket = beast::websocket;
using asio::ip::tcp;
using json = nlohmann::json;

namespace {
// Сериализация снимка кэша в JSON-документ для фронтенда.
// Делается ВНЕ блокировки кэша (на копии вектора) — кэш не знает про JSON.
json to_json(const std::vector<DroneState>& drones) {
    json arr = json::array();
    for (const auto& d : drones) {
        arr.push_back({
            {"id",      d.drone_id},
            {"lat",     d.latitude},
            {"lon",     d.longitude},
            {"alt",     d.altitude_m},
            {"battery", d.battery},
            {"ts",      d.timestamp_ms},
        });
    }
    return json{
        {"type",   "drones"},
        {"count",  drones.size()},
        {"drones", std::move(arr)},
    };
}
}  // namespace

WsServer::WsServer(asio::io_context& ioc, std::uint16_t port, DroneCache& cache,
                   std::chrono::milliseconds broadcast_interval)
    : ioc_(ioc), port_(port), cache_(cache), interval_(broadcast_interval) {}

void WsServer::start() {
    asio::co_spawn(ioc_, listen(), [](std::exception_ptr ep) {
        if (ep) {
            try {
                std::rethrow_exception(ep);
            } catch (const std::exception& e) {
                std::cerr << "[ws] listener terminated: " << e.what() << '\n';
            }
        }
    });
}

asio::awaitable<void> WsServer::listen() {
    auto executor = co_await asio::this_coro::executor;
    tcp::acceptor acceptor(executor, tcp::endpoint(tcp::v4(), port_));
    acceptor.set_option(asio::socket_base::reuse_address(true));

    std::cout << "[ws] listening on " << acceptor.local_endpoint() << '\n';

    for (;;) {
        // as_tuple: получаем (error_code, socket) без исключения на ошибке accept.
        auto [ec, socket] = co_await acceptor.async_accept(asio::as_tuple(asio::use_awaitable));
        if (ec) {
            if (ec == asio::error::operation_aborted) co_return;  // остановка сервера
            continue;  // прочие ошибки accept не валят весь listener
        }
        // Каждая принятая сессия — независимая корутина (detached).
        asio::co_spawn(executor, run_session(std::move(socket)), asio::detached);
    }
}

asio::awaitable<void> WsServer::run_session(tcp::socket socket) {
    try {
        websocket::stream<beast::tcp_stream> ws(std::move(socket));

        // Серверные таймауты по умолчанию + наш идентификатор в Server-заголовке.
        ws.set_option(websocket::stream_base::timeout::suggested(beast::role_type::server));
        ws.set_option(websocket::stream_base::decorator([](websocket::response_type& res) {
            res.set(beast::http::field::server, "drone-telemetry/1.0");
        }));

        co_await ws.async_accept(asio::use_awaitable);  // WebSocket-рукопожатие (HTTP Upgrade)

        asio::steady_timer timer(co_await asio::this_coro::executor);
        for (;;) {
            // Снимок берём под shared-lock внутри кэша; JSON-сериализацию делаем
            // уже на копии, без удержания блокировки.
            const std::string payload = to_json(cache_.snapshot_active()).dump();

            ws.text(true);  // отправляем текстовый WS-фрейм (JSON)
            co_await ws.async_write(asio::buffer(payload), asio::use_awaitable);

            timer.expires_after(interval_);
            co_await timer.async_wait(asio::use_awaitable);  // пауза между рассылками
        }
    } catch (const beast::system_error& se) {
        // Штатные случаи: клиент закрыл вкладку / соединение разорвано. Не шумим.
        if (se.code() != websocket::error::closed &&
            se.code() != asio::error::operation_aborted &&
            se.code() != asio::error::connection_reset) {
            std::cerr << "[ws] session error: " << se.code().message() << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "[ws] session error: " << e.what() << '\n';
    }
    co_return;
}

}  // namespace telemetry

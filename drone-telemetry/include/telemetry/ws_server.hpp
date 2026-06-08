#pragma once

#include <chrono>
#include <cstdint>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>

#include "telemetry/drone_cache.hpp"

namespace telemetry {

// ---------------------------------------------------------------------------
//  WsServer (Egress) — раздача текущего состояния всех активных бортов клиентам
//  (React-карта и т.п.) по WebSocket в формате JSON.
//
//  Boost.Beast + корутины: listener принимает TCP-соединения, апгрейдит до
//  WebSocket, и КАЖДАЯ сессия независимо раз в broadcast_interval строит снимок
//  кэша и пушит его клиенту. Чтение кэша безопасно (shared_mutex), поэтому
//  сессии масштабируются по потокам пула без общей write-блокировки.
//
//  Для тысяч клиентов вместо "каждая сессия сама ходит в кэш" имеет смысл модель
//  fan-out: один продюсер раз в N мс публикует снимок в общий канал/брокер, а
//  сессии лишь пересылают готовый буфер. Здесь оставлен простой вариант.
// ---------------------------------------------------------------------------
class WsServer {
public:
    WsServer(boost::asio::io_context& ioc, std::uint16_t port, DroneCache& cache,
             std::chrono::milliseconds broadcast_interval = std::chrono::milliseconds{500});

    void start();

private:
    boost::asio::awaitable<void> listen();
    boost::asio::awaitable<void> run_session(boost::asio::ip::tcp::socket socket);

    boost::asio::io_context&  ioc_;
    std::uint16_t             port_;
    DroneCache&               cache_;
    std::chrono::milliseconds interval_;
};

}  // namespace telemetry

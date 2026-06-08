#pragma once

#include <cstdint>

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/udp.hpp>

#include "telemetry/db_worker.hpp"
#include "telemetry/drone_cache.hpp"

namespace telemetry {

// ---------------------------------------------------------------------------
//  UdpServer (Ingress) — приём непрерывного бинарного потока от множества БПЛА.
//
//  Реализован на КОРУТИНАХ C++20: вместо лапши callback'ов цикл приёма — это
//  линейный `co_await async_receive_from` в бесконечном for. Одна корутина = один
//  outstanding-receive на сокете, поэтому гонок на самом сокете нет даже когда
//  io_context крутится в пуле потоков (в любой момент активна одна операция).
//  В горячем пути нет блокирующей работы: decode -> upsert в кэш -> enqueue в БД.
// ---------------------------------------------------------------------------
class UdpServer {
public:
    UdpServer(boost::asio::io_context& ioc, std::uint16_t port,
              DroneCache& cache, DbWorker& db);

    // co_spawn'ит цикл приёма на executor'е сокета.
    void start();

private:
    boost::asio::awaitable<void> receive_loop();

    boost::asio::ip::udp::socket socket_;
    DroneCache& cache_;
    DbWorker&   db_;
};

}  // namespace telemetry

#include <algorithm>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <utility>  //std::move
#include <vector>

#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>

#include "telemetry/db_worker.hpp"
#include "telemetry/drone_cache.hpp"
#include "telemetry/sqlite_repository.hpp"
#include "telemetry/udp_server.hpp"
#include "telemetry/ws_server.hpp"

namespace {

struct Config {
    std::uint16_t udp_port = 9000;          // приём телеметрии (UDP)
    std::uint16_t ws_port  = 9001;          // раздача состояния (WebSocket)
    std::string   db_path  = "telemetry.db";
};

// Примитивный парсер: --udp-port N --ws-port N --db PATH
Config parse_args(int argc, char** argv) {
    Config cfg;
    const auto to_u16 = [](const std::string& s, std::uint16_t& out) {
        std::from_chars(s.data(), s.data() + s.size(), out);
    };
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string key = argv[i];
        const std::string val = argv[i + 1];
        if (key == "--udp-port")     to_u16(val, cfg.udp_port);
        else if (key == "--ws-port") to_u16(val, cfg.ws_port);
        else if (key == "--db")      cfg.db_path = val;
    }
    return cfg;
}

}  

int main(int argc, char** argv) {
    using namespace telemetry;
    std::cout.setf(std::ios::unitbuf);  // флашим логи сразу (иначе при выводе в пайп/файл буферизуются)
    const Config cfg = parse_args(argc, argv);

    try {
        boost::asio::io_context ioc;

        // --- Общие компоненты -----------------------
        DroneCache cache;  // in-memory состояние всех бортов (shared_mutex внутри)

        // Слой БД скрыт за интерфейсом ITelemetryRepository: чтобы перейти на
        // PostgreSQL, здесь меняется ровно одна строка (на PgRepository).
        auto repo = std::make_unique<SqliteRepository>(cfg.db_path);
        DbWorker db(std::move(repo), DbWorker::Config{
                                         .batch_size     = 256,
                                         .flush_interval = std::chrono::seconds{1},
                                     });
        db.start();  // поднимает рабочий поток БД (jthread)

        // --- Ingress (UDP) и Egress (WebSocket) -----------
        UdpServer udp(ioc, cfg.udp_port, cache, db);
        udp.start();  // co_spawn цикла приёма

        WsServer ws(ioc, cfg.ws_port, cache, std::chrono::milliseconds{500});
        ws.start();   // co_spawn listener'а

        // --- Грациозная остановка по Ctrl+C / SIGTERM ---------------
        boost::asio::signal_set signals(ioc, SIGINT, SIGTERM);
        signals.async_wait([&ioc](const boost::system::error_code&, int sig) {
            std::cout << "\n[main] signal " << sig << " received, shutting down...\n";
            ioc.stop();  // выводит ioc.run() из всех потоков пула
        });

        // --- Пул потоков под io_context ------------------------
        // Один io_context, N потоков. Корутины приёма/раздачи и их продолжения
        // распределяются между потоками; данные защищены shared_mutex кэша.
        const unsigned threads = std::max(2u, std::thread::hardware_concurrency());
        std::cout << "[main] udp=" << cfg.udp_port << " ws=" << cfg.ws_port
                  << " db=" << cfg.db_path << " threads=" << threads << '\n';

        std::vector<std::thread> pool;
        pool.reserve(threads - 1);
        for (unsigned i = 1; i < threads; ++i) {
            pool.emplace_back([&ioc] { ioc.run(); });
        }
        ioc.run();  // главный поток тоже участвует в обработке

        // Сначала дожидаемся, что ВСЕ потоки Asio завершили обработчики (больше
        // никто не вызовет db.enqueue), и только потом дренируем очередь БД.
        for (auto& th : pool) th.join();
        db.stop();  // флашит остаток очереди и аккуратно гасит поток БД

        std::cout << "[main] stopped cleanly\n";
    } catch (const std::exception& e) {
        std::cerr << "[main] fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

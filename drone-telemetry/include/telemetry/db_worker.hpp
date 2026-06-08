#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <stop_token>
#include <thread>

#include "telemetry/i_repository.hpp"
#include "telemetry/protocol.hpp"

namespace telemetry {

// ---------------------------------------------------------------------------
//  DbWorker — реализация паттерна Batching ("патч").
//
//  Проблема: запись в БД (fsync) медленная и НЕ должна происходить в Event Loop
//  Asio — иначе заблокируем приём UDP и раздачу WebSocket.
//
//  Решение: UDP-корутина лишь КЛАДЁТ измерение в потокобезопасную очередь
//  (enqueue — единицы микросекунд). Отдельный рабочий поток (std::jthread)
//  накапливает буфер и сбрасывает его в БД, когда выполнено ЛЮБОЕ из условий:
//     * накопилось >= batch_size записей   (флаш по объёму), ЛИБО
//     * прошло >= flush_interval           (флаш по таймеру).
//
//  Очередь ограничена сверху (backpressure): если БД деградировала и не успевает,
//  дропаем самые старые записи и считаем их, а не растём в памяти безгранично.
// ---------------------------------------------------------------------------
class DbWorker {
public:
    struct Config {
        std::size_t               batch_size     = 256;
        std::chrono::milliseconds flush_interval = std::chrono::seconds{1};
        std::size_t               max_queue      = 100'000;  // предел backpressure
    };

    DbWorker(std::unique_ptr<ITelemetryRepository> repo, Config cfg);
    ~DbWorker();

    DbWorker(const DbWorker&)            = delete;
    DbWorker& operator=(const DbWorker&) = delete;

    void start();
    void stop();  // идемпотентно; перед выходом дренирует и пишет остаток очереди

    // Вызывается из потоков Asio. Обязано быть быстрым и неблокирующим.
    void enqueue(const Telemetry& t);

    // Сколько записей потеряли из-за backpressure (для метрик/алертов).
    [[nodiscard]] std::uint64_t dropped() const noexcept { return dropped_.load(); }

private:
    void run(std::stop_token st);  // тело рабочего потока

    std::unique_ptr<ITelemetryRepository> repo_;
    Config cfg_;

    std::mutex                 mutex_;
    std::condition_variable    cv_;
    std::deque<Telemetry>      queue_;
    std::atomic<std::uint64_t> dropped_{0};

    std::jthread worker_;
    bool         started_ = false;
};

}  // namespace telemetry

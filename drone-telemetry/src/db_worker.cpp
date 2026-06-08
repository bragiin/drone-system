#include "telemetry/db_worker.hpp"

#include <exception>
#include <iostream>
#include <utility>
#include <vector>

namespace telemetry {

DbWorker::DbWorker(std::unique_ptr<ITelemetryRepository> repo, Config cfg)
    : repo_(std::move(repo)), cfg_(cfg) {}

DbWorker::~DbWorker() { stop(); }

void DbWorker::start() {
    if (started_) return;
    started_ = true;
    // std::jthread сам прокидывает stop_token и join'ится в деструкторе.
    worker_ = std::jthread([this](std::stop_token st) { run(std::move(st)); });
}

void DbWorker::stop() {
    if (!started_) return;
    worker_.request_stop();  // выставит stop_token -> разорвёт цикл run()
    cv_.notify_all();        // разбудим воркер, если он спит на cv
    if (worker_.joinable()) worker_.join();
    started_ = false;
}

void DbWorker::enqueue(const Telemetry& t) {
    bool reached_threshold = false;
    {
        std::scoped_lock lock(mutex_);
        if (queue_.size() >= cfg_.max_queue) {
            // Backpressure: жертвуем самой старой записью, чтобы не расти в памяти.
            queue_.pop_front();
            dropped_.fetch_add(1, std::memory_order_relaxed);
        }
        queue_.push_back(t);
        reached_threshold = queue_.size() >= cfg_.batch_size;
    }
    // Будим воркер только когда реально набрали пачку — экономим syscalls при
    // высокой частоте UDP. Частичный остаток заберёт таймерный флаш.
    if (reached_threshold) cv_.notify_one();
}

void DbWorker::run(std::stop_token st) {
    // Инициализация БД происходит ВНУТРИ рабочего потока: соединение sqlite
    // привязано к потоку, в котором создано/используется.
    try {
        repo_->init();
    } catch (const std::exception& e) {
        std::cerr << "[db] init failed: " << e.what() << '\n';
        return;
    }

    using clock = std::chrono::steady_clock;
    auto next_flush = clock::now() + cfg_.flush_interval;

    std::vector<Telemetry> batch;
    batch.reserve(cfg_.batch_size);

    const auto flush = [&](std::vector<Telemetry>& data) {
        if (data.empty()) return;
        try {
            repo_->insert_batch(data);
        } catch (const std::exception& e) {
            // БД-ошибка не должна ронять поток: логируем и продолжаем работать.
            std::cerr << "[db] insert_batch failed (" << data.size()
                      << " rows): " << e.what() << '\n';
        }
        data.clear();
    };

    while (!st.stop_requested()) {
        {
            std::unique_lock lock(mutex_);
            //   * набрана пачка (predicate true),
            //   * запрошен stop,
            //   * истёк дедлайн next_flush (возврат wait_until по таймауту).
            cv_.wait_until(lock, next_flush, [&] {
                return queue_.size() >= cfg_.batch_size || st.stop_requested();
            });
            // Забираем всё накопленное, держа лок минимально.
            while (!queue_.empty()) {
                batch.push_back(std::move(queue_.front()));
                queue_.pop_front();
            }
        }

        const auto now      = clock::now();
        const bool by_volume = batch.size() >= cfg_.batch_size;
        const bool by_timer  = now >= next_flush;

        if (by_volume || (by_timer && !batch.empty())) {
            flush(batch);
        }
        if (by_timer) {
            next_flush = now + cfg_.flush_interval;  // взводим следующий дедлайн
        }
    }

    {
        std::scoped_lock lock(mutex_);
        while (!queue_.empty()) {
            batch.push_back(std::move(queue_.front()));
            queue_.pop_front();
        }
    }
    flush(batch);

    if (const auto d = dropped_.load(); d > 0) {
        std::cerr << "[db] dropped " << d << " records total due to backpressure\n";
    }
}

}  // namespace telemetry

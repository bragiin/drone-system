#pragma once

#include <string>

#include <sqlite3.h>

#include "telemetry/i_repository.hpp"

namespace telemetry {

// ---------------------------------------------------------------------------
//  SqliteRepository — конкретная реализация хранилища поверх sqlite3 C-API.
//
//  ВАЖНО: объект используется СТРОГО из одного потока — рабочего потока DbWorker.
//  Поэтому внутри нет ни одной блокировки: это осознанное упрощение, а не
//  недосмотр (single-writer модель). Соединение, statement и транзакции живут в
//  одном потоке от init() до деструктора.
// ---------------------------------------------------------------------------
class SqliteRepository final : public ITelemetryRepository {
public:
    explicit SqliteRepository(std::string db_path);
    ~SqliteRepository() override;

    SqliteRepository(const SqliteRepository&)            = delete;
    SqliteRepository& operator=(const SqliteRepository&) = delete;

    void init() override;
    void insert_batch(const std::vector<Telemetry>& batch) override;

private:
    void exec(const char* sql);  // выполнить простой SQL или бросить исключение

    std::string   db_path_;
    sqlite3*      db_          = nullptr;
    sqlite3_stmt* insert_stmt_ = nullptr;
};

}  // namespace telemetry

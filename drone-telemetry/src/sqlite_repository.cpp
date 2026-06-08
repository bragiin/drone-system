#include "telemetry/sqlite_repository.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace telemetry {

namespace {
// Собрать сообщение об ошибке sqlite и бросить исключение.
[[noreturn]] void throw_sqlite(sqlite3* db, const std::string& what) {
    std::string msg = what;
    if (db) {
        msg += ": ";
        msg += sqlite3_errmsg(db);
    }
    throw std::runtime_error(msg);
}
}  // namespace

SqliteRepository::SqliteRepository(std::string db_path) : db_path_(std::move(db_path)) {}

SqliteRepository::~SqliteRepository() {
    // Освобождаем ресурсы в обратном порядке. finalize/close терпимы к nullptr.
    if (insert_stmt_) sqlite3_finalize(insert_stmt_);
    if (db_)          sqlite3_close(db_);
}

void SqliteRepository::exec(const char* sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "unknown error";
        sqlite3_free(err);
        throw std::runtime_error(std::string("SQL '") + sql + "' failed: " + msg);
    }
}

void SqliteRepository::init() {
    if (sqlite3_open(db_path_.c_str(), &db_) != SQLITE_OK) {
        throw_sqlite(db_, "cannot open database");
    }

    
    //   * WAL          — писатель не блокирует читателей, дешёвые коммиты;
    //   * synchronous=NORMAL — fsync только в контрольных точках (баланс
    //                          скорость/надёжность; при краше теряем максимум
    //                          последнюю незакоммиченную пачку);
    //   * busy_timeout — переждать кратковременную блокировку вместо SQLITE_BUSY.
    exec("PRAGMA journal_mode=WAL;");
    exec("PRAGMA synchronous=NORMAL;");
    exec("PRAGMA busy_timeout=5000;");

    exec(R"sql(
        CREATE TABLE IF NOT EXISTS telemetry (
            id           INTEGER PRIMARY KEY AUTOINCREMENT,
            drone_id     INTEGER NOT NULL,
            latitude     REAL    NOT NULL,
            longitude    REAL    NOT NULL,
            altitude_m   REAL    NOT NULL,
            battery      REAL    NOT NULL,
            timestamp_ms INTEGER NOT NULL
        );
    )sql");

    // Индекс под типовой запрос "трек борта за период".
    exec("CREATE INDEX IF NOT EXISTS idx_tlm_drone_ts ON telemetry(drone_id, timestamp_ms);");

    // Готовим INSERT один раз и переиспользуем — ключ к производительности:
    // парсинг SQL происходит однократно, далее только bind/step/reset.
    static constexpr char kInsert[] =
        "INSERT INTO telemetry(drone_id, latitude, longitude, altitude_m, battery, timestamp_ms) "
        "VALUES(?,?,?,?,?,?);";
    if (sqlite3_prepare_v2(db_, kInsert, -1, &insert_stmt_, nullptr) != SQLITE_OK) {
        throw_sqlite(db_, "prepare insert failed");
    }
}

void SqliteRepository::insert_batch(const std::vector<Telemetry>& batch) {
    if (batch.empty()) return;

    // Вся пачка — В ОДНОЙ транзакции. Без этого каждая вставка = отдельный fsync,
    // и пропускная способность падает на 2-3 порядка. BEGIN IMMEDIATE сразу берёт
    // write-lock, исключая гонку на повышение блокировки.
    exec("BEGIN IMMEDIATE TRANSACTION;");
    try {
        for (const auto& t : batch) {
            // Индексы плейсхолдеров в sqlite начинаются с 1.
            sqlite3_bind_int64( insert_stmt_, 1, static_cast<sqlite3_int64>(t.drone_id));
            sqlite3_bind_double(insert_stmt_, 2, t.latitude);
            sqlite3_bind_double(insert_stmt_, 3, t.longitude);
            sqlite3_bind_double(insert_stmt_, 4, t.altitude_m);
            sqlite3_bind_double(insert_stmt_, 5, t.battery);
            sqlite3_bind_int64( insert_stmt_, 6, static_cast<sqlite3_int64>(t.timestamp_ms));

            if (sqlite3_step(insert_stmt_) != SQLITE_DONE) {
                throw_sqlite(db_, "insert step failed");
            }
            // Сбрасываем statement для следующей строки (план запроса сохраняется).
            sqlite3_reset(insert_stmt_);
            sqlite3_clear_bindings(insert_stmt_);
        }
    } catch (...) {
        exec("ROLLBACK;");  // не оставляем открытую транзакцию при ошибке
        throw;
    }
    exec("COMMIT;");
}

}  // namespace telemetry

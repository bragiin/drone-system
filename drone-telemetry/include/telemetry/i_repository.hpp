#pragma once

#include <vector>

#include "telemetry/protocol.hpp"

namespace telemetry {

// ---------------------------------------------------------------------------
//  ITelemetryRepository — граница абстракции над хранилищем.
//
//  ИМЕННО эта граница даёт требование ТЗ "легко подменить SQLite на PostgreSQL":
//  сетевой слой и батчинг (DbWorker) зависят ТОЛЬКО от этого интерфейса. Чтобы
//  переехать на Postgres/ClickHouse/TimescaleDB, достаточно написать новый класс
//  (например, PgRepository на libpqxx с COPY ... FROM STDIN для bulk-insert) и
//  подменить одну строку в main(). Остальной код не меняется.
// ---------------------------------------------------------------------------
class ITelemetryRepository {
public:
    virtual ~ITelemetryRepository() = default;

    // Однократная инициализация В РАБОЧЕМ ПОТОКЕ БД: открыть соединение, создать
    // схему, подготовить prepared-statements, выставить PRAGMA/настройки.
    virtual void init() = 0;

    // Атомарная запись пачки измерений (одна транзакция).
    virtual void insert_batch(const std::vector<Telemetry>& batch) = 0;
};

}  // namespace telemetry

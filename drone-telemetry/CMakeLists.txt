cmake_minimum_required(VERSION 3.21)
project(drone_telemetry LANGUAGES CXX)

# --- Стандарт языка и экспорт compile_commands.json для clangd ----------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # clangd читает build/compile_commands.json

# Дефолтный тип сборки для одно-конфигурационных генераторов (Ninja/Make).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

# --- Зависимости --------------------------------------------------------------
# Boost.Asio / Boost.Beast / Boost.Endian — header-only; линкуемся к Boost::system
# (нужен Boost::headers для include-путей).
find_package(Boost REQUIRED COMPONENTS system)
find_package(Threads REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SQLite3 REQUIRED)          # модуль FindSQLite3 -> цель SQLite::SQLite3

# --- Ядро (бизнес-логика) -----------------------------------------------------
# Выносим в библиотеку, чтобы переиспользовать в сервере, генераторе трафика и
# потенциальных юнит-тестах.
add_library(telemetry_core
    src/drone_cache.cpp
    src/sqlite_repository.cpp
    src/db_worker.cpp
    src/udp_server.cpp
    src/ws_server.cpp
)
target_include_directories(telemetry_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(telemetry_core
    PUBLIC
        Boost::system
        Boost::headers
        Threads::Threads
        nlohmann_json::nlohmann_json
        SQLite::SQLite3
)

# Asio на Windows: задать целевую версию ОС и подцепить сокетные библиотеки.
if(WIN32)
    target_compile_definitions(telemetry_core PUBLIC _WIN32_WINNT=0x0A00)  # Windows 10
    target_link_libraries(telemetry_core PUBLIC ws2_32 mswsock)
endif()

# GCC до 12 включал поддержку корутин C++20 только под флагом -fcoroutines.
# Для Clang/MSVC с -std=c++20 флаг не нужен (там корутины включены по умолчанию).
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(telemetry_core PUBLIC -fcoroutines)
endif()

# --- Исполняемые цели ---------------------------------------------------------
add_executable(telemetry_server src/main.cpp)
target_link_libraries(telemetry_server PRIVATE telemetry_core)

add_executable(traffic_gen tools/traffic_gen.cpp)
target_link_libraries(traffic_gen PRIVATE telemetry_core)

# --- Сводка конфигурации ------------------------------------------------------
message(STATUS "drone_telemetry: Boost ${Boost_VERSION}, SQLite3 ${SQLite3_VERSION}, "
               "build ${CMAKE_BUILD_TYPE}, compiler ${CMAKE_CXX_COMPILER_ID}")

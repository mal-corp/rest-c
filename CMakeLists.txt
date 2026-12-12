cmake_minimum_required(VERSION 3.10)
project(rest_c_server VERSION 1.0)

# ----------------------------------------------------------------------------
# Стандарт C++17 (нужен для inline-переменных и structured bindings)
# ----------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ----------------------------------------------------------------------------
# Собираем все .cpp и .hpp файлы проекта
# ----------------------------------------------------------------------------
file(GLOB_RECURSE SOURCES "main.cpp" "src/**/*.hpp" "src/**/*.cpp")
add_executable(rest_server ${SOURCES})

# [CQ2] Сборка с намеренно сломанным автотестом: cmake -DBREAK_DEMO_TEST=ON ..
option(BREAK_DEMO_TEST "Break one self-test on purpose (demo)" OFF)
if(BREAK_DEMO_TEST)
    target_compile_definitions(rest_server PRIVATE BREAK_DEMO_TEST)
endif()

# ----------------------------------------------------------------------------
# Многопоточность (используется httplib.h)
# ----------------------------------------------------------------------------
find_package(Threads REQUIRED)
target_link_libraries(rest_server PRIVATE Threads::Threads)

# ----------------------------------------------------------------------------
# Платформенные зависимости
# ----------------------------------------------------------------------------
if(WIN32)
    # Windows: сокеты линкуются отдельно
    target_link_libraries(rest_server PRIVATE ws2_32)
else()
    # Linux / macOS: системная SQLite
    find_package(SQLite3 REQUIRED)
    # [FIX] Модуль FindSQLite3 в CMake 3.14–4.0 создаёт цель SQLite::SQLite3,
    # имя SQLite3::SQLite3 появилось только в CMake 4.1. Поддерживаем оба.
    if(TARGET SQLite3::SQLite3)
        target_link_libraries(rest_server PRIVATE SQLite3::SQLite3)
    else()
        target_link_libraries(rest_server PRIVATE SQLite::SQLite3)
    endif()
endif()
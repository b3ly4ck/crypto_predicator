cmake_minimum_required(VERSION 3.20)

project(futures_recommender
    VERSION 0.1.0
    DESCRIPTION "Futures intraday recommender"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FUTURES_REC_BUILD_TESTS "Build unit tests" ON)

if(NOT MSVC)
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# --- Dependencies: FetchContent (alternativa — vcpkg/conan по желанию) ---
include(FetchContent)

set(FETCHCONTENT_QUIET OFF)

# nlohmann/json (header-only)
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3)
FetchContent_MakeAvailable(json)

FetchContent_Declare(yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG 4861d049534ed6f2c51c45b01d7c2926022e5f3f)
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(yaml-cpp)

FetchContent_Declare(date
    GIT_REPOSITORY https://github.com/HowardHinnant/date.git
    GIT_TAG v3.0.3)
set(BUILD_TZ_LIB ON CACHE BOOL "" FORCE)
# Use system IANA timezone database (/usr/share/zoneinfo on macOS/Linux) — Rule R22
set(USE_SYSTEM_TZ_DB ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(date)

if(APPLE AND EXISTS "/opt/homebrew/opt/boost")
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/boost")
endif()

find_package(Boost 1.74 COMPONENTS system)
if(NOT Boost_FOUND)
    message(WARNING
        "Boost не найден (компонент system). Установите Boost ≥ 1.74 перед модулем ingestion "
        "(macOS: brew install boost). Сборка futures_recommender продолжится без Boost.")
endif()

if(FUTURES_REC_BUILD_TESTS)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.14.0)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

add_subdirectory(src)

if(FUTURES_REC_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
endif()

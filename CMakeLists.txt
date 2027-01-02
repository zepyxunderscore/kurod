cmake_minimum_required(VERSION 3.16)
project(kurod LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# cpr: HTTP client. Built by CMake, with its headers vendored in include/cpr.
include(FetchContent)
set(CPR_USE_SYSTEM_CURL ON)
FetchContent_Declare(cpr
    URL https://github.com/libcpr/cpr/archive/refs/tags/1.15.0.tar.gz)
FetchContent_MakeAvailable(cpr)

# nlohmann/json: header-only, vendored in include/nlohmann.
find_package(nlohmann_json QUIET)
if(NOT nlohmann_json_FOUND)
    add_library(nlohmann_json INTERFACE)
    add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
    target_include_directories(nlohmann_json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
endif()

add_executable(kurod
    src/main.cpp
    src/tools.hpp
    src/desktop.hpp
    src/voice.hpp
)
target_include_directories(kurod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kurod PRIVATE cpr::cpr nlohmann_json::nlohmann_json)

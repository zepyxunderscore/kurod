cmake_minimum_required(VERSION 3.16)
project(kurod LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Download cpr, and let it use the curl already on your system.
include(FetchContent)
set(CPR_USE_SYSTEM_CURL ON)
FetchContent_Declare(cpr
    URL https://github.com/libcpr/cpr/archive/refs/tags/1.15.0.tar.gz)
FetchContent_MakeAvailable(cpr)

find_package(nlohmann_json REQUIRED)

add_executable(kurod main.cpp)
target_link_libraries(kurod PRIVATE cpr::cpr nlohmann_json::nlohmann_json)

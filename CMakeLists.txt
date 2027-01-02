cmake_minimum_required(VERSION 3.16)
project(kurod LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# cpr: HTTP client. Built by CMake, with its headers vendored in include/cpr.
include(FetchContent)
set(CPR_USE_SYSTEM_CURL ON)
FetchContent_Declare(cpr
    URL https://github.com/libcpr/cpr/archive/refs/tags/1.15.0.tar.gz)
FetchContent_MakeAvailable(cpr)

# whisper.cpp: local speech-to-text (C/C++ library, no whisper-cli needed).
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(WHISPER_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(WHISPER_CURL OFF CACHE BOOL "" FORCE)
set(WHISPER_SDL2 OFF CACHE BOOL "" FORCE)
set(WHISPER_FFMPEG OFF CACHE BOOL "" FORCE)
set(WHISPER_COREML OFF CACHE BOOL "" FORCE)
set(WHISPER_OPENVINO OFF CACHE BOOL "" FORCE)
FetchContent_Declare(whisper
    URL https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.7.6.tar.gz)
FetchContent_MakeAvailable(whisper)

# nlohmann/json: header-only, vendored in include/nlohmann.
find_package(nlohmann_json QUIET)
if(NOT nlohmann_json_FOUND)
    add_library(nlohmann_json INTERFACE)
    add_library(nlohmann_json::nlohmann_json ALIAS nlohmann_json)
    target_include_directories(nlohmann_json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
endif()

# System libraries used directly by voice.hpp (no CLI tools required).
find_library(ESPEAK_LIBRARY NAMES espeak REQUIRED)
find_library(PULSE_SIMPLE_LIBRARY NAMES pulse-simple REQUIRED)
find_library(PULSE_LIBRARY NAMES pulse REQUIRED)
find_library(SNDFILE_LIBRARY NAMES sndfile REQUIRED)

add_executable(kurod
    src/main.cpp
    src/tools.hpp
    src/desktop.hpp
    src/voice.hpp
)
target_include_directories(kurod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(kurod PRIVATE
    cpr::cpr
    nlohmann_json::nlohmann_json
    whisper
    ${ESPEAK_LIBRARY}
    ${PULSE_SIMPLE_LIBRARY}
    ${PULSE_LIBRARY}
    ${SNDFILE_LIBRARY}
)

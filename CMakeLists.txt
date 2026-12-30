cmake_minimum_required(VERSION 3.20)
project(transcript LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(transcript src/main.cpp)

target_include_directories(transcript PRIVATE include)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist") # Executables (.exe, binaries)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist") # Shared libraries (.so, .dylib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist") # Static libraries (.a, .lib)


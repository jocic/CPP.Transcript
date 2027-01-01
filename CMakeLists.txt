cmake_minimum_required(VERSION 3.20)

project(transcript LANGUAGES CXX)

find_package(Threads REQUIRED)
find_library(PORTAUDIO_LIBRARY portaudio)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/dist")

FILE(COPY data DESTINATION ${CMAKE_BINARY_DIR}/dist)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(TINYASR_LIBRARY "${CMAKE_CURRENT_SOURCE_DIR}/libs/tinyasr/linux_x86_64.a")
else()
    message(FATAL_ERROR "No bundled tinyasr library for ${CMAKE_SYSTEM_NAME}/${CMAKE_SYSTEM_PROCESSOR}")
endif()

if(NOT PORTAUDIO_LIBRARY)
    message(FATAL_ERROR "PortAudio library not found (dev-portaudio|portaudio-devel).")
endif()

add_library(tinyasr STATIC IMPORTED)

add_executable(transcript
    src/main.cpp
    src/microphone.cpp
    src/util.cpp
    src/clipboard.cpp
    src/tinyasr.cpp
    src/wave.cpp
)

target_include_directories(transcript PRIVATE
    include
)

target_link_libraries(transcript PRIVATE
    tinyasr
    Threads::Threads
    ${PORTAUDIO_LIBRARY}
    ${CMAKE_DL_LIBS}
)

set_target_properties(tinyasr PROPERTIES
    IMPORTED_LOCATION "${TINYASR_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/libs/tinyasr/include"
)

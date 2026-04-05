cmake_minimum_required(VERSION 3.20)
project(rogue_flight VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(../3d_engine engine)

add_executable(rogue_flight
    src/main.cpp
)

target_link_libraries(rogue_flight PRIVATE engine)
target_include_directories(rogue_flight PRIVATE src)

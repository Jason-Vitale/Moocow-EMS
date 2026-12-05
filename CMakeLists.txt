cmake_minimum_required(VERSION 3.28)
project(MoocowEMS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)

add_subdirectory(core)
add_subdirectory(tests)
add_subdirectory(apps/order_gateway)
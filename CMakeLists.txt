cmake_minimum_required(VERSION 4.3)
project(laba678 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
add_compile_definitions(_POSIX_C_SOURCE=200809L)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ZeroMQ REQUIRED IMPORTED_TARGET libzmq)

add_executable(worker src/worker.c src/common.c src/transport.c)
add_executable(controller
    src/controller.c
    src/controller_tree.c
    src/controller_requests.c
    src/controller_process.c
    src/common.c
    src/transport.c
)
target_link_libraries(worker PRIVATE PkgConfig::ZeroMQ)
target_link_libraries(controller PRIVATE PkgConfig::ZeroMQ)
add_dependencies(controller worker)

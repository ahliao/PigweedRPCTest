cmake_minimum_required(VERSION 3.20)

project(pigweed_rpc_nanopb_teaching_example LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(rpc_host_demo src/host_sim/main.cc)
target_compile_options(rpc_host_demo PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_test(NAME rpc_host_demo_self_test COMMAND rpc_host_demo --test)

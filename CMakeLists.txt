cmake_minimum_required(VERSION 3.16)
project(cpp_lockfree_queue CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# -O3 + native arch tuning matters a lot for this kind of benchmark.
# march=native is excluded from default flags here since it can break
# portability/CI on unknown hardware -- uncomment locally if benchmarking
# on your own machine for best numbers.
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
# set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -march=native")

find_package(Threads REQUIRED)

add_library(spsc_queue INTERFACE)
target_include_directories(spsc_queue INTERFACE ${CMAKE_SOURCE_DIR}/include)

add_executable(benchmark benchmarks/benchmark.cpp)
target_link_libraries(benchmark PRIVATE spsc_queue Threads::Threads)

add_executable(tests tests/tests.cpp)
target_link_libraries(tests PRIVATE spsc_queue Threads::Threads)

enable_testing()
add_test(NAME spsc_correctness COMMAND tests)

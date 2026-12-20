cmake_minimum_required(VERSION 3.16)
project(cpp_lockfree_queue VERSION 1.0.0 LANGUAGES CXX)

option(QUEUE_BUILD_BENCHMARKS "Build the standalone benchmark executable" ON)
set(QUEUE_SANITIZER "none" CACHE STRING "Sanitizer: none, address-undefined, or thread")
set_property(CACHE QUEUE_SANITIZER PROPERTY STRINGS none address-undefined thread)

find_package(Threads REQUIRED)

add_library(spsc_queue INTERFACE)
target_include_directories(spsc_queue INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(spsc_queue INTERFACE cxx_std_17)

function(queue_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

function(queue_enable_sanitizer target)
    if(QUEUE_SANITIZER STREQUAL "none")
        return()
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "Sanitizers are configured only for GCC and Clang")
    endif()
    if(QUEUE_SANITIZER STREQUAL "address-undefined")
        set(flags -fsanitize=address,undefined -fno-omit-frame-pointer)
    elseif(QUEUE_SANITIZER STREQUAL "thread")
        set(flags -fsanitize=thread -fno-omit-frame-pointer)
    else()
        message(FATAL_ERROR "Unknown QUEUE_SANITIZER='${QUEUE_SANITIZER}'")
    endif()
    target_compile_options(${target} PRIVATE ${flags} -g)
    target_link_options(${target} PRIVATE ${flags})
endfunction()

add_executable(queue_tests tests/tests.cpp)
target_link_libraries(queue_tests PRIVATE spsc_queue Threads::Threads)
queue_enable_warnings(queue_tests)
queue_enable_sanitizer(queue_tests)

enable_testing()
add_test(NAME queue_tests COMMAND queue_tests)

if(QUEUE_BUILD_BENCHMARKS)
    add_executable(queue_benchmark benchmarks/benchmark.cpp)
    target_link_libraries(queue_benchmark PRIVATE spsc_queue Threads::Threads)
    queue_enable_warnings(queue_benchmark)
endif()

install(FILES include/spsc_queue.hpp include/mutex_queue.hpp
        DESTINATION include/lfq)

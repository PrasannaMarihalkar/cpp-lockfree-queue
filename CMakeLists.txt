cmake_minimum_required(VERSION 3.16)
project(cpp_lockfree_queue VERSION 1.0.0 LANGUAGES CXX)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(QUEUE_IS_TOP_LEVEL ON)
else()
    set(QUEUE_IS_TOP_LEVEL OFF)
endif()

option(QUEUE_BUILD_TESTS "Build the unit and concurrency test suite" ${QUEUE_IS_TOP_LEVEL})
option(QUEUE_BUILD_BENCHMARKS "Build the standalone benchmark executable" ${QUEUE_IS_TOP_LEVEL})
option(QUEUE_BUILD_EXPERIMENTS "Build experimental research implementations and tests" OFF)
option(QUEUE_INSTALL "Install headers and CMake package config files" ${QUEUE_IS_TOP_LEVEL})
set(QUEUE_SANITIZER "none" CACHE STRING "Sanitizer: none, address-undefined, or thread")
set_property(CACHE QUEUE_SANITIZER PROPERTY STRINGS none address-undefined thread)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

find_package(Threads REQUIRED)

add_library(spsc_queue INTERFACE)
add_library(lfq::spsc_queue ALIAS spsc_queue)
target_include_directories(spsc_queue INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(spsc_queue INTERFACE cxx_std_17)

function(queue_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:__cplusplus)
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
        set(flags -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    elseif(QUEUE_SANITIZER STREQUAL "thread")
        set(flags -fsanitize=thread -fno-omit-frame-pointer)
    else()
        message(FATAL_ERROR "Unknown QUEUE_SANITIZER='${QUEUE_SANITIZER}'")
    endif()
    target_compile_options(${target} PRIVATE ${flags} -g)
    target_link_options(${target} PRIVATE ${flags})
endfunction()

if(QUEUE_BUILD_TESTS OR QUEUE_BUILD_EXPERIMENTS)
    enable_testing()
endif()

if(QUEUE_BUILD_TESTS)
    add_executable(queue_tests tests/tests.cpp)
    target_link_libraries(queue_tests PRIVATE spsc_queue Threads::Threads)
    set_target_properties(queue_tests PROPERTIES CXX_EXTENSIONS OFF)
    queue_enable_warnings(queue_tests)
    queue_enable_sanitizer(queue_tests)
    add_test(NAME queue_tests COMMAND queue_tests)
endif()

if(QUEUE_BUILD_BENCHMARKS)
    add_executable(queue_benchmark benchmarks/benchmark.cpp)
    target_link_libraries(queue_benchmark PRIVATE spsc_queue Threads::Threads)
    set_target_properties(queue_benchmark PROPERTIES CXX_EXTENSIONS OFF)
    queue_enable_warnings(queue_benchmark)
endif()

if(QUEUE_BUILD_EXPERIMENTS)
    set(EXP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/experiments")
    foreach(test_name test_direct_batch_queue test_batched_spsc_queue test_matched_batched_spsc)
        add_executable(${test_name} "${EXP_DIR}/${test_name}.cpp")
        target_include_directories(${test_name} PRIVATE "${EXP_DIR}")
        target_link_libraries(${test_name} PRIVATE spsc_queue Threads::Threads)
        queue_enable_warnings(${test_name})
        queue_enable_sanitizer(${test_name})
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()

    foreach(bench_name phase3_benchmark phase4_benchmark phase5_benchmark phase5_fair_benchmark)
        add_executable(${bench_name} "${EXP_DIR}/${bench_name}.cpp")
        target_include_directories(${bench_name} PRIVATE "${EXP_DIR}")
        target_link_libraries(${bench_name} PRIVATE spsc_queue Threads::Threads)
        queue_enable_warnings(${bench_name})
    endforeach()
endif()

if(QUEUE_INSTALL)
    install(TARGETS spsc_queue
            EXPORT cpp_lockfree_queueTargets)
    install(FILES include/spsc_queue.hpp include/mutex_queue.hpp
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT cpp_lockfree_queueTargets
            FILE cpp_lockfree_queueTargets.cmake
            NAMESPACE lfq::
            DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp_lockfree_queue)

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/cpp_lockfree_queueConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/cpp_lockfree_queueConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp_lockfree_queue)

    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/cpp_lockfree_queueConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
        ARCH_INDEPENDENT)

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/cpp_lockfree_queueConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/cpp_lockfree_queueConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cpp_lockfree_queue)
endif()

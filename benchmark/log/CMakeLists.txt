cmake_minimum_required(VERSION 3.22)
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

if(NOT ENABLE_THREAD_SAFE)
    message(FATAL_ERROR "The logging benchmark requires ENABLE_THREAD_SAFE=ON")
endif()

find_package(Threads REQUIRED)
set(PLOG_INCLUDE_DIR "" CACHE PATH "Local directory containing plog/Log.h")
if(NOT PLOG_INCLUDE_DIR)
    FetchContent_Declare(plog
        URL https://codeload.github.com/SergiusTheBest/plog/tar.gz/refs/tags/1.1.10
        URL_HASH SHA256=55a090fc2b46ab44d0dde562a91fe5fc15445a3caedfaedda89fe3925da4705a
        SOURCE_SUBDIR include)
    FetchContent_MakeAvailable(plog)
    set(PLOG_INCLUDE_DIR "${plog_SOURCE_DIR}/include")
endif()

FetchContent_Declare(glog
    URL https://codeload.github.com/google/glog/tar.gz/refs/tags/v0.7.1
    URL_HASH SHA256=00e4a87e87b7e7612f519a41e491f16623b12423620006f59f5688bfd8d13b08)
FetchContent_Declare(easyloggingpp
    URL https://codeload.github.com/abumq/easyloggingpp/tar.gz/refs/tags/v9.97.1
    URL_HASH SHA256=ebe473e17b13f1d1f16d0009689576625796947a711e14aec29530f39560c7c2
    SOURCE_SUBDIR src)

# Keep glog's build options local to this benchmark.
set(BUILD_TESTING OFF)
set(BUILD_SHARED_LIBS OFF)
set(WITH_GFLAGS OFF)
set(WITH_GTEST OFF)
FetchContent_MakeAvailable(glog easyloggingpp)

add_library(benchmark_easylogging STATIC "${easyloggingpp_SOURCE_DIR}/src/easylogging++.cc")
target_include_directories(benchmark_easylogging SYSTEM PUBLIC "${easyloggingpp_SOURCE_DIR}/src")
target_compile_definitions(benchmark_easylogging PUBLIC ELPP_THREAD_SAFE ELPP_NO_DEFAULT_LOG_FILE)

add_executable(log_benchmark main.cpp google_log.cpp easy_log.cpp)
target_compile_features(log_benchmark PRIVATE cxx_std_17)
target_include_directories(log_benchmark SYSTEM PRIVATE
    "${PROJECT_SOURCE_DIR}/third_party" "${PLOG_INCLUDE_DIR}")
target_link_libraries(log_benchmark PRIVATE zeroerr Threads::Threads glog::glog benchmark_easylogging)

option(LOG_BENCHMARK_EXTENDED "Include Boost.Log, log4cplus, Quill, fmtlog and NanoLog" OFF)
if(LOG_BENCHMARK_EXTENDED)
    include(extended.cmake)
    set(benchmark_args --extended)
endif()

if(BUILD_TEST)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME LogBenchmarkSmoke
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/run.py"
            $<TARGET_FILE:log_benchmark> --threads 1 4 --records 4097 --rounds 1 ${benchmark_args})
endif()

find_package(Boost CONFIG REQUIRED COMPONENTS log)
find_package(log4cplus CONFIG REQUIRED)

function(benchmark_source name repo ref hash)
    FetchContent_Declare(${name}
        URL https://codeload.github.com/${repo}/tar.gz/${ref}
        URL_HASH SHA256=${hash}
        SOURCE_SUBDIR no_cmake)
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()

benchmark_source(quill odygrd/quill v7.5.0
    18846d7c50f2ffe753661b204004fac2df9143e59cf150ecbe77315bc0b232c4)
benchmark_source(fmtlog MengRao/fmtlog 308b2317d4e9c21d3b203d104007fde127dcdbfa
    5cc1ce161fec3ac4c7ab8bd64594074e9eaaf85d9c236a5b15ea28fe7c63a059)
# fmtlog uses internal fmt APIs. Match its fmt submodule exactly.
benchmark_source(fmtlog_fmt fmtlib/fmt 9cf9f38eded63e5e0fb95cd536ba51be601d7fa2
    df92674b1d2ab01ca0ec2afddb3227a235f523469c4fc3e2869e0b27f3e8886c)
benchmark_source(nanolog PlatformLab/NanoLog 2a94d70f9d1db4da416053b1b926387fa068a59b
    b40fe916530671f1b450e75a75a53657cbe060f369916ec435c743cf020dd5ef)

add_library(benchmark_fmtlog STATIC fmt_log.cpp "${fmtlog_SOURCE_DIR}/fmtlog.cc"
    "${fmtlog_fmt_SOURCE_DIR}/src/format.cc")
target_include_directories(benchmark_fmtlog SYSTEM PRIVATE
    "${fmtlog_SOURCE_DIR}" "${fmtlog_fmt_SOURCE_DIR}/include")
target_compile_definitions(benchmark_fmtlog PRIVATE FMTLOG_BLOCK=1)
target_compile_features(benchmark_fmtlog PRIVATE cxx_std_17)

target_sources(log_benchmark PRIVATE boost_log.cpp log4cplus.cpp quill_log.cpp)
target_compile_definitions(log_benchmark PRIVATE LOG_BENCHMARK_EXTENDED)
target_include_directories(log_benchmark SYSTEM PRIVATE "${quill_SOURCE_DIR}/include")
target_link_libraries(log_benchmark PRIVATE Boost::log log4cplus::log4cplus benchmark_fmtlog)

# NanoLog opens a file at static initialization. Isolate it from the text trials.
set(runtime "${nanolog_SOURCE_DIR}/runtime")
add_executable(nanolog_benchmark nano_log.cpp)
foreach(unit Cycles Util Log NanoLog RuntimeLogger TimeTrace)
    target_sources(nanolog_benchmark PRIVATE "${runtime}/${unit}.cc")
endforeach()
target_include_directories(nanolog_benchmark SYSTEM PRIVATE "${runtime}")
target_compile_features(nanolog_benchmark PRIVATE cxx_std_17)
target_link_libraries(nanolog_benchmark PRIVATE Threads::Threads rt)
add_dependencies(log_benchmark nanolog_benchmark)

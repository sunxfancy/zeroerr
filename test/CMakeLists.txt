## LLVM Support

set(llvm_libs "")
set(zeroerr_test_llvm OFF)
find_package(LLVM CONFIG QUIET)
if(LLVM_FOUND)
    # LLVM 16 and newer require C++17; older supported releases require C++14.
    set(llvm_test_standard 14)
    if(LLVM_PACKAGE_VERSION VERSION_GREATER_EQUAL 16)
        set(llvm_test_standard 17)
    endif()
    if(CMAKE_CXX_STANDARD GREATER_EQUAL llvm_test_standard)
        message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION} in ${LLVM_DIR}")
        llvm_map_components_to_libnames(llvm_libs core support)
        set(zeroerr_test_llvm ON)
    else()
        message(STATUS "Skipping LLVM ${LLVM_PACKAGE_VERSION} tests: requires C++${llvm_test_standard}")
    endif()
endif()

## CUDA Support

include(CheckLanguage)
check_language(CUDA)
if(CMAKE_CUDA_COMPILER AND NOT DISABLE_CUDA_BUILD)
    enable_language(CUDA)
    message(STATUS " CUDA ${CMAKE_CUDA_COMPILER_ID} ${CMAKE_CUDA_COMPILER_VERSION} enabled ")

    set(CMAKE_CUDA_STANDARD 17)
    set(CMAKE_CUDA_STANDARD_REQUIRED ON)
    set(CMAKE_CUDA_ARCHITECTURES 80)

    set(cuda_files cuda_test.cu)
    add_executable(cudatest ${cuda_files})
    target_link_libraries(cudatest zeroerr)
endif()

## Test Cases

set(test_files 
    ${CMAKE_CURRENT_SOURCE_DIR}/fuzz_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/llvm_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/log_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/print_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/table_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/unit_test.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/serialization_test.cpp
)

if (ENABLE_FUZZING)
    set(libfuzzer clang_rt.fuzzer_no_main-x86_64)
else()
    set(libfuzzer "")
endif()

add_executable(unittest ${test_files})
if(zeroerr_test_llvm)
    target_include_directories(unittest SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
    target_compile_definitions(unittest PRIVATE HAVE_LLVM)
endif()
target_link_libraries(unittest zeroerr ${libfuzzer} ${llvm_libs})
target_compile_options(unittest PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>
    $<$<C_COMPILER_ID:MSVC>:/utf-8>
    $<$<CXX_COMPILER_ID:Clang>:-fstandalone-debug>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>
)

## Fuzzing Support
if (ENABLE_FUZZING)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-runtime-dir
        OUTPUT_VARIABLE LIB_FUZZER_PATH
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if (NOT LIB_FUZZER_PATH)
        message(FATAL_ERROR "libfuzzer not found")
    else()
        message(STATUS "libfuzzer path: ${LIB_FUZZER_PATH}")
    endif()

    set_target_properties(unittest PROPERTIES COMPILE_DEFINITIONS ZEROERR_ENABLE_FUZZING)
    target_compile_options(unittest PRIVATE -fsanitize=fuzzer-no-link)
    target_link_directories(unittest PRIVATE ${LIB_FUZZER_PATH})
    target_link_options(unittest PRIVATE -fsanitize=fuzzer-no-link)
endif()

enable_testing()
add_test(NAME RunUnitTest COMMAND unittest)

# Keep the existing unittest workload unchanged for code-size comparisons.
add_executable(text_test text_test.cpp)
target_link_libraries(text_test PRIVATE zeroerr)
add_test(NAME RunTextTest COMMAND text_test)

add_subdirectory(lightweight)
# Separate translation units ensure neither include order is masked by a PCH.
foreach(order IN ITEMS zeroerr_first stl_first)
    add_executable(print_capabilities_${order} print_capabilities.cpp)
    target_link_libraries(print_capabilities_${order} PRIVATE zeroerr)
    if(order STREQUAL "stl_first")
        target_compile_definitions(print_capabilities_${order} PRIVATE ZEROERR_TEST_STL_FIRST)
    endif()
    if(MSVC)
        target_compile_options(print_capabilities_${order} PRIVATE /permissive-)
    endif()
    add_test(NAME PrintCapabilities_${order} COMMAND print_capabilities_${order})
endforeach()
if(ZEROERR_ENABLE_COVERAGE)
    zeroerr_add_coverage(unittest INCLUDE "/zeroerr/(src|include)/")
    add_executable(coverage_fixture coverage_fixture.cpp coverage_subject.cpp)
    target_link_libraries(coverage_fixture PRIVATE zeroerr)
    add_test(NAME ClangCoverageIntegration COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/coverage_integration.py $<TARGET_FILE:coverage_fixture>
        ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/coverage-report.py
        ${ZEROERR_LLVM_PROFDATA} ${ZEROERR_LLVM_COV})
endif()

if(ENABLE_THREAD_SAFE)
    find_package(Threads REQUIRED)
    add_executable(log_concurrency log_concurrency.cpp)
    target_link_libraries(log_concurrency PRIVATE zeroerr Threads::Threads)
    add_test(NAME LogConcurrency COMMAND log_concurrency)
endif()

add_subdirectory(native_fixture_identity)
add_subdirectory(assertion_contract)
add_subdirectory(reporter_export)

# Use ordinary exit failures so regression checks do not depend on CHECK severity.
add_executable(domain_regression domain_regression.cpp)
target_link_libraries(domain_regression PRIVATE zeroerr)
add_test(NAME DomainRegression COMMAND domain_regression)

add_executable(domain_regression_single domain_regression.cpp)
add_dependencies(domain_regression_single assemble_single_header)
target_compile_definitions(domain_regression_single PRIVATE ZEROERR_REGRESSION_SINGLE_HEADER)
target_include_directories(domain_regression_single BEFORE PRIVATE ${CMAKE_BINARY_DIR})
add_test(NAME DomainRegressionSingleHeader COMMAND domain_regression_single)

add_executable(fuzz_regression fuzz_regression.cpp)
target_link_libraries(fuzz_regression PRIVATE zeroerr)
target_compile_definitions(fuzz_regression PRIVATE ZEROERR_ENABLE_PFR)
add_test(NAME FuzzRegression COMMAND fuzz_regression)

add_executable(fuzz_regression_single fuzz_regression.cpp)
add_dependencies(fuzz_regression_single assemble_single_header)
target_compile_definitions(fuzz_regression_single PRIVATE ZEROERR_FUZZ_REGRESSION_SINGLE_HEADER
                                                          ZEROERR_ENABLE_PFR)
target_include_directories(fuzz_regression_single BEFORE PRIVATE ${CMAKE_BINARY_DIR}
                                                                ${CMAKE_SOURCE_DIR}/third_party)
add_test(NAME FuzzRegressionSingleHeader COMMAND fuzz_regression_single)

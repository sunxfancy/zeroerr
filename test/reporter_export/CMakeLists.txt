cmake_minimum_required(VERSION 3.15)
project(ReporterExport LANGUAGES CXX)
include(CTest)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(reporter_export_fixture fixture.cpp)
target_link_libraries(reporter_export_fixture PRIVATE zeroerr)
if(MSVC)
    target_compile_options(reporter_export_fixture PRIVATE /utf-8)
endif()

add_test(NAME ReporterExport COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_LIST_DIR}/verify.py" "$<TARGET_FILE:reporter_export_fixture>")

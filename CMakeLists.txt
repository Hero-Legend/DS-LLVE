cmake_minimum_required(VERSION 3.16)
project(ds_llve LANGUAGES CXX)

find_package(OpenCV 4 REQUIRED COMPONENTS core imgproc)

add_library(ds_llve INTERFACE)
target_compile_features(ds_llve INTERFACE cxx_std_17)
target_include_directories(ds_llve INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include" ${OpenCV_INCLUDE_DIRS})
target_link_libraries(ds_llve INTERFACE ${OpenCV_LIBS})

option(DS_LLVE_BUILD_EXAMPLE "Build the BGR stream filter" ON)
if(DS_LLVE_BUILD_EXAMPLE)
    add_executable(dsllve examples/filter.cpp)
    target_link_libraries(dsllve PRIVATE ds_llve)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(ds_llve_test tests/test_enhancer.cpp)
    target_link_libraries(ds_llve_test PRIVATE ds_llve)
    add_test(NAME enhancer COMMAND ds_llve_test)

    if(DS_LLVE_BUILD_EXAMPLE)
        find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_test(NAME stream COMMAND "${Python3_EXECUTABLE}" -B
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_stream.py" "$<TARGET_FILE:dsllve>")
        else()
            message(STATUS "Skipping stream test (requires Python 3.8 or later)")
        endif()
    endif()
endif()

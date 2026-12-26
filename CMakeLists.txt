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

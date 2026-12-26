cmake_minimum_required(VERSION 3.16)
project(ds_llve LANGUAGES CXX)

option(DS_LLVE_BUILD_MEDIA "Build the image and video file tools" ON)
option(DS_LLVE_BUILD_EXAMPLE "Build the BGR stream filter" ON)

set(ds_llve_components core imgproc)
if(DS_LLVE_BUILD_MEDIA)
    list(APPEND ds_llve_components imgcodecs videoio)
endif()
find_package(OpenCV 4 REQUIRED COMPONENTS ${ds_llve_components})

add_library(ds_llve INTERFACE)
target_compile_features(ds_llve INTERFACE cxx_std_17)
target_include_directories(ds_llve INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/core" ${OpenCV_INCLUDE_DIRS})
target_link_libraries(ds_llve INTERFACE opencv_core opencv_imgproc)

if(DS_LLVE_BUILD_MEDIA)
    add_executable(enhance_image enhance_image.cpp)
    target_link_libraries(enhance_image PRIVATE ds_llve opencv_imgcodecs)

    add_executable(enhance_video enhance_video.cpp)
    target_link_libraries(enhance_video PRIVATE ds_llve opencv_videoio)
endif()

if(DS_LLVE_BUILD_EXAMPLE)
    add_executable(dsllve examples/stream_filter.cpp)
    target_link_libraries(dsllve PRIVATE ds_llve)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(ds_llve_test tests/test_enhancer.cpp)
    target_link_libraries(ds_llve_test PRIVATE ds_llve)
    add_test(NAME enhancer COMMAND ds_llve_test)

    if(DS_LLVE_BUILD_MEDIA)
        add_test(NAME image_help COMMAND enhance_image --help)
        add_test(NAME video_help COMMAND enhance_video --help)
    endif()
endif()

if(BUILD_TESTING AND DS_LLVE_BUILD_EXAMPLE)
    find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        set(stream_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_stream.py")
        add_test(NAME stream COMMAND "${Python3_EXECUTABLE}" -B
            "${stream_test}" "$<TARGET_FILE:dsllve>")
        if(DS_LLVE_BUILD_MEDIA)
            find_program(FFMPEG_EXECUTABLE NAMES ffmpeg)
            if(FFMPEG_EXECUTABLE)
                add_test(NAME media COMMAND "${Python3_EXECUTABLE}" -B
                    "${stream_test}" "$<TARGET_FILE:dsllve>" --media
                    "$<TARGET_FILE:enhance_image>" "$<TARGET_FILE:enhance_video>"
                    "${FFMPEG_EXECUTABLE}")
            else()
                message(STATUS "Skipping media test (requires FFmpeg)")
            endif()
        endif()
    else()
        message(STATUS "Skipping stream and media tests (require Python 3.8 or later)")
    endif()
endif()

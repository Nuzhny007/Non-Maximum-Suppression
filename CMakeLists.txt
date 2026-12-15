cmake_minimum_required(VERSION 3.16)

project(nms VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

option(NMS_BUILD_TESTS "Build unit tests" ON)
option(NMS_BUILD_DEMO "Build the OpenCV demo" ON)
option(NMS_BUILD_BENCHMARKS "Build benchmarks (requires OpenCV dnn)" OFF)
option(NMS_ENABLE_SANITIZERS "Enable AddressSanitizer/UBSan (GCC/Clang)" OFF)

add_library(nms INTERFACE)
add_library(nms::nms ALIAS nms)
target_include_directories(nms INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(nms INTERFACE cxx_std_17)

function(nms_enable_warnings target)
    if (MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

if (NMS_ENABLE_SANITIZERS)
    if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer
                            -fno-sanitize-recover=undefined)
        add_link_options(-fsanitize=address,undefined)
    else()
        message(WARNING "NMS_ENABLE_SANITIZERS is currently supported only for GCC and Clang")
    endif()
endif()

if (NMS_BUILD_DEMO OR NMS_BUILD_BENCHMARKS)
    set(_nms_opencv_components core imgproc imgcodecs)
    if (NMS_BUILD_DEMO)
        list(APPEND _nms_opencv_components highgui)
    endif()
    if (NMS_BUILD_BENCHMARKS)
        list(APPEND _nms_opencv_components dnn)
    endif()
    find_package(OpenCV REQUIRED COMPONENTS ${_nms_opencv_components})
endif()

if (NMS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if (NMS_BUILD_DEMO)
    add_executable(nms_demo main.cpp)
    target_link_libraries(nms_demo PRIVATE nms::nms ${OpenCV_LIBS})
    target_include_directories(nms_demo PRIVATE ${OpenCV_INCLUDE_DIRS})
    nms_enable_warnings(nms_demo)
endif()

if (NMS_BUILD_BENCHMARKS)
    add_executable(nms_benchmark benchmarks/benchmark_nms.cpp)
    target_link_libraries(nms_benchmark PRIVATE nms::nms ${OpenCV_LIBS})
    target_include_directories(nms_benchmark PRIVATE ${OpenCV_INCLUDE_DIRS})
    nms_enable_warnings(nms_benchmark)
endif()

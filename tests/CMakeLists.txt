add_executable(nms_tests
    test_main.cpp
    test_nms.cpp
    test_framework.hpp)
target_link_libraries(nms_tests PRIVATE nms::nms)
nms_enable_warnings(nms_tests)

if (MSVC)
    # Make sure Debug builds exercise the checked Standard Library iterators.
    target_compile_definitions(nms_tests PRIVATE
        $<$<CONFIG:Debug>:_ITERATOR_DEBUG_LEVEL=2>)
endif()

add_test(NAME nms_tests COMMAND nms_tests)

if (OpenCV_FOUND)
    add_executable(nms_opencv_tests
        test_main.cpp
        test_opencv.cpp
        test_framework.hpp)
    target_link_libraries(nms_opencv_tests PRIVATE nms::nms ${OpenCV_LIBS})
    target_include_directories(nms_opencv_tests PRIVATE ${OpenCV_INCLUDE_DIRS})
    nms_enable_warnings(nms_opencv_tests)

    if (MSVC)
        target_compile_definitions(nms_opencv_tests PRIVATE
            $<$<CONFIG:Debug>:_ITERATOR_DEBUG_LEVEL=2>)
    endif()

    add_test(NAME nms_opencv_tests COMMAND nms_opencv_tests)
endif()

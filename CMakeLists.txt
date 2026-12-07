cmake_minimum_required(VERSION 3.16)
project(cui LANGUAGES CXX)

add_library(cui INTERFACE)
add_library(cui::cui ALIAS cui)

target_include_directories(cui INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(cui INTERFACE cxx_std_17)

include("${CMAKE_CURRENT_LIST_DIR}/cmake/CuiIconify.cmake")

if(ANDROID AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/minimal_apk/main.cpp")
    target_link_libraries(cui INTERFACE android EGL GLESv3 log)
    add_library(cui_minimal_example SHARED examples/minimal_apk/main.cpp)
    target_link_libraries(cui_minimal_example PRIVATE cui::cui)
    target_compile_options(cui_minimal_example PRIVATE -O3 -ffunction-sections -fdata-sections)
    target_link_options(cui_minimal_example PRIVATE -Wl,--gc-sections -Wl,--strip-all)
elseif(ANDROID)
    target_link_libraries(cui INTERFACE android EGL GLESv3 log)
endif()

option(CUI_BUILD_TESTS "Build host unit tests and benchmark" ON)
if(CUI_BUILD_TESTS AND NOT ANDROID AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cui.cpp")
    enable_testing()
    add_executable(cui_tests tests/test_cui.cpp)
    target_link_libraries(cui_tests PRIVATE cui::cui)
    target_compile_options(cui_tests PRIVATE -O2 -Wall -Wextra)
    add_test(NAME cui_tests COMMAND cui_tests)

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_compose.cpp")
        add_executable(cui_compose_tests tests/test_compose.cpp)
        target_link_libraries(cui_compose_tests PRIVATE cui::cui)
        target_compile_options(cui_compose_tests PRIVATE -O2 -Wall -Wextra)
        add_test(NAME cui_compose_tests COMMAND cui_compose_tests)
    endif()
endif()

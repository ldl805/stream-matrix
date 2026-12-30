cmake_minimum_required(VERSION 3.14)

find_package(GTest QUIET)
if (NOT GTest_FOUND)
    message(STATUS "GTest not found - skipping unit tests")
    return()
endif()

enable_testing()
include(GoogleTest)

set(BUILD_TARGET tests)
set(RUN_TARGET run_unit_tests)

file(GLOB TESTS CONFIGURE_DEPENDS "*.h" "*.cpp")

add_executable(${BUILD_TARGET} ${TESTS})

target_link_libraries(${BUILD_TARGET} PRIVATE qmlav GTest::GTest GTest::Main)

gtest_add_tests(TARGET ${BUILD_TARGET})

add_custom_target(${RUN_TARGET}
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    DEPENDS ${BUILD_TARGET})

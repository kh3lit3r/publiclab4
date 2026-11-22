include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/releases/download/v1.16.0/googletest-1.16.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    FIND_PACKAGE_ARGS NAMES GTest
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(
    hamarc_tests
    test_archiver.cpp
)

add_dependencies(hamarc_tests hamarc)

target_link_libraries(
    hamarc_tests
    PRIVATE
        GTest::gtest_main
)

target_compile_definitions(
    hamarc_tests
    PRIVATE
        RESOURCES_DIR=\"${CMAKE_SOURCE_DIR}/tests/resources\"
        HAMARC_EXE_PATH=\"$<TARGET_FILE:hamarc>\"
)

include(GoogleTest)
gtest_discover_tests(hamarc_tests)

add_executable(
    hamming_tests
    test_hamming.cpp
    ${CMAKE_SOURCE_DIR}/lib/hamming.cpp
    ${CMAKE_SOURCE_DIR}/lib/hamming_stream.cpp
)

target_include_directories(
    hamming_tests
    PRIVATE
        ${CMAKE_SOURCE_DIR}/lib
)

target_link_libraries(
    hamming_tests
    PRIVATE
        GTest::gtest_main
)

if (NOT MSVC)
    target_compile_options(
        hamming_tests
        PRIVATE
            -Wall -Wextra -Wconversion -Wsign-conversion
    )
endif()

gtest_discover_tests(hamming_tests)
# GoogleTest is downloaded when the build is configured, the first time only.
include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE) # don't install GoogleTest with the project
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)   # only GoogleTest is used, not GoogleMock
FetchContent_MakeAvailable(googletest)

# Treat GoogleTest's headers as system headers, so warnings from inside them aren't reported for the tests.
foreach(gtest_target gtest gtest_main)
    set_property(TARGET ${gtest_target} PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES $<TARGET_PROPERTY:${gtest_target},INTERFACE_INCLUDE_DIRECTORIES>)
endforeach()


# Tests for the quotes CSV (./test_csv, or run every test with `ctest`)
add_executable(test_csv
    test_csv.cpp
)

target_compile_options(test_csv PRIVATE -Wall -Wextra)
target_link_libraries(test_csv PRIVATE core GTest::gtest_main) # gtest_main provides main()

# Register each TEST_F with CTest, so `ctest` lists and runs them individually.
include(GoogleTest)
gtest_discover_tests(test_csv)

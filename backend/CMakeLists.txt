cmake_minimum_required(VERSION 3.22)
project(chesstrain CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Drogon CONFIG REQUIRED)
find_package(GTest REQUIRED)

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(FILTER CORE_SOURCES EXCLUDE REGEX "/src/main\\.cpp$")

add_library(chesstrain_core STATIC ${CORE_SOURCES})
target_include_directories(chesstrain_core PUBLIC src third_party)
target_link_libraries(chesstrain_core PUBLIC Drogon::Drogon)

add_executable(chesstrain src/main.cpp)
target_link_libraries(chesstrain PRIVATE chesstrain_core)

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(chesstrain_tests ${TEST_SOURCES})
target_link_libraries(chesstrain_tests PRIVATE chesstrain_core GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(chesstrain_tests)
target_compile_definitions(chesstrain_tests PRIVATE MIGRATIONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/sql")
target_compile_definitions(chesstrain_tests PRIVATE FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

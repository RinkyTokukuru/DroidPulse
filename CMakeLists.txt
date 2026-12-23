cmake_minimum_required(VERSION 3.24)
project(DroidPulse VERSION 1.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

# Packaging scripts and tests expect the binaries in the top-level build directory.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

include(CTest)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Widgets Gui Sql Concurrent Svg Network LinguistTools)
if(MINGW)
    add_compile_options(-Wall -Wextra -Wpedantic -Wa,-mbig-obj)
else()
    find_package(ZLIB REQUIRED)
endif()

include(cmake/Documentation.cmake)
include(cmake/Translations.cmake)

add_subdirectory(app)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

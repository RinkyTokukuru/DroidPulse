cmake_minimum_required(VERSION 3.24)
project(DroidPulse VERSION 1.2.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(CTest)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Widgets Gui Sql Concurrent Svg Network)
if(MINGW)
    add_compile_options(-Wall -Wextra -Wpedantic -Wa,-mbig-obj)
else()
    find_package(ZLIB REQUIRED)
endif()
add_library(lab STATIC
    src/releases.cpp src/releases.h
    src/updatearchive.cpp src/updatearchive.h
    src/updatefiles.cpp src/updatefiles.h
    src/updateprocess.cpp src/updateprocess.h
    src/installer.cpp src/installer.h
    src/android.cpp src/android.h
    src/diagnostics.cpp src/diagnostics.h
    src/history.cpp src/history.h
    src/platform.cpp src/platform.h)
target_include_directories(lab PUBLIC src)
target_link_libraries(lab PUBLIC Qt6::Core Qt6::Widgets Qt6::Sql Qt6::Concurrent Qt6::Svg Qt6::Network)
if(MINGW)
    target_link_libraries(lab PRIVATE z)
else()
    target_link_libraries(lab PUBLIC ZLIB::ZLIB)
endif()
add_library(desktop STATIC src/window.cpp src/window.h src/appearance.cpp src/appearance.h
    src/setup.cpp src/setup.h src/updatespanel.cpp src/updatespanel.h)
qt_add_resources(desktop license PREFIX "/" BASE resources FILES resources/android-sdk-license.txt)
target_link_libraries(desktop PUBLIC lab)
add_executable(DroidPulse WIN32 src/main.cpp)
target_compile_definitions(DroidPulse PRIVATE APKLAB_VERSION="${PROJECT_VERSION}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/DroidPulse.version" CONTENT "${PROJECT_VERSION}\n")
if(WIN32)
    target_sources(DroidPulse PRIVATE resources/app.rc)
    target_compile_definitions(DroidPulse PRIVATE
        APP_MAJOR=${PROJECT_VERSION_MAJOR} APP_MINOR=${PROJECT_VERSION_MINOR} APP_PATCH=${PROJECT_VERSION_PATCH})
endif()
target_link_libraries(DroidPulse PRIVATE desktop)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    file(TO_CMAKE_PATH "$ENV{SystemRoot}/Fonts" system_fonts)
    foreach(name IN ITEMS android diagnostics history desktop installer routing releases updatearchive updatefiles)
        add_executable(${name}_test tests/${name}_test.cpp)
        if(name STREQUAL "desktop")
            target_link_libraries(${name}_test PRIVATE desktop Qt6::Test)
        else()
            target_link_libraries(${name}_test PRIVATE lab Qt6::Test)
        endif()
        add_test(NAME ${name} COMMAND ${name}_test)
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_FONTDIR=${system_fonts}" TIMEOUT 150)
    endforeach()
    # Downloads are opt-in via direct installer_test.exe invocations only.
    set_property(TEST installer APPEND PROPERTY ENVIRONMENT "APKLAB_TEST_GOOGLE=0" "APKLAB_TEST_AOSP=0")
endif()

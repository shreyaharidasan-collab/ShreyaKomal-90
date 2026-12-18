cmake_minimum_required(VERSION 3.16)

project(DataCentreCoolingSim VERSION 0.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(COOLING_BUILD_UI "Build the Qt dashboard (needs Qt 6 Widgets)" ON)
option(COOLING_BUILD_TESTS "Build the GoogleTest and GoogleMock suite (downloads GoogleTest)" ON)

add_subdirectory(core)

if(COOLING_BUILD_UI)
    find_package(Qt6 COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_subdirectory(ui)
    else()
        message(WARNING "Qt 6 Widgets not found: skipping the dashboard (core and console demo still build).")
    endif()
endif()

if(COOLING_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

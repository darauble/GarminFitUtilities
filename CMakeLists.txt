cmake_minimum_required(VERSION 3.18)
# One version for every program. Until the Qt6 GUI is complete, each new feature raises
# the patch number and keeps the "-b" (beta) suffix; commits are tagged dev/<version>.
project(garmin-fit-utilities VERSION 1.3.2 LANGUAGES CXX)
set(GARMIN_VERSION_SUFFIX "-b")
set(GARMIN_VERSION_STRING "${PROJECT_VERSION}${GARMIN_VERSION_SUFFIX}")

set(GARMIN_SDK_DIR_NAME "FitSDKRelease_21.171.00")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# add_compile_options(-fsycl)
set(CMAKE_BUILD_TYPE Release)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
# set(CMAKE_SKIP_RPATH TRUE)

option(OPT_BUILD_EDITOR "Build the file analysis and editing utility" ON)
option(OPT_BUILD_RENAME_FILES "Build the file renaming utility" ON)
option(OPT_BUILD_POINTS_VISITED "Check if the point was visited by activities tracks" ON)
option(OPT_BUILD_GUI "Build the GUI sports manager application" ON)
option(OPT_BUILD_SHELL "Build the ncurses textual (TUI) manager application" ON)

find_package(pugixml REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED jsoncpp)
# Compressed FIT files (.fit.7z, 7-Zip format): mandatory for every tool.
pkg_check_modules(LIBARCHIVE REQUIRED libarchive)

if(OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    # Garmin Connect Personal API download (src/connect).
    pkg_check_modules(LIBCURL REQUIRED libcurl)
    pkg_check_modules(LIBZIP REQUIRED libzip)
endif()

if(OPT_BUILD_SHELL)
    # Wide-character ncurses for UTF-8 activity/sport names.
    pkg_check_modules(NCURSESW ncursesw)
    if(NOT NCURSESW_FOUND)
        find_library(NCURSESW_LIB NAMES ncursesw)
        if(NCURSESW_LIB)
            set(NCURSESW_LIBRARIES ${NCURSESW_LIB})
            set(NCURSESW_FOUND TRUE)
        else()
            message(WARNING "ncursesw not found. TUI application (garmin-shell) will not be built.")
            set(OPT_BUILD_SHELL OFF)
        endif()
    endif()
endif()

if(OPT_BUILD_GUI)
    find_package(wxWidgets REQUIRED COMPONENTS core base)
    if(wxWidgets_FOUND)
        include(${wxWidgets_USE_FILE})
    else()
        message(WARNING "wxWidgets not found. GUI application will not be built.")
        set(OPT_BUILD_GUI OFF)
    endif()
endif()

get_filename_component(GARMIN_SDK_CPP "../${GARMIN_SDK_DIR_NAME}/cpp" ABSOLUTE "${CMAKE_CURRENT_SOURCE_DIR}")

file(GLOB GARMIN_FIT_SOURCES "${GARMIN_SDK_CPP}/*.cpp")
add_library(garmin-sdk-cpp SHARED ${GARMIN_FIT_SOURCES})
set_target_properties(garmin-sdk-cpp PROPERTIES POSITION_INDEPENDENT_CODE ON)

include_directories(${GARMIN_SDK_CPP})

# garmin-version.hpp: GARMIN_FIT_UTILITIES_VERSION_STRING for all programs.
configure_file(${CMAKE_SOURCE_DIR}/src/garmin-version.hpp.in
               ${CMAKE_BINARY_DIR}/generated/garmin-version.hpp @ONLY)
include_directories(${CMAKE_BINARY_DIR}/generated)
message(STATUS "Garmin FIT Utilities version ${GARMIN_VERSION_STRING}")

add_subdirectory("src")

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include_directories("command-args")
include_directories("compression")
include_directories("connect")
include_directories("containers")
include_directories("coordinates")
include_directories("core")
include_directories("course-converter")
include_directories("tcx-converter")
include_directories("directory-scanner")
include_directories("editor")
include_directories("exceptions")
include_directories("metadata")
include_directories("parsers")
include_directories("points-visited")
include_directories("rename-files")
include_directories("utils")
include_directories("writers")

# --- Shared libraries used by multiple front-ends -------------------------
# add_subdirectory() must be called at most once per directory, so we compute
# up front which shared components any enabled target needs and add them here.
add_subdirectory("compression")
add_subdirectory("directory-scanner")
add_subdirectory("metadata")
add_subdirectory("utils")

# parsers: needed by CLI utilities, GUI, shell, and core.
if (OPT_BUILD_POINTS_VISITED OR OPT_BUILD_EDITOR OR OPT_BUILD_RENAME_FILES OR OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    add_subdirectory("parsers")
endif()

# coordinates: needed by points-visited, editor, writers, GUI, shell.
if (OPT_BUILD_POINTS_VISITED OR OPT_BUILD_EDITOR OR OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    add_subdirectory("coordinates")
endif()

# command-args: needed by points-visited, editor (and so GUI and shell, which link editor).
if (OPT_BUILD_POINTS_VISITED OR OPT_BUILD_EDITOR OR OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    add_subdirectory("command-args")
endif()

# points-visited lib: needed by points-visited and by GUI.
if (OPT_BUILD_POINTS_VISITED OR OPT_BUILD_GUI)
    add_subdirectory("points-visited")
endif()

# rename-files lib: needed by rename-files utility and GUI.
if (OPT_BUILD_RENAME_FILES OR OPT_BUILD_GUI)
    add_subdirectory("rename-files")
endif()

# editor + containers + converters: needed by editor utility, GUI, and shell
# (shell reuses ProductScanner/SportReplacer/GpxExportScanner logic).
if (OPT_BUILD_EDITOR OR OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    add_subdirectory("editor")
    add_subdirectory("containers")
    add_subdirectory("course-converter")
    add_subdirectory("tcx-converter")
endif()

# Always build writers (GpxWriter etc.)
add_subdirectory("writers")

# core: wx-free shared library (settings, .meta cache, display model + FIT bridge,
# data dir resolver). Used by GUI, shell and editor (show activities --meta); also
# builds the connectivity tests.
if (OPT_BUILD_GUI OR OPT_BUILD_SHELL OR OPT_BUILD_EDITOR OR OPT_BUILD_RENAME_FILES)
    add_subdirectory("core")
endif()

# connect: Garmin Connect Personal API download (libcurl + libzip). Used by the
# GUI and the shell; also builds test-connect.
if (OPT_BUILD_GUI OR OPT_BUILD_SHELL)
    add_subdirectory("connect")
endif()

# --- Executables ----------------------------------------------------------
if (OPT_BUILD_POINTS_VISITED)
    add_executable(garmin-points-visited garmin-points-visited.cpp)
    target_link_libraries(garmin-points-visited command-args coordinates directory-scanner points-visited parsers metadata garmin-sdk-cpp)
endif()

if (OPT_BUILD_RENAME_FILES)
    add_executable(garmin-rename-files garmin-rename-files.cpp)
    target_link_libraries(garmin-rename-files rename-files core directory-scanner parsers metadata garmin-sdk-cpp)
endif()

if (OPT_BUILD_EDITOR)
    add_executable(garmin-edit garmin-edit.cpp)
    target_link_libraries(garmin-edit editor command-args core utils course-converter tcx-converter parsers metadata coordinates directory-scanner writers garmin-sdk-cpp pugixml)

    # Standalone test (same convention as test-core-*): CLI parsing and filtering.
    add_executable(test-garmin-edit editor/test-garmin-edit.cpp)
    target_link_libraries(test-garmin-edit editor command-args core utils course-converter tcx-converter parsers metadata coordinates directory-scanner writers garmin-sdk-cpp pugixml)
endif()

if (OPT_BUILD_GUI)
    add_subdirectory("gui")
endif()

if (OPT_BUILD_SHELL)
    add_subdirectory("shell")
endif()

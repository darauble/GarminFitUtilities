file(GLOB SHELL_SOURCES "*.cpp")

add_executable(garmin-shell ${SHELL_SOURCES})

target_include_directories(garmin-shell PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/src
    ${NCURSESW_INCLUDE_DIRS}
)

target_link_libraries(garmin-shell
    connect
    core
    parsers
    writers
    metadata
    coordinates
    directory-scanner
    editor
    utils
    garmin-sdk-cpp
    pugixml
    ${NCURSESW_LIBRARIES}
)

set_target_properties(garmin-shell PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

message(STATUS "TUI application (garmin-shell) will be built")

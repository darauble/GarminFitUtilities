file(GLOB WRITERS_SOURCES "*.cpp")
# Exclude test programs from library
list(FILTER WRITERS_SOURCES EXCLUDE REGEX "test-.*\\.cpp$")

add_library(writers STATIC ${WRITERS_SOURCES})
target_link_libraries(writers garmin-sdk-cpp parsers coordinates pugixml metadata)

# Build test program
add_executable(test-activity-writer test-activity-writer.cpp)
target_link_libraries(test-activity-writer writers metadata garmin-sdk-cpp)

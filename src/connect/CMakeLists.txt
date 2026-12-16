file(GLOB CONNECT_SOURCES "*.cpp")
list(FILTER CONNECT_SOURCES EXCLUDE REGEX "test-.*\\.cpp$")

add_library(connect STATIC ${CONNECT_SOURCES})
set_target_properties(connect PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(connect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
                           PRIVATE ${LIBCURL_INCLUDE_DIRS} ${LIBZIP_INCLUDE_DIRS})
target_link_libraries(connect PUBLIC core utils parsers metadata ${LIBCURL_LIBRARIES} ${LIBZIP_LIBRARIES})

# Network-free tests (mock HTTP, synthetic FIT files, temp dirs only).
add_executable(test-connect test-connect.cpp)
target_include_directories(test-connect PRIVATE ${LIBZIP_INCLUDE_DIRS})
target_link_libraries(test-connect connect core writers parsers metadata garmin-sdk-cpp ${LIBZIP_LIBRARIES})

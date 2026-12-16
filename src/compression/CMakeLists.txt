# fit-archive: transparent .fit.7z support (libarchive, 7-Zip format). Below the
# parsers in the dependency graph: BinaryMapper reads and writes through it.
file(GLOB FIT_ARCHIVE_SOURCES "*.cpp")
list(FILTER FIT_ARCHIVE_SOURCES EXCLUDE REGEX "test-.*\\.cpp$")

add_library(fit-archive STATIC ${FIT_ARCHIVE_SOURCES})
set_target_properties(fit-archive PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(fit-archive PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
                           PRIVATE ${LIBARCHIVE_INCLUDE_DIRS})
target_link_libraries(fit-archive PUBLIC ${LIBARCHIVE_LIBRARIES})
target_link_directories(fit-archive PUBLIC ${LIBARCHIVE_LIBRARY_DIRS})

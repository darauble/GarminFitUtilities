file(GLOB CORE_SOURCES "*.cpp")
# Exclude standalone test programs from the library.
list(FILTER CORE_SOURCES EXCLUDE REGEX "test-.*\\.cpp$")

add_library(core STATIC ${CORE_SOURCES})
set_target_properties(core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# core needs SessionScanner/ActivityData (parsers) and Sports/Flags (metadata).
# coordinates: the GPX reader in parsers uses the distance formulae.
target_link_libraries(core PUBLIC parsers coordinates metadata garmin-sdk-cpp)
target_include_directories(core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Wx-free connectivity/round-trip tests (built with the rest of the tree).
add_executable(test-core-settings test-core-settings.cpp)
target_link_libraries(test-core-settings core)

add_executable(test-core-metadata test-core-metadata.cpp)
target_link_libraries(test-core-metadata core)

add_executable(test-core-shortener test-core-shortener.cpp)
target_link_libraries(test-core-shortener core)

# Health Snapshot (sport 60) details: scanner, DetailsBuilder, record values for the graphs.
add_executable(test-core-snapshot test-core-snapshot.cpp test-core-snapshot-fit.cpp)
target_link_libraries(test-core-snapshot core utils writers)

add_executable(test-core-track test-core-track.cpp)
target_link_libraries(test-core-track core writers)

# Compressed FIT files (*.fit.7z): archive round trips, transparent reading, .meta
# validity across compression, renaming, directory scans.
add_executable(test-core-compress test-core-compress.cpp test-core-compress-fit.cpp)
target_link_libraries(test-core-compress core utils writers directory-scanner)

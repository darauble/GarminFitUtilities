if(OPT_BUILD_GUI AND wxWidgets_FOUND)
    # Check for libosmscout (required)
    find_package(PkgConfig REQUIRED)

    # Add /usr/local to pkg-config search path
    set(ENV{PKG_CONFIG_PATH} "/usr/local/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")

    pkg_check_modules(OSMSCOUT REQUIRED osmscout)
    pkg_check_modules(OSMSCOUT_MAP REQUIRED osmscout_map)
    pkg_check_modules(OSMSCOUT_MAP_CAIRO REQUIRED osmscout_map_cairo)

    message(STATUS "libosmscout found - version ${OSMSCOUT_VERSION}")
    message(STATUS "libosmscout includes: ${OSMSCOUT_INCLUDE_DIRS}")
    message(STATUS "libosmscout libs: ${OSMSCOUT_LIBRARIES}")

    # Find Import tool
    find_program(OSMSCOUT_IMPORT Import)
    if(OSMSCOUT_IMPORT)
        message(STATUS "OSMScout Import tool found at: ${OSMSCOUT_IMPORT}")
    else()
        message(WARNING "OSMScout Import tool not found. PBF to .osmscout conversion will not be available")
    endif()

    # GUI application executable - collect all .cpp files recursively
    file(GLOB_RECURSE GUI_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

    add_executable(garmin-disconnect ${GUI_SOURCES})

    # Detect SIMD instruction sets and add compiler flags
    include(CheckCXXSourceCompiles)

    # Check for AVX512F and AVX512DQ support
    set(CMAKE_REQUIRED_FLAGS "-mavx512f -mavx512dq")
    check_cxx_source_compiles("
        #include <immintrin.h>
        int main() {
            __m512 a = _mm512_setzero_ps();
            __m512i b = _mm512_set1_epi32(0);
            return 0;
        }
    " HAVE_AVX512)

    # Check for ARM NEON support
    set(CMAKE_REQUIRED_FLAGS "-mfpu=neon")
    check_cxx_source_compiles("
        #include <arm_neon.h>
        int main() {
            float32x4_t a = vdupq_n_f32(0.0f);
            return 0;
        }
    " HAVE_NEON)

    # Apply compiler flags based on detected features
    if(HAVE_AVX512)
        message(STATUS "AVX512F and AVX512DQ intrinsics supported - enabling optimizations")
        target_compile_options(garmin-disconnect PRIVATE -mavx512f -mavx512dq)
        target_compile_definitions(garmin-disconnect PRIVATE HAVE_AVX512)
    elseif(HAVE_NEON)
        message(STATUS "ARM NEON intrinsics supported - enabling optimizations")
        target_compile_options(garmin-disconnect PRIVATE -mfpu=neon)
        target_compile_definitions(garmin-disconnect PRIVATE HAVE_NEON)
    else()
        message(STATUS "No SIMD intrinsics detected - using scalar fallback")
    endif()

    # Link with existing libraries
    target_link_libraries(garmin-disconnect
        ${wxWidgets_LIBRARIES}
        connect
        core
        editor
        parsers
        writers
        metadata
        coordinates
        directory-scanner
        command-args
        rename-files
        points-visited
        utils
        garmin-sdk-cpp
        pugixml
    )

    # Get Cairo and Pango include directories
    pkg_check_modules(CAIRO REQUIRED cairo)
    pkg_check_modules(PANGOCAIRO REQUIRED pangocairo)

    # Include directories
    target_include_directories(garmin-disconnect PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/src
        ${wxWidgets_INCLUDE_DIRS}
        ${OSMSCOUT_INCLUDE_DIRS}
        ${OSMSCOUT_MAP_INCLUDE_DIRS}
        ${OSMSCOUT_MAP_CAIRO_INCLUDE_DIRS}
        ${CAIRO_INCLUDE_DIRS}
        ${PANGOCAIRO_INCLUDE_DIRS}
    )

    # Link OSMScout libraries
    target_link_libraries(garmin-disconnect
        ${OSMSCOUT_LIBRARIES}
        ${OSMSCOUT_MAP_LIBRARIES}
        ${OSMSCOUT_MAP_CAIRO_LIBRARIES}
        ${CAIRO_LIBRARIES}
    )

    # Windows-specific settings
    if(WIN32)
        set_target_properties(garmin-disconnect PROPERTIES
            WIN32_EXECUTABLE TRUE
        )
    endif()

    # Set C++ standard
    set_target_properties(garmin-disconnect PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
    )

    # Install data files to share/garmin-disconnect/data
    set(DATA_DIR "${CMAKE_SOURCE_DIR}/data")
    if(EXISTS ${DATA_DIR})
        # Install all data files
        install(DIRECTORY ${DATA_DIR}/
                DESTINATION share/garmin-disconnect/data
                FILES_MATCHING
                PATTERN "*.xml"
                PATTERN "*.ini"
                PATTERN "*.txt"
                PATTERN "*.md"
                PATTERN "*.ttf"
                PATTERN "*.oss"
                PATTERN "*.png"
                PATTERN "*.svg"
                PATTERN "*.json")
        message(STATUS "Data files will be installed from ${DATA_DIR}")
    else()
        message(WARNING "Data directory not found at ${DATA_DIR}")
    endif()

    message(STATUS "GUI application (garmin-disconnect) will be built")
else()
    message(STATUS "GUI application will not be built (OPT_BUILD_GUI=${OPT_BUILD_GUI}, wxWidgets_FOUND=${wxWidgets_FOUND})")
endif()
add_library(tcx-converter
    TcxParser.cpp
    ActivityFitBuilder.cpp
    TcxToActivityConverter.cpp
)

target_include_directories(tcx-converter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tcx-converter writers metadata garmin-sdk-cpp pugixml)

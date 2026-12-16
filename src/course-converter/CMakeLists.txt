add_library(course-converter
    CourseCalculator.cpp
    CourseFitBuilder.cpp
    GpxParser.cpp
    GpxToCourseConverter.cpp
)

target_include_directories(course-converter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(course-converter writers coordinates garmin-sdk-cpp pugixml)

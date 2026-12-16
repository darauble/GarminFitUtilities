file(GLOB METADATA "*.cpp")
add_library(metadata STATIC ${METADATA})
target_include_directories(metadata PUBLIC ${JSONCPP_INCLUDE_DIRS})
target_link_libraries(metadata PUBLIC ${JSONCPP_LIBRARIES})

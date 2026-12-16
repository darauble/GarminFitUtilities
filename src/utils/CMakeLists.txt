file(GLOB UTILS "*.cpp")
add_library(utils STATIC ${UTILS})

target_include_directories(utils PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

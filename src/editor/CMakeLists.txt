file(GLOB EDITOR "*.cpp")
# Exclude standalone test programs from the library.
list(FILTER EDITOR EXCLUDE REGEX "test-.*\\.cpp$")
add_library(editor STATIC ${EDITOR})
target_link_libraries(editor command-args core)
# "core/..." includes resolve against src/, as in the shell.
target_include_directories(editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)

file(GLOB DIR_RENAME "*.cpp")
add_library(rename-files STATIC ${DIR_RENAME})
# The renaming logic lives in core (FitNaming); this is the CLI front-end.
target_link_libraries(rename-files core directory-scanner)

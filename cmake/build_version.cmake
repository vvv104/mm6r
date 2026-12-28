# Writes the header of the build's version (mm6r/core/version.h) at every
# build: the project's number, the commit's short hash and date, and whether
# the working copy had changes. The file is rewritten only when it changes,
# so that a build without a new commit compiles nothing again.
#
# cmake -DSOURCE_DIR=<tree> -DNUMBER=<x.y.z> -DOUTPUT=<file> -P build_version.cmake

set(commit "")
set(date "")
set(modified "false")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short=8 HEAD
        WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE commit
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE failed)
    if(failed)
        set(commit "")
    else()
        execute_process(COMMAND ${GIT_EXECUTABLE} log -1 --format=%cs HEAD
            WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE date
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        execute_process(COMMAND ${GIT_EXECUTABLE} status --porcelain --untracked-files=no
            WORKING_DIRECTORY ${SOURCE_DIR} OUTPUT_VARIABLE changes
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(changes)
            set(modified "true")
        endif()
    endif()
endif()

set(text "// Written by cmake/build_version.cmake at build time.\n")
string(APPEND text "#define MM6R_VERSION_NUMBER \"${NUMBER}\"\n")
string(APPEND text "#define MM6R_VERSION_COMMIT \"${commit}\"\n")
string(APPEND text "#define MM6R_VERSION_DATE \"${date}\"\n")
string(APPEND text "#define MM6R_VERSION_MODIFIED ${modified}\n")

set(old "")
if(EXISTS ${OUTPUT})
    file(READ ${OUTPUT} old)
endif()
if(NOT old STREQUAL text)
    file(WRITE ${OUTPUT} "${text}")
endif()

cmake_minimum_required(VERSION 3.28)

project(mm6r VERSION 0.9.0 LANGUAGES CXX)

# C++20 modules are not used (docs/en/11-coding-standards.md).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

option(MM6R_BUILD_TESTS "Build unit tests" ON)
option(MM6R_BUILD_TOOLS "Build developer tools (mm6tool, mm6viewer, the Total Commander plugin)" ON)
option(MM6R_DEVELOPER_OPTIONS "The developer's own options of mm6r (--card), not in what players get" OFF)

# MSVC's debug information: a PDB for Debug, and for Release too, in the
# objects (/Z7, which a compiler cache keeps) for the linker to gather into
# the program's PDB (apps/mm6r), to read the offsets of a crash report
# (ADR-0019). Set before any target, for all of them.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
    "$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>$<$<CONFIG:Release>:Embedded>")

# Engine modules; also defines the mm6r::options target with the language
# standard and warning flags that every target links.
add_subdirectory(src)

add_subdirectory(apps/mm6r)

if(MM6R_BUILD_TOOLS)
    add_subdirectory(tools/mm6tool)
    add_subdirectory(tools/mm6log)
    add_subdirectory(tools/mm6viewer)
    if(WIN32)
        add_subdirectory(tools/totalcmd)
    endif()
endif()

if(MM6R_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

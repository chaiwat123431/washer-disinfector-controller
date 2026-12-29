cmake_minimum_required(VERSION 3.25)

project(WasherDisinfectorController
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WDC_WARNINGS_AS_ERRORS "Treat warnings in our own targets as errors" OFF)

# Linked only to our own targets so third-party code keeps its own flags.
add_library(project_warnings INTERFACE)
if(MSVC)
    target_compile_options(project_warnings INTERFACE /W4)
    if(WDC_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE /WX)
    endif()
else()
    target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(WDC_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE -Werror)
    endif()
endif()

add_subdirectory(hal)
add_subdirectory(core)
add_subdirectory(sim)

include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

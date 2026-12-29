add_library(core
    src/A0Calculator.cpp
)
target_include_directories(core PUBLIC include)
target_link_libraries(core PRIVATE project_warnings)

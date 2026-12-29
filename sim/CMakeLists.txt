add_executable(simulator
    main.cpp
    Simulation.cpp
    ThermalModel.cpp
)
target_include_directories(simulator PRIVATE .)
target_link_libraries(simulator PRIVATE core project_warnings)

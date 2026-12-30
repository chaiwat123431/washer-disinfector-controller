# Platform-independent parts, also used by the tests and the ESP32 firmware.
add_library(sim_model
    DemoProgram.cpp
    ThermalModel.cpp
)
target_include_directories(sim_model PUBLIC .)
target_link_libraries(sim_model
    PUBLIC core
    PRIVATE project_warnings
)

add_executable(simulator
    main.cpp
    Simulation.cpp
)
target_link_libraries(simulator PRIVATE sim_model project_warnings)

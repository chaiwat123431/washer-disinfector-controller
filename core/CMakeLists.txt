add_library(core
    src/A0Calculator.cpp
    src/CycleController.cpp
    src/CycleRecord.cpp
    src/FaultCode.cpp
    src/HeaterControl.cpp
    src/SensorValidator.cpp
)
target_include_directories(core PUBLIC include)
target_link_libraries(core
    PUBLIC hal
    PRIVATE project_warnings
)

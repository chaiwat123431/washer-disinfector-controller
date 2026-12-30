include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
    GIT_SHALLOW TRUE
    SYSTEM
)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(unit_tests
    A0CalculatorTest.cpp
    CycleControllerTest.cpp
    CycleRecordTest.cpp
    DemoProgramTest.cpp
    FakeHalTest.cpp
    HeaterControlTest.cpp
    SensorOffsetsTest.cpp
    SensorValidatorTest.cpp
    # The only firmware logic without Arduino dependencies.
    ${PROJECT_SOURCE_DIR}/firmware/src/SensorOffsets.cpp
)
target_include_directories(unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/firmware/src)
target_link_libraries(unit_tests PRIVATE core hal sim_model GTest::gtest_main project_warnings)

include(GoogleTest)
gtest_discover_tests(unit_tests)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    set(cycle_cases
        normal
        emergency_stop
        door_opened
        control_loop_stall
        sensor_invalid
        sensor_disagreement
        temp_out_of_range
        low_water_level
        heater_timeout
        a0_not_reached
    )
    function(add_simulator_test name program case)
        add_test(NAME ${name}
            COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_simulator.py
                    $<TARGET_FILE:simulator> ${program} ${case}
        )
    endfunction()

    add_simulator_test(simulator.bad-arguments standard bad-arguments)
    foreach(case ${cycle_cases})
        add_simulator_test(simulator.${case} standard ${case})
        add_simulator_test(simulator.demo.${case} demo ${case})
    endforeach()
else()
    message(WARNING "Python 3 not found, simulator tests are skipped")
endif()

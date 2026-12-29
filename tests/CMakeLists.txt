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
    FakeHalTest.cpp
    HeaterControlTest.cpp
    SensorValidatorTest.cpp
)
target_link_libraries(unit_tests PRIVATE core hal GTest::gtest_main project_warnings)

include(GoogleTest)
gtest_discover_tests(unit_tests)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    foreach(case
        normal
        bad-arguments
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
        add_test(NAME simulator.${case}
            COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/check_simulator.py
                    $<TARGET_FILE:simulator> ${case}
        )
    endforeach()
else()
    message(WARNING "Python 3 not found, simulator tests are skipped")
endif()

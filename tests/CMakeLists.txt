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

include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(cooling_tests
    CoolingUnitTest.cpp
    CoolingZoneTest.cpp
    CoolingZoneLifecycleTest.cpp
    DataCenterTest.cpp
    LayoutTest.cpp
    ZoneLifecycleStateTest.cpp
    DataCenterMockTest.cpp
    FailoverStrategyTest.cpp
    MaintenanceAndFailureTest.cpp
    PersistenceTest.cpp
    PolicyCatalogTest.cpp
    SimulationControllerMockTest.cpp
)
target_link_libraries(cooling_tests PRIVATE cooling_core GTest::gtest_main GTest::gmock)
target_include_directories(cooling_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

include(GoogleTest)
gtest_discover_tests(cooling_tests)

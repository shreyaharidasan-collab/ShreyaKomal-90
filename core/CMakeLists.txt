add_library(cooling_core STATIC
    domain/Types.cpp
    domain/IncidentLog.cpp
    domain/Workload.cpp
    domain/WorkloadFactory.cpp
    domain/ComputeRack.cpp
    domain/CoolingUnit.cpp
    domain/CoolingUnitFactory.cpp
    domain/ThrottlingPolicy.cpp
    domain/FailoverStrategy.cpp
    domain/PolicyCatalog.cpp
    domain/CoolingZone.cpp
    domain/ZoneLifecycle.cpp
    domain/DataCenter.cpp
    domain/DataCenterBuilder.cpp
    infra/SimulatedTemperatureSensor.cpp
    infra/InMemoryDataStore.cpp
    infra/FileDataStore.cpp
    infra/SnapshotCodec.cpp
    app/SimulationController.cpp
    app/IncidentQueryService.cpp
    app/DemoLayout.cpp
)

target_include_directories(cooling_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cooling_core PUBLIC cxx_std_17)

add_executable(cooling_console_demo demo/console_main.cpp)
target_link_libraries(cooling_console_demo PRIVATE cooling_core)

# core/ must never depend on Qt or on ui/ (NFR2).

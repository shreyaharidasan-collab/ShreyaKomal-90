# Data Centre Cooling Management System

CS 3307A, Deliverable 3 (Group 90): Komal Rudra and Shreya Haridasan.

A simulation of a data centre's cooling system. When a cooling unit fails, the system decides
which workloads to throttle, whether load can move to zones with spare capacity, and when a
zone is stable enough to be called safe again. Every step is written to a timestamped incident log.

Demo video: TODO add the D3 video link here before submitting

## Build and run

You need CMake 3.16+, a C++17 compiler, and Qt 6 (Widgets) for the dashboard.

**Qt Creator (recommended)**

1. File > Open File or Project, choose the top-level `CMakeLists.txt`.
2. Pick a Qt 6 kit and click Configure Project.
3. Run the `cooling_dashboard` target.

**Command line**

```
cmake -S . -B build
cmake --build build
./build/ui/cooling_dashboard        # Qt dashboard
./build/core/cooling_console_demo        # same scenario without Qt, prints the incident timeline
```

If Qt 6 is not found, CMake prints a warning and still builds `core/` and the console demo.
Use `-DCOOLING_BUILD_UI=OFF` to skip the dashboard on purpose.

**Tests (GoogleTest and Google Mock v1.15.2, downloaded by CMake on first configure)**

Tests are ON by default (`-DCOOLING_BUILD_TESTS=OFF` to skip). In Qt Creator run the `cooling_tests` target.

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

`core/` and `tests/` need no Qt, so the tests also build with `-DCOOLING_BUILD_UI=OFF`.

## Using the dashboard

The window has four views (tabs).

1. **Dashboard**: press **Start** (or **Step**; each tick is one simulated second). Select a zone row,
   press **Simulate Failure...**, pick a unit and confirm. The zone goes Normal, Warning, Critical,
   Throttled, Recovering, Normal. Pick a **throttling policy** and a **failover strategy** from the
   drop-downs at any time; the next incident uses them. **Save...** and **Load...** write and read
   the whole simulation state. A corrupt or unknown file is refused with a message and the
   running simulation is left alone. The speed box has a slow setting for watching each state.
2. **Incident History**: every transition, throttling action, failover, failure and repair, newest
   first, with a zone filter.
3. **Maintenance**: select a failed unit, enter a technician, press **Log maintenance record**, then
   **Resolve incident**. Resolving without a record is refused (BR5). Resolving releases the
   throttling and takes back any load moved to another zone.
4. **Layout**: edit zones, racks (`workload utilization`) and cooling units (`type kW`) in the table,
   then **Apply layout**. Invalid input is refused with a reason and the old layout is kept.

Status is shown as a symbol and text as well as a colour.

## Repository layout

```
core/            No Qt, no UI code. Builds and runs on its own.
  domain/        Zones, lifecycle states, racks, units, workloads, policies, strategies, PolicyCatalog, incident log, builder
  app/           SimulationController, IncidentQueryService, DTOs, demo layout
  infra/         SimulatedClock, SimulatedTemperatureSensor, FileDataStore, InMemoryDataStore, SnapshotCodec
  demo/          Console demo of the failure scenario (no Qt)
ui/              Qt dashboard (talks to core/app only, via plain DTOs)
tests/           GoogleTest and Google Mock cases
report/          D3_UML.pdf and D3_Final_Design_Report.pdf (and earlier D2 documents)
```

## Requirements status

All ten requirements are reachable from the running application.

| ID | Priority | Requirement | Status | Where to see it |
|----|----------|-------------|--------|-----------------|
| FR1 | Must | Rack heat from workload type and utilization each tick | Implemented | `ComputeRack::heatGeneratedKw`, `CoolingZone::advanceThermal`; Dashboard heat column |
| FR2 | Must | Guarded Normal / Warning / Critical transitions over a sustained window | Implemented | `CoolingZone::evaluateState`; Dashboard status column |
| FR3 | Must | Configurable throttling policy on Critical | Implemented | Throttling drop-down (Strategy, four-way catalog) |
| FR4 | Must | Failover to zones with spare capacity | Implemented | Failover drop-down; single hop |
| FR5 | Must | Timestamped incident log of every transition and incident | Implemented | Incident History tab |
| FR6 | Must | Operator triggers a simulated unit failure | Implemented | Dashboard > Simulate Failure... |
| FR7 | Should | Configure layout (zones, racks, units) | Implemented | Layout tab, `SimulationController::applyLayout` |
| FR8 | Should | Save and load full state, reject corrupt files | Implemented | Save... / Load... buttons, `SnapshotCodec`, `FileDataStore` |
| FR9 | Should | Unit Repaired only after a maintenance record | Implemented | Maintenance tab, `DataCenter::repairUnit` |
| FR10 | Could | Switch throttling policy and failover strategy at runtime | Implemented | Drop-downs on the Dashboard |

## Design patterns in use

| Pattern | Kind | Where | Used by |
|---------|------|-------|---------|
| Factory Method | Creational | `CoolingUnitFactory`, `WorkloadFactory`, `PolicyCatalog` | Builder, layout editor and the policy drop-downs create objects by name |
| Builder | Creational | `DataCenterBuilder` | `buildDemoDataCenter` |
| Strategy | Behavioural | `ThrottlingPolicy`, `FailoverStrategy` | Chosen by the operator at runtime; called by `CoolingZone` and `DataCenter` |
| State | Behavioural | `ZoneLifecycleState` and five states in `ZoneLifecycle.cpp` | `CoolingZone::evaluateState` hands each reading to the current state |
| Observer | Behavioural | `UnitObserver`, `CoolingZone`, `UnitIncidentRecorder` | A failing unit notifies its zone and the incident log |

## Design notes

- **External boundaries (DP7)** are domain-owned interfaces injected through constructors:
  `IClock`, `ITemperatureSensor` and `IDataStore`. Tests replace each with a Google Mock.
- **Layering**: `ui/` only calls `core/app/`, which returns plain DTOs. The only places that wire
  concrete infrastructure into the core are `ui/main.cpp` and `demo/console_main.cpp`.
- **Sensor failure (DP9)**: a missing reading is replaced by the last known safe temperature plus
  a margin, never by a falsely low value, and a `Sensor degraded` incident is logged.
- **Persistence**: `DataCenter::snapshot()` and `restore()` exchange plain data. `restore` validates
  the whole snapshot first and changes nothing if anything is wrong.
- **Critical** lasts one evaluation: the breach is confirmed (Critical), then throttling is applied
  and the zone becomes Throttled.

## Third-party code

GoogleTest and Google Mock v1.15.2 (BSD 3-Clause), fetched by CMake for the tests only. Qt 6 (LGPL)
for the dashboard.

## Known limitations

- Failover is a single redistribution pass; multi-hop cascading is not implemented.
- The Qt views use `QTableWidget` rather than item models.
- The save file is a plain text format of our own (`COOLINGSIM-STATE 1`) with a checksum line, so a file that was edited or damaged is refused. It is not meant to be edited by hand. The proposal said JSON; we chose a simple line-based format instead (see the change log in the report).

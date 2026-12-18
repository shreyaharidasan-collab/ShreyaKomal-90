set(CMAKE_AUTOMOC ON)

add_executable(cooling_dashboard
    main.cpp
    MainWindow.h
    MainWindow.cpp
)

target_link_libraries(cooling_dashboard PRIVATE cooling_core Qt6::Widgets)

cmake_minimum_required(VERSION 3.21)
project(ClassPilot VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Sql)

add_library(classpilot_logging STATIC shared/logging.cpp)
target_include_directories(classpilot_logging PUBLIC shared)
target_link_libraries(classpilot_logging PRIVATE Qt6::Core)

add_library(classpilot_protocol STATIC
    shared/domain/models.h
    shared/domain/device_type.h
    shared/protocol/message.h
    shared/protocol/message.cpp
    shared/protocol/json_line_framer.h
    shared/protocol/json_line_framer.cpp
)
target_include_directories(classpilot_protocol PUBLIC shared)
target_link_libraries(classpilot_protocol PUBLIC Qt6::Core)

add_library(classpilot_database STATIC
    core/database/database.h
    core/database/database.cpp
    core/database/repository.h
    core/database/repository.cpp
    core/database/schema.h
)
target_include_directories(classpilot_database PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} shared)
target_link_libraries(classpilot_database PUBLIC Qt6::Sql)

add_library(classpilot_network STATIC core/network/device_server.h core/network/device_server.cpp core/services/control_service.h core/services/control_service.cpp core/services/operations.h core/services/operations.cpp)
set_target_properties(classpilot_network PROPERTIES AUTOMOC ON)
target_include_directories(classpilot_network PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(classpilot_network PUBLIC classpilot_database classpilot_protocol Qt6::Network)
if(MSVC)
    target_compile_options(classpilot_network PRIVATE /utf-8)
endif()

add_library(classpilot_monitor_ui STATIC
    apps/monitor/monitor_window.h apps/monitor/monitor_window.cpp
    apps/monitor/device_table.h apps/monitor/device_table.cpp
    apps/monitor/operations_pages.cpp
)
target_link_libraries(classpilot_monitor_ui PUBLIC classpilot_network Qt6::Widgets)
if(MSVC)
    target_compile_options(classpilot_monitor_ui PRIVATE /utf-8)
endif()

qt_add_executable(ClassPilot WIN32 apps/monitor/main.cpp)
target_link_libraries(ClassPilot PRIVATE classpilot_logging classpilot_monitor_ui)

add_library(classpilot_simulator STATIC apps/simulator/simulator.h apps/simulator/simulator.cpp)
set_target_properties(classpilot_simulator PROPERTIES AUTOMOC ON)
target_include_directories(classpilot_simulator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(classpilot_simulator PUBLIC classpilot_protocol Qt6::Network)

qt_add_executable(DeviceSimulator WIN32 apps/simulator/main.cpp)
target_link_libraries(DeviceSimulator PRIVATE classpilot_logging classpilot_simulator Qt6::Widgets)

if(MSVC)
    target_compile_options(classpilot_simulator PRIVATE /utf-8)
    target_compile_options(classpilot_database PRIVATE /utf-8)
    target_compile_options(ClassPilot PRIVATE /utf-8)
    target_compile_options(DeviceSimulator PRIVATE /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(classpilot_protocol_tests tests/protocol_test.cpp)
    set_target_properties(classpilot_protocol_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(classpilot_protocol_tests PRIVATE classpilot_protocol Qt6::Test)
    if(MSVC)
        target_compile_options(classpilot_protocol_tests PRIVATE /utf-8)
    endif()
    add_test(NAME classpilot_protocol COMMAND classpilot_protocol_tests)
    set_tests_properties(classpilot_protocol PROPERTIES TIMEOUT 20)
    add_executable(classpilot_database_tests tests/database_test.cpp)
    set_target_properties(classpilot_database_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(classpilot_database_tests PRIVATE classpilot_database Qt6::Test)
    if(MSVC)
        target_compile_options(classpilot_database_tests PRIVATE /utf-8)
    endif()
    add_test(NAME classpilot_database COMMAND classpilot_database_tests)
    set_tests_properties(classpilot_database PROPERTIES TIMEOUT 30)
    add_executable(classpilot_simulator_tests tests/simulator_test.cpp)
    set_target_properties(classpilot_simulator_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(classpilot_simulator_tests PRIVATE classpilot_simulator Qt6::Test)
    add_dependencies(classpilot_simulator_tests DeviceSimulator)
    add_test(NAME classpilot_simulator COMMAND classpilot_simulator_tests)
    set_tests_properties(classpilot_simulator PROPERTIES TIMEOUT 25)
    add_executable(classpilot_view_tests tests/monitor_view_test.cpp)
    set_target_properties(classpilot_view_tests PROPERTIES AUTOMOC ON)
    target_link_libraries(classpilot_view_tests PRIVATE classpilot_monitor_ui classpilot_simulator Qt6::Test)
    if(MSVC)
        target_compile_options(classpilot_view_tests PRIVATE /utf-8)
    endif()
    add_test(NAME classpilot_view COMMAND classpilot_view_tests)
    set_tests_properties(classpilot_view PROPERTIES TIMEOUT 25)
endif()

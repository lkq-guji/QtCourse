cmake_minimum_required(VERSION 3.21)
project(ClassPilot VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Sql)

add_library(classpilot_logging STATIC shared/logging.cpp)
target_include_directories(classpilot_logging PUBLIC shared)
target_link_libraries(classpilot_logging PRIVATE Qt6::Core)

qt_add_executable(ClassPilot WIN32 apps/monitor/main.cpp)
target_link_libraries(ClassPilot PRIVATE classpilot_logging Qt6::Widgets Qt6::Network Qt6::Sql)

qt_add_executable(DeviceSimulator WIN32 apps/simulator/main.cpp)
target_link_libraries(DeviceSimulator PRIVATE classpilot_logging Qt6::Widgets Qt6::Network)

if(MSVC)
    target_compile_options(ClassPilot PRIVATE /utf-8)
    target_compile_options(DeviceSimulator PRIVATE /utf-8)
endif()

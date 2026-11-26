QT += widgets sql network
CONFIG += c++17
TEMPLATE = app
TARGET = ClinicLab
SOURCES += main.cpp database.cpp window.cpp directory.cpp
HEADERS += database.h window.h directory.h
RESOURCES += resources.qrc
msvc: QMAKE_CXXFLAGS += /utf-8

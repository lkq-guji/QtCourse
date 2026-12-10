QT += core gui widgets network
CONFIG += c++17
TEMPLATE = app
TARGET = ChatServer
SOURCES += main.cpp chatserver.cpp
HEADERS += chatserver.h ../common/protocol.h ../common/windowstyle.h

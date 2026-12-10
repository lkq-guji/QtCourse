QT += core gui widgets network
CONFIG += c++17
TEMPLATE = app
TARGET = ChatClient
SOURCES += main.cpp chatclient.cpp
HEADERS += chatclient.h ../common/protocol.h ../common/windowstyle.h

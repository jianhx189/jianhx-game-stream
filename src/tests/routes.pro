QT += core network
QT -= gui
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = routes
SOURCES += routes.cpp
LIBS += -lws2_32 -liphlpapi
QMAKE_CXXFLAGS += /utf-8

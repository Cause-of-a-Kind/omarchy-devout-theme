QT += core testlib
QT -= gui
CONFIG += testcase console c++17
TARGET = integration-tests
QMAKE_LFLAGS += -Wl,--wrap=fsync
SOURCES += $$PWD/test_integration.cpp
include(../integration.pri)

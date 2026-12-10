QT += testlib gui
CONFIG += testcase console c++17
TEMPLATE = app
TARGET = renderer-tests
include(../renderer.pri)
SOURCES += $$PWD/test_renderer.cpp

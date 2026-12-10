QT += core gui qml quick quickcontrols2 concurrent testlib
CONFIG += console c++17 testcase
TARGET = controller-tests
SOURCES += $$PWD/test_controller.cpp $$PWD/../store.cpp $$PWD/../controller.cpp
HEADERS += $$PWD/../store.h $$PWD/../controller.h
RESOURCES += $$PWD/../app.qrc
include($$PWD/../renderer.pri)

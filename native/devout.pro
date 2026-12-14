QT += core gui qml quick quickcontrols2 concurrent network
CONFIG += c++17
CONFIG -= app_bundle
TARGET = devout
SOURCES += $$PWD/main.cpp $$PWD/store.cpp $$PWD/controller.cpp $$PWD/update.cpp
HEADERS += $$PWD/store.h $$PWD/controller.h $$PWD/update.h
RESOURCES += $$PWD/app.qrc
include($$PWD/renderer.pri)
include($$PWD/integration.pri)

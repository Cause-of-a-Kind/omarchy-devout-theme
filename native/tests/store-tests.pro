QT += core gui testlib
CONFIG += console c++17 testcase
CONFIG -= app_bundle
TARGET = store-tests
SOURCES += $$PWD/test_store.cpp $$PWD/../store.cpp
HEADERS += $$PWD/../store.h
include($$PWD/../renderer.pri)

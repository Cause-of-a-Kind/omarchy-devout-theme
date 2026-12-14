QT += core network testlib
QT -= gui
CONFIG += console testcase c++17
CONFIG -= app_bundle
TARGET = update-tests
SOURCES += $$PWD/test_update.cpp $$PWD/../update.cpp
HEADERS += $$PWD/../update.h

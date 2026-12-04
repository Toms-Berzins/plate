QT += core gui network quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = plate_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/backend.h ../src/mqtt.h ../src/theme.h ../src/translator.h
SOURCES += plate_tests.cpp ../src/backend.cpp ../src/mqtt.cpp ../src/theme.cpp ../src/translator.cpp

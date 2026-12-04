QT += core gui network qml quick quickcontrols2

CONFIG += c++17 release
TARGET = plate
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/mqtt.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/mqtt.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

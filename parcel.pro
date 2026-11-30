QT += core gui qml quick quickcontrols2 dbus network

CONFIG += c++17 release
TARGET = parcel
TEMPLATE = app

HEADERS += \
    src/askpass.h \
    src/backend.h \
    src/cli.h \
    src/manifest.h \
    src/parsers.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/askpass.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/main.cpp \
    src/manifest.cpp \
    src/parsers.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

QT += core gui quick quickcontrols2 testlib dbus network
CONFIG += c++17 testcase
TARGET = parcel_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/askpass.h \
    ../src/backend.h \
    ../src/manifest.h \
    ../src/parsers.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    parcel_tests.cpp \
    ../src/askpass.cpp \
    ../src/backend.cpp \
    ../src/manifest.cpp \
    ../src/parsers.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

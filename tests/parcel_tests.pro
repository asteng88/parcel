QT += core gui quick quickcontrols2 testlib dbus network
CONFIG += c++17 testcase
TARGET = parcel_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/askpass.h \
    ../src/aur_publisher.h \
    ../src/backend.h \
    ../src/fedora_tools.h \
    ../src/manifest.h \
    ../src/menu_manager.h \
    ../src/package_inspector.h \
    ../src/parsers.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    parcel_tests.cpp \
    ../src/askpass.cpp \
    ../src/aur_publisher.cpp \
    ../src/backend.cpp \
    ../src/fedora_tools.cpp \
    ../src/manifest.cpp \
    ../src/menu_manager.cpp \
    ../src/package_inspector.cpp \
    ../src/parsers.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

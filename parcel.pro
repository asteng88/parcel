QT += core gui qml quick quickcontrols2 dbus network

CONFIG += c++17 release
TARGET = parcel
TEMPLATE = app

HEADERS += \
    src/askpass.h \
    src/aur_publisher.h \
    src/backend.h \
    src/cli.h \
    src/fedora_tools.h \
    src/manifest.h \
    src/menu_manager.h \
    src/package_inspector.h \
    src/parsers.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/askpass.cpp \
    src/aur_publisher.cpp \
    src/backend.cpp \
    src/cli.cpp \
    src/fedora_tools.cpp \
    src/main.cpp \
    src/manifest.cpp \
    src/menu_manager.cpp \
    src/package_inspector.cpp \
    src/parsers.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc

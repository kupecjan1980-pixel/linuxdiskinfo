QT += core gui qml quick quickcontrols2 dbus network concurrent

CONFIG += c++17 release
TARGET = linuxdiskinfo
TEMPLATE = app

HEADERS += \
    src/disks.h \
    src/flash.h \
    src/hardware.h \
    src/health.h \
    src/skins.h \
    src/theme.h \
    src/translator.h \
    src/updater.h \
    src/usbbridge.h

SOURCES += \
    src/main.cpp \
    src/disks.cpp \
    src/flash.cpp \
    src/hardware.cpp \
    src/health.cpp \
    src/skins.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/updater.cpp \
    src/usbbridge.cpp

RESOURCES += src/resources.qrc

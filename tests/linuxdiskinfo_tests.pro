QT += core gui quick quickcontrols2 testlib dbus network concurrent
CONFIG += c++17 testcase
TARGET = linuxdiskinfo_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/flash.h ../src/hardware.h ../src/health.h ../src/skins.h ../src/theme.h ../src/translator.h ../src/updater.h ../src/usbbridge.h
SOURCES += linuxdiskinfo_tests.cpp ../src/flash.cpp ../src/hardware.cpp ../src/health.cpp ../src/skins.cpp ../src/theme.cpp ../src/translator.cpp ../src/updater.cpp ../src/usbbridge.cpp
RESOURCES += ../src/resources.qrc

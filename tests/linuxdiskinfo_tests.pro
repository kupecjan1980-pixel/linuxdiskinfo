QT += core gui quick quickcontrols2 testlib dbus network concurrent
CONFIG += c++17 testcase
TARGET = linuxdiskinfo_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/health.h ../src/skins.h ../src/theme.h ../src/translator.h
SOURCES += linuxdiskinfo_tests.cpp ../src/health.cpp ../src/skins.cpp ../src/theme.cpp ../src/translator.cpp

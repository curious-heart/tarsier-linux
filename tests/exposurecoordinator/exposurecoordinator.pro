QT = core testlib
CONFIG += testcase c++11 console
TARGET = tst_exposurecoordinator
INCLUDEPATH += $$PWD/../../tarsier
include(../../tarsier/exposure/exposure_coordinator.pri)
SOURCES += tst_exposurecoordinator.cpp

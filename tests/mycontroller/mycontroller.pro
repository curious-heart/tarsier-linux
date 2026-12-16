QT += testlib serialport serialbus network xml widgets
CONFIG += testcase c++11
TARGET = tst_mycontroller
app = $$PWD/../../tarsier
INCLUDEPATH += $$app
SOURCES += tst_mycontroller.cpp $$app/mycontroller.cpp $$app/settingcfg.cpp \
    $$app/fpdmodels.cpp $$app/logger.cpp $$app/version_def.cpp
HEADERS += $$app/mycontroller.h $$app/settingcfg.h $$app/logger.h
include($$app/dr/dr.pri)

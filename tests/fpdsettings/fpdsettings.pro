QT += widgets testlib serialport network xml
CONFIG += testcase c++11
TARGET = tst_fpdsettings

# Only the settings dialogs and configuration layer. No device SDK or controller.
app = $$PWD/../../tarsier
INCLUDEPATH += $$app
SOURCES += tst_fpdsettings.cpp \
    $$app/fpdmodels.cpp $$app/fpdsetting.cpp $$app/systemsetting.cpp \
    $$app/settingcfg.cpp $$app/logger.cpp $$app/version_def.cpp
HEADERS += $$app/fpdsetting.h $$app/systemsetting.h $$app/settingcfg.h $$app/logger.h
FORMS += $$app/fpdsetting.ui $$app/systemsetting.ui

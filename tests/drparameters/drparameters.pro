QT = core testlib
CONFIG += testcase c++11 console
TARGET = tst_drparameters
dr = $$PWD/../../tarsier/dr
INCLUDEPATH += $$dr
SOURCES += tst_drparameters.cpp $$dr/dr_parameters.cpp
HEADERS += $$dr/dr_parameters.h $$dr/dr_registers.h

include(../mainwindow/offline.pri)
TARGET = tst_mainwindowcontroller
SOURCES += tst_mainwindowcontroller.cpp $$app/mycontroller.cpp
DEFINES += TARSIER_TEST_PORTS

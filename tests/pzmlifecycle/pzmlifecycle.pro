QT -= gui
QT += testlib network serialport xml
CONFIG += testcase console c++11
TARGET = tst_pzmlifecycle
app = $$PWD/../../tarsier
sdk = $$app/pzm/sdk_4.4.1/ComApi
INCLUDEPATH += $$app $$sdk
SOURCES += tst_pzmlifecycle.cpp $$app/pzm/pzm_fpd.cpp $$app/logger.cpp $$app/version_def.cpp
SOURCES += $$app/pzm/pzm_network.cpp $$app/settingcfg.cpp $$app/fpdmodels.cpp
HEADERS += $$app/settingcfg.h
HEADERS += mock.h $$app/pzm/pzm_fpd.h $$app/logger.h

# 模拟库只从测试程序获取状态，不链接真实 SDK。
QMAKE_LFLAGS += -rdynamic
mock.target = libMockComApi.so
mock.depends = $$PWD/mock.cpp $$PWD/mock.h $$sdk/NetCom.h
mock.commands = $(CXX) $(CXXFLAGS) $(INCPATH) -fPIC -shared $$PWD/mock.cpp -o $$mock.target
QMAKE_EXTRA_TARGETS += mock
PRE_TARGETDEPS += $$mock.target
QMAKE_CLEAN += $$mock.target
LIBS += -ldl

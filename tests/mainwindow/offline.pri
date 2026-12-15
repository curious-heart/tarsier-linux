QT += widgets testlib serialport serialbus network xml websockets
CONFIG += testcase c++11
app = $$PWD/../../tarsier
INCLUDEPATH += $$PWD $$app
# 仅编译旧 SDK 的类型声明，不链接 SDK、真实设备或平台实现。
QMAKE_CXXFLAGS += -include $$PWD/compat.h
DEFINES += TARSIER_OFFLINE_TEST
QMAKE_LFLAGS += -Wl,--wrap=system

SOURCES += $$PWD/offline_devices.cpp \
    $$app/mainwindow.cpp $$app/ExpoParamSettingdialog.cpp $$app/exitsystem.cpp \
    $$app/fpdmodels.cpp $$app/fpdsetting.cpp $$app/systemsetting.cpp \
    $$app/settingcfg.cpp $$app/logger.cpp $$app/version_def.cpp \
    $$app/imagelabel.cpp $$app/imageoperation.cpp $$app/lowbatterywarning.cpp $$app/maskwidget.cpp
HEADERS += $$app/mainwindow.h $$app/ExpoParamSettingdialog.h $$app/exitsystem.h \
    $$app/fpdsetting.h $$app/systemsetting.h $$app/settingcfg.h $$app/logger.h \
    $$app/imagelabel.h $$app/imageoperation.h $$app/lowbatterywarning.h $$app/maskwidget.h \
    $$app/mycontroller.h $$app/pzm/pzm_fpd.h
FORMS += $$app/mainwindow.ui $$app/ExpoParamSettingdialog.ui $$app/exitsystem.ui \
    $$app/fpdsetting.ui $$app/systemsetting.ui $$app/lowbatterywarning.ui $$app/maskwidget.ui
RESOURCES += $$app/source.qrc

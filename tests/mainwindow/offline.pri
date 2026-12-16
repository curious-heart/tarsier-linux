QT += widgets testlib serialport serialbus network xml websockets
CONFIG += testcase c++11
app = $$PWD/../../tarsier
INCLUDEPATH += $$PWD $$app
INCLUDEPATH += $$app/pzm/sdk_4.4.1/ComApi
DEFINES += TARSIER_OFFLINE_TEST
QMAKE_LFLAGS += -Wl,--wrap=system

SOURCES += $$PWD/offline_devices.cpp \
    $$app/mainwindow.cpp $$app/ExpoParamSettingdialog.cpp $$app/exitsystem.cpp \
    $$app/pzm/pzm_network.cpp \
    $$app/fpdmodels.cpp $$app/fpdsetting.cpp $$app/systemsetting.cpp \
    $$app/settingcfg.cpp $$app/logger.cpp $$app/version_def.cpp \
    $$app/imagelabel.cpp $$app/lowbatterywarning.cpp $$app/maskwidget.cpp
HEADERS += $$app/mainwindow.h $$app/ExpoParamSettingdialog.h $$app/exitsystem.h \
    $$app/fpdsetting.h $$app/systemsetting.h $$app/settingcfg.h $$app/logger.h \
    $$app/imagelabel.h $$app/lowbatterywarning.h $$app/maskwidget.h \
    $$app/mycontroller.h $$app/pzm/pzm_fpd.h
FORMS += $$app/mainwindow.ui $$app/ExpoParamSettingdialog.ui $$app/exitsystem.ui \
    $$app/fpdsetting.ui $$app/systemsetting.ui $$app/lowbatterywarning.ui $$app/maskwidget.ui
RESOURCES += $$app/source.qrc

SOURCES += $$app/image/image_frame.cpp $$app/image/frame_storage.cpp $$app/image/frame_receiver.cpp
HEADERS += $$app/image/image_frame.h $$app/image/frame_storage.h $$app/image/frame_receiver.h
include($$app/dr/dr.pri)

SOURCES += $$app/exposure/exposure_recovery.cpp
HEADERS += $$app/exposure/exposure_recovery.h
SOURCES += $$app/exposure/exposure_coordinator.cpp
HEADERS += $$app/connection_state.h $$app/exposure/exposure_coordinator.h

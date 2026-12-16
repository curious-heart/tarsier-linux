#QT       += core gui serialbus serialport xml network websockets quick qml virtualkeyboard
QT       += core gui serialbus serialport xml network websockets
QTPLUGIN += qtvirtualkeyboardplugin

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$PWD/pzm/sdk_4.4.1/ComApi
# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    ExpoParamSettingdialog.cpp \
    common_tool_func.cpp \
    exitsystem.cpp \
    pzm/pzm_network.cpp \
    fpdmodels.cpp \
    fpdsetting.cpp \
    globalapplication.cpp \
    imagelabel.cpp \
    logger.cpp \
    lowbatterywarning.cpp \
    main.cpp \
    mainwindow.cpp \
    maskwidget.cpp \
    mycontroller.cpp \
    pzm/pzm_fpd.cpp \
    settingcfg.cpp \
    systemsetting.cpp \
    thirdpart/qtlocalpeer.cpp \
    thirdpart/qtlockedfile.cpp \
    thirdpart/qtlockedfile_unix.cpp \
    thirdpart/qtsingleapplication.cpp \
    thirdpart/qtsinglecoreapplication.cpp \
    version_def.cpp

HEADERS += \
    ExpoParamSettingdialog.h \
    common_tool_func.h \
    exitsystem.h \
    fpdmodels.h \
    fpdsetting.h \
    globalapplication.h \
    imagelabel.h \
    logger.h \
    lowbatterywarning.h \
    mainwindow.h \
    maskwidget.h \
    mycontroller.h \
    pzm/pzm_fpd.h \
    pzm/pzm_api.h \
    pzm/sdk_4.4.1/ComApi/NetCom.h \
    runtimepaths.h \
    settingcfg.h \
    systemsetting.h \
    thirdpart/qtlocalpeer.h \
    thirdpart/qtlockedfile.h \
    thirdpart/qtsingleapplication.h \
    thirdpart/qtsinglecoreapplication.h \
    version_def.h

FORMS += \
    ExpoParamSettingdialog.ui \
    exitsystem.ui \
    fpdsetting.ui \
    lowbatterywarning.ui \
    mainwindow.ui \
    maskwidget.ui \
    systemsetting.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    source.qrc

DISTFILES += \
    data/base.xml \
    data/settingCfg.ini \
    images/green.png \
    images/red.png \
    deploy-runtime.sh

# Qt Creator 和命令行共用同一构建规则。仅检查运行文件，不因检查而重新链接。
runtime_root = $$OUT_PWD
!isEmpty(DESTDIR): runtime_root = $$absolute_path($$DESTDIR, $$OUT_PWD)
runtime.target = deploy-runtime
runtime.depends = FORCE
runtime.commands = /bin/sh $$shell_quote($$PWD/deploy-runtime.sh) $$shell_quote($$runtime_root)
runtime_app.target = $(TARGET)
runtime_app.depends = | deploy-runtime
QMAKE_EXTRA_TARGETS += runtime runtime_app

SOURCES += image/image_frame.cpp image/frame_storage.cpp image/frame_receiver.cpp
HEADERS += image/image_frame.h image/frame_storage.h image/frame_receiver.h
include(dr/dr.pri)

SOURCES += exposure/exposure_recovery.cpp
HEADERS += exposure/exposure_recovery.h
SOURCES += exposure/exposure_coordinator.cpp
HEADERS += connection_state.h exposure/exposure_coordinator.h

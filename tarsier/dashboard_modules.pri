# 正式程序和两条主窗口测试路径共用。设备实现、配置、日志和文件工具由调用方提供。
# 仅复用 DR 或操作协调器时，可单独包含对应的子清单。
include($$PWD/dr/dr.pri)
include($$PWD/exposure/exposure_coordinator.pri)
SOURCES += $$PWD/exposure/exposure_recovery.cpp \
           $$PWD/image/image_frame.cpp \
           $$PWD/image/frame_receiver.cpp \
           $$PWD/image/frame_storage.cpp
HEADERS += $$PWD/exposure/exposure_recovery.h \
           $$PWD/image/image_frame.h \
           $$PWD/image/frame_receiver.h \
           $$PWD/image/frame_storage.h

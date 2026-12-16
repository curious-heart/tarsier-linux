# 只依赖 Qt Core。调用方提供设备状态与事件，负责计时、持久化和恢复核对。
SOURCES += $$PWD/exposure_coordinator.cpp
HEADERS += $$PWD/exposure_coordinator.h $$PWD/../connection_state.h

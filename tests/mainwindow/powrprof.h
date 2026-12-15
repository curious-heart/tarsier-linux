#pragma once
#include <QtGlobal>
inline bool SetSuspendState(bool, bool, bool)
{
    qFatal("离线测试不允许调用电源管理");
}

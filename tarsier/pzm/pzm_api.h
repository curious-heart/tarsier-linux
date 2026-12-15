#pragma once

#include <QLibrary>
#include "NetCom.h"

// 仅列出业务实际调用的接口，声明与解析共用同一清单。
#define PZM_REQUIRED_API(X)  \
    X(COM_AedAcq) \
    X(COM_Close) \
    X(COM_DownLoadFPZMTpl) \
    X(COM_GetCalibMode) \
    X(COM_GetFPCurStatus) \
    X(COM_GetFPStatus) \
    X(COM_GetFPStatusP) \
    X(COM_GetFPsn) \
    X(COM_GetFPsnEx) \
    X(COM_GetImage) \
    X(COM_GetImageMode) \
    X(COM_ImgPathSet) \
    X(COM_Init) \
    X(COM_List) \
    X(COM_LogPathSet) \
    X(COM_Open) \
    X(COM_RegisterEvCallBack) \
    X(COM_SetAllTpl) \
    X(COM_SetCalibMode) \
    X(COM_SetCfgFilePath) \
    X(COM_Stop) \
    X(COM_TplPathSet) \
    X(COM_Uninit)

struct PzmApi
{
#define PZM_DECLARE(name) decltype(&name) fn_##name = nullptr;
    PZM_REQUIRED_API(PZM_DECLARE)
#undef PZM_DECLARE

    bool resolve(QLibrary &library, QString &error)
    {
        error.clear();
        PzmApi resolved;
#define PZM_RESOLVE(name) \
        resolved.fn_##name = reinterpret_cast<decltype(&name)>(library.resolve(#name)); \
        if (!resolved.fn_##name) { \
            error = QStringLiteral("PZM: Missing %1 in %2: %3") \
                        .arg(QStringLiteral(#name), library.fileName(), library.errorString()); \
            return false; \
        }
        PZM_REQUIRED_API(PZM_RESOLVE)
#undef PZM_RESOLVE
        *this = resolved;
        return true;
    }
};

#undef PZM_REQUIRED_API

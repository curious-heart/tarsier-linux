#include "mock.h"
#include <cstring>

static Mock &state = *mockState();

BOOL COM_RegisterEvCallBack(CHAR event, FP_EVENT_CALLBACK callback)
{
    state.cb[UCHAR(event)] = callback;
    return !state.failRegister || event != EVENT_LINKDOWN;
}
BOOL COM_SetCfgFilePath(CHAR *) { return !state.failConfig; }
BOOL COM_LogPathSet(CHAR *) { return TRUE; }
BOOL COM_TplPathSet(CHAR *) { return TRUE; }
BOOL COM_ImgPathSet(CHAR *) { return TRUE; }
BOOL COM_Init() { ++state.init; return !state.failInit; }
BOOL COM_Open(CHAR *)
{
    ++state.open;
    state.cb[EVENT_LINKUP](0);
    return !state.failOpen;
}
BOOL COM_Close()
{
    ++state.close;
    state.duringClose = state.cb[EVENT_LINKDOWN](0);
    return !state.failClose;
}
BOOL COM_Uninit()
{
    ++state.uninit;
    state.wrongOrder = !state.failOpen && state.close != state.open;
    state.duringUninit = state.cb[EVENT_LINKUP](0);
    return !state.failUninit;
}
BOOL COM_GetFPsn(CHAR *sn) { std::strcpy(sn, "SIM"); return TRUE; }
BOOL COM_GetFPsnEx(INT8, CHAR *sn) { return COM_GetFPsn(sn); }
CHAR COM_GetCalibMode() { return 0; }
BOOL COM_SetCalibMode(CHAR) { return TRUE; }
BOOL COM_DownLoadFPZMTpl(UCHAR, CHAR *) { return TRUE; }
BOOL COM_SetAllTpl() { return TRUE; }
CHAR COM_GetFPCurStatus() { return state.status; }
BOOL COM_GetFPStatus(TFPStat *) { return TRUE; }
BOOL COM_GetFPStatusP(TFPStatex *s) { s->tBatInfo1Ex.full = 100; return TRUE; }
BOOL COM_AedAcq() { return TRUE; }
BOOL COM_GetImageMode(TImageMode *mode) { *mode = state.mode; return !state.failMode; }
BOOL COM_GetImage(CHAR *pixels)
{
    ++state.images;
    if (state.failImage)
        return FALSE;
    std::memset(pixels, 42, int(state.mode.usCol) * state.mode.usRow * (state.mode.usPix / 8));
    return TRUE;
}
BOOL COM_Stop() { ++state.stops; return TRUE; }

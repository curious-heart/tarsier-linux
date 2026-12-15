#pragma once
#include "NetCom.h"

struct Mock
{
    FP_EVENT_CALLBACK cb[128] = {};
    CHAR status = STATUS_IDLE;
    TImageMode mode = {4, 8, 16, 0};
    bool failRegister = false, failConfig = false, failInit = false, failOpen = false;
    bool failClose = false, failUninit = false, failImage = false, failMode = false;
    int init = 0, open = 0, close = 0, uninit = 0, images = 0, stops = 0;
    bool duringClose = false, duringUninit = false, wrongOrder = false;
};

extern "C" Mock *mockState();

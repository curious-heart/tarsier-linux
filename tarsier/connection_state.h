#pragma once

// 下位机与探测器共用的连接状态，保留原信号数值。
enum Enm_Connect_State
{
    Connected = 0,
    Connecting = 1,
    Disconnected = 2,
    Disconnecting = 3,
    ConnectError = 4,
};

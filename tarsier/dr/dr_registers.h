#pragma once

/**
 * @file dr_registers.h
 * @brief DR 下位机保持寄存器，使用 Qt Modbus 的零基地址。
 *
 * 数值沿用原工程，地址 17 未使用。名称和用途来自现有代码，
 * 未使用的字段不推断读写权限。5～7 用于参数设置及恢复时的连续回读。
 */
enum Enm_Controller_Address
{
    HSV = 0,                    // 软硬件版本
    OTA = 1,                    // OTA 升级
    BaudRate = 2,               // 波特率
    ServerAddress = 3,          // 设备地址
    State = 4,                  // 读设备状态
    VoltSet = 5,                // 管电压设定值，kV
    FilamentSet = 6,            // 电流设定原值，单位及倍率待协议确认
    ExposureTime = 7,           // 时间设定值，ms
    Voltmeter = 8,              // 管电压读数
    Ammeter = 9,                // 电流读数，单位及倍率待协议确认
    RangeIndicationStatus = 10, // 读范围指示状态
    ExposureStatus = 11,        // 读操作状态，0 为空闲
    RangeIndicationStart = 12,  // 范围指示控制
    ExposureStart = 13,         // 操作请求
    BatteryLevel = 14,          // 电量百分比
    BatteryVoltmeter = 15,      // 电池电压
    OilBoxTemperature = 16,     // 油盒温度，编码待协议确认
    Fixpos = 18,                // 保留原名称，含义待确认
    Fixval = 19,                // 保留原名称，含义待确认
    Workstatus = 20,            // 工作状态
    exposureCount = 21,         // 曝光次数
};

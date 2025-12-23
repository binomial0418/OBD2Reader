#ifndef OBD_TYPES_H
#define OBD_TYPES_H

#include <Arduino.h>

// 車輛數據結構
struct VehicleData
{
    // Standard
    int rpm = 0;
    int speed = 0;
    int coolant = 0;
    float voltage = 0.0;
    float maf = 0.0;

    // Enhanced
    float fuel_level = 0.0;
    uint32_t odometer = 0;

    // Doors (0: Closed, 1: Open)
    uint8_t door_fl = 0;
    uint8_t door_fr = 0;
    uint8_t door_rl = 0;
    uint8_t door_rr = 0;
    uint8_t door_trunk = 0;

    // TPMS (psi / C)
    float tpms_press_fl = 0.0;
    float tpms_press_fr = 0.0;
    float tpms_press_rl = 0.0;
    float tpms_press_rr = 0.0;
    int tpms_temp_fl = 0;
    int tpms_temp_fr = 0;
    int tpms_temp_rl = 0;
    int tpms_temp_rr = 0;
};

// PID 定義結構
struct PID_Config
{
    uint32_t header;
    uint8_t mode;
    uint16_t pid;      // 支援 1 byte (Mode 1) 或 2 bytes (Mode 22)
    bool isStandard;   // true: Mode 1, false: Mode 22
    uint32_t interval; // 更新頻率 ms
    unsigned long lastRequest;
};

#endif

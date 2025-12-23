#ifndef OBD_PARSER_H
#define OBD_PARSER_H

#include "obd_types.h"

// 解析邏輯 (依據 Buffer A=buffer[0], B=buffer[1]...)
void parseOBDResponse(const PID_Config &p, const uint8_t *buffer, int bufferIdx, VehicleData &vData)
{
    if (p.isStandard)
    {
        if (p.pid == 0x0C)
            vData.rpm = ((buffer[0] * 256) + buffer[1]) / 4;
        else if (p.pid == 0x0D)
            vData.speed = buffer[0];
        else if (p.pid == 0x05)
            vData.coolant = buffer[0] - 40;
        else if (p.pid == 0x42)
            vData.voltage = ((buffer[0] * 256) + buffer[1]) / 1000.0;
        else if (p.pid == 0x10)
            vData.maf = ((buffer[0] * 256) + buffer[1]) / 100.0;
    }
    else
    {
        // Mode 22 Handling
        // buffer index mapping: A=0, B=1, E=4, G=6, H=7, I=8...

        if (p.pid == 0xB002)
        { // Fuel & Odometer (0x7C6)
            // Fuel: E (index 4)
            if (bufferIdx > 4)
                vData.fuel_level = buffer[4]; // Simplified formula
            // Odometer: G,H,I (index 6,7,8)
            if (bufferIdx > 8)
                vData.odometer = (buffer[6] << 16) + (buffer[7] << 8) + buffer[8];
        }
        else if (p.pid == 0xBC03)
        { // Doors Open (0x770)
            // Door_FL_Open: E&32 (index 4)
            if (bufferIdx > 4)
            {
                uint8_t E = buffer[4];
                vData.door_fl = ((E & 32) > 5) ? 1 : 0;
                vData.door_fr = ((E & 16) > 4) ? 1 : 0;
                vData.door_rl = (E & 1) ? 1 : 0;
                vData.door_rr = ((E & 4) > 2) ? 1 : 0;
                vData.door_trunk = ((E & 128) > 7) ? 1 : 0;
            }
        }
        else if (p.pid == 0xC00B)
        { // TPMS (0x7A0)
            // TPMS Press: E, J, T, O -> index 4, 9, 19, 14 (approx based on alpha order A-Z mapping)
            // Mapping: A=0, E=4, F=5, J=9, K=10, O=14, P=15, T=19, U=20
            if (bufferIdx > 20)
            {
                vData.tpms_press_fl = buffer[4] / 5.0;  // E
                vData.tpms_temp_fl = buffer[5] - 50;    // F
                vData.tpms_press_fr = buffer[9] / 5.0;  // J
                vData.tpms_temp_fr = buffer[10] - 50;   // K
                vData.tpms_press_rr = buffer[14] / 5.0; // O
                vData.tpms_temp_rr = buffer[15] - 50;   // P
                vData.tpms_press_rl = buffer[19] / 5.0; // T
                vData.tpms_temp_rl = buffer[20] - 50;   // U
            }
        }
    }
}

#endif

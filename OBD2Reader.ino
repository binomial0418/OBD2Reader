#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include "driver/twai.h"
#include "config.h"
#include "dashboard.h"
#include "obd_types.h"
#include "obd_parser.h"

// ==========================================
// 1. 硬體與網路設定 (Configuration)
// ==========================================

// CAN 接腳定義
#define CAN_TX_PIN GPIO_NUM_21
#define CAN_RX_PIN GPIO_NUM_22

// ==========================================
// 2. 資料結構定義 (Data Structures)
// ==========================================

VehicleData vData;
VehicleData lastDoorState; // 用於比對車門狀態異動

// PID 清單 (根據規格書 4.1)
PID_Config pidList[] = {
    // Standard Mode 01
    {0x7DF, 0x01, 0x0C, true, 200, 0},  // RPM
    {0x7DF, 0x01, 0x0D, true, 200, 0},  // Speed
    {0x7DF, 0x01, 0x05, true, 5000, 0}, // Coolant
    {0x7DF, 0x01, 0x42, true, 5000, 0}, // Voltage
    {0x7DF, 0x01, 0x10, true, 1000, 0}, // MAF

    // Enhanced Mode 22 - Cluster (0x7C6)
    {0x7C6, 0x22, 0xB002, false, 60000, 0}, // Fuel & Odometer (同一 PID 不同 Byte)

    // Enhanced Mode 22 - Body (0x770) - Doors
    {0x770, 0x22, 0xBC03, false, 2000, 0}, // Doors Open Status

    // Enhanced Mode 22 - TPMS (0x7A0)
    {0x7A0, 0x22, 0xC00B, false, 60000, 0}, // TPMS All Data
};

const int PID_COUNT = sizeof(pidList) / sizeof(PID_Config);
int currentPidIndex = 0;

// ==========================================
// 3. 全域變數與物件
// ==========================================
WebServer server(80);
WiFiClient espClient;
PubSubClient client(espClient);

bool canDriverInstalled = false;
bool canSpeedDetected = false;
unsigned long lastMqttPeriodic = 0;

// ==========================================
// 4. TWAI (CAN) 核心函式
// ==========================================

// 初始化 CAN 驅動
bool setupTWAI(twai_timing_config_t t_config, twai_mode_t mode)
{
    if (canDriverInstalled)
    {
        twai_stop();
        twai_driver_uninstall();
        canDriverInstalled = false;
    }

    twai_general_config_t g_config = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX_PIN, CAN_RX_PIN, mode);
    twai_filter_config_t f_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    if (twai_driver_install(&g_config, &t_config, &f_config) == ESP_OK)
    {
        if (twai_start() == ESP_OK)
        {
            canDriverInstalled = true;
            return true;
        }
    }
    return false;
}

// 自動偵測速率
void detectCANBus()
{
    Serial.println("Starting CAN Auto-Detect...");

    // Step 1: 500kbps @ Listen Only
    Serial.println("Try 500kbps...");
    if (setupTWAI(TWAI_TIMING_CONFIG_500KBITS(), TWAI_MODE_LISTEN_ONLY))
    {
        unsigned long t = millis();
        while (millis() - t < 800)
        {
            twai_message_t msg;
            if (twai_receive(&msg, pdMS_TO_TICKS(10)) == ESP_OK)
            {
                Serial.println("Detected 500kbps!");
                // Re-init as Normal Mode
                setupTWAI(TWAI_TIMING_CONFIG_500KBITS(), TWAI_MODE_NORMAL);
                canSpeedDetected = true;
                return;
            }
        }
    }

    // Step 2: 250kbps @ Listen Only
    Serial.println("Try 250kbps...");
    if (setupTWAI(TWAI_TIMING_CONFIG_250KBITS(), TWAI_MODE_LISTEN_ONLY))
    {
        unsigned long t = millis();
        while (millis() - t < 800)
        {
            twai_message_t msg;
            if (twai_receive(&msg, pdMS_TO_TICKS(10)) == ESP_OK)
            {
                Serial.println("Detected 250kbps!");
                // Re-init as Normal Mode
                setupTWAI(TWAI_TIMING_CONFIG_250KBITS(), TWAI_MODE_NORMAL);
                canSpeedDetected = true;
                return;
            }
        }
    }

    Serial.println("CAN Detection Failed. Retrying...");
    delay(1000);
}

// 發送標準請求
void sendRequest(PID_Config &p)
{
    // Safety Guardrail: Whitelist check
    if (p.header != 0x7DF && p.header != 0x7C6 && p.header != 0x770 && p.header != 0x7A0)
    {
        return;
    }

    twai_message_t msg;
    msg.identifier = p.header;
    msg.extd = 0;
    msg.data_length_code = 8;

    // Fill with padding
    for (int i = 0; i < 8; i++)
        msg.data[i] = 0x00;

    if (p.isStandard)
    {
        msg.data[0] = 0x02; // Len
        msg.data[1] = 0x01; // Mode 01
        msg.data[2] = (uint8_t)p.pid;
    }
    else
    {
        msg.data[0] = 0x03;                    // Len
        msg.data[1] = 0x22;                    // Mode 22
        msg.data[2] = (uint8_t)(p.pid >> 8);   // High Byte
        msg.data[3] = (uint8_t)(p.pid & 0xFF); // Low Byte
    }

    twai_transmit(&msg, pdMS_TO_TICKS(10));
}

// ISO-TP 接收與組包
// 回傳: true 若成功接收並解析
bool receiveAndParse(PID_Config &p)
{
    twai_message_t msg;
    uint8_t buffer[64]; // 足夠容納目前所需的 PID 數據
    int bufferIdx = 0;
    int expectedLen = 0;

    unsigned long start = millis();

    // 1. 等待第一幀或單幀 (Timeout 50ms)
    while (millis() - start < 50)
    {
        if (twai_receive(&msg, pdMS_TO_TICKS(10)) == ESP_OK)
        {
            // Filter: ID check (Response ID typically Request ID + 8)
            if (msg.identifier < 0x7E8 || msg.identifier > 0x7EF)
                continue;

            uint8_t pci = (msg.data[0] & 0xF0) >> 4;

            if (pci == 0x0)
            { // Single Frame
                // Check Mode & PID
                int offset = 0;
                if (p.isStandard)
                {
                    if (msg.data[1] != 0x41 || msg.data[2] != p.pid)
                        continue;
                    offset = 3;
                }
                else
                {
                    if (msg.data[1] != 0x62 || msg.data[2] != (p.pid >> 8) || msg.data[3] != (p.pid & 0xFF))
                        continue;
                    offset = 4;
                }

                // Copy data
                int len = msg.data[0] & 0x0F;
                for (int i = offset; i <= len; i++)
                {
                    buffer[bufferIdx++] = msg.data[i];
                }
                break; // 成功
            }
            else if (pci == 0x1)
            { // First Frame (Multi-frame)
                expectedLen = ((msg.data[0] & 0x0F) << 8) | msg.data[1];

                // 複製 FF 中的數據
                // FF: [1n nn len 62 PID_H PID_L A B]
                int offset = 0;
                if (!p.isStandard)
                { // 只處理 Mode 22 的多幀
                    if (msg.data[2] != 0x62 || msg.data[3] != (p.pid >> 8) || msg.data[4] != (p.pid & 0xFF))
                        continue;
                    offset = 5;
                }

                for (int i = offset; i < 8; i++)
                {
                    buffer[bufferIdx++] = msg.data[i];
                }

                // 發送 Flow Control
                twai_message_t fc;
                fc.identifier = p.header; // Send back to ECU
                fc.extd = 0;
                fc.data_length_code = 8;
                fc.data[0] = 0x30; // Flow Control, CTS
                fc.data[1] = 0x00; // Block Size
                fc.data[2] = 0x00; // STmin
                for (int i = 3; i < 8; i++)
                    fc.data[i] = 0;
                twai_transmit(&fc, pdMS_TO_TICKS(10));

                // 接收 Consecutive Frames
                int framesRequired = (expectedLen - (8 - offset) + 6) / 7;
                int frameCount = 0;
                unsigned long cfStart = millis();

                while (frameCount < framesRequired && (millis() - cfStart < 100))
                {
                    if (twai_receive(&msg, pdMS_TO_TICKS(10)) == ESP_OK)
                    {
                        if ((msg.data[0] & 0xF0) >> 4 == 0x2)
                        { // CF
                            for (int i = 1; i < 8 && bufferIdx < sizeof(buffer); i++)
                            {
                                buffer[bufferIdx++] = msg.data[i];
                            }
                            frameCount++;
                        }
                    }
                }
                break; // 接收完成
            }
        }
    }

    if (bufferIdx == 0)
        return false;

    // 解析數據
    parseOBDResponse(p, buffer, bufferIdx, vData);

    return true;
}

// ==========================================
// 5. Network & Web Task
// ==========================================

void setupWiFi()
{
    WiFi.mode(WIFI_AP_STA);

    // AP Init
    WiFi.softAP(ap_ssid, ap_password);
    IPAddress myIP = WiFi.softAPIP();
    Serial.print("AP IP: ");
    Serial.println(myIP);

    // STA Init (Async)
    WiFi.begin(wifi_ssid, wifi_password);

    // Web Routes
    server.on("/", []()
              { server.send_P(200, "text/html", index_html); });

    server.on("/data", []()
              {
        String json = "{";
        json += "\"rpm\":" + String(vData.rpm) + ",";
        json += "\"speed\":" + String(vData.speed) + ",";
        json += "\"fuel_level\":" + String(vData.fuel_level) + ",";
        json += "\"odometer\":" + String(vData.odometer) + ",";
        json += "\"doors\":{";
        json += "\"fl_open\":" + String(vData.door_fl) + ",";
        json += "\"fr_open\":" + String(vData.door_fr) + ",";
        json += "\"rl_open\":" + String(vData.door_rl) + ",";
        json += "\"rr_open\":" + String(vData.door_rr) + ",";
        json += "\"trunk\":" + String(vData.door_trunk) + "},";
        json += "\"tpms\":{";
        json += "\"fl\":" + String(vData.tpms_press_fl) + ",";
        json += "\"fr\":" + String(vData.tpms_press_fr) + ",";
        json += "\"rl\":" + String(vData.tpms_press_rl) + ",";
        json += "\"rr\":" + String(vData.tpms_press_rr) + "}";
        json += "}";
        server.send(200, "application/json", json); });

    server.begin();
}

void reconnectMQTT()
{
    if (!client.connected())
    {
        if (client.connect("ESP32_OBD_Client", mqtt_user, mqtt_pass))
        {
            Serial.println("MQTT Connected");
        }
    }
}

// ==========================================
// 6. Main Setup & Loop
// ==========================================

void setup()
{
    Serial.begin(115200);

    // Init Network
    setupWiFi();
    client.setServer(mqtt_server, mqtt_port);

    // Init CAN
    detectCANBus();
}

void loop()
{
    unsigned long currentMillis = millis();

    // Task A: Web Server
    server.handleClient();

    // Task B: CAN Polling (Round Robin)
    if (canSpeedDetected)
    {
        PID_Config &p = pidList[currentPidIndex];

        if (currentMillis - p.lastRequest >= p.interval)
        {
            sendRequest(p);
            if (receiveAndParse(p))
            {
                // Serial.printf("PID %X updated\n", p.pid);
            }
            p.lastRequest = currentMillis;

            // Next PID
            currentPidIndex++;
            if (currentPidIndex >= PID_COUNT)
                currentPidIndex = 0;
        }
    }
    else
    {
        // Retry detection if lost? (Optional)
    }

    // Task C: MQTT
    if (WiFi.status() == WL_CONNECTED)
    {
        if (!client.connected())
        {
            reconnectMQTT(); // Non-blocking check recommended in real app
        }
        client.loop();

        // 1. Periodic Report (60s) - Format A
        if (currentMillis - lastMqttPeriodic > 60000)
        {
            String json = "{\"_type\":\"location\",\"tid\":\"obd\",";
            json += "\"fuel\":" + String(vData.fuel_level) + ",";
            json += "\"mileage\":" + String(vData.odometer) + ",";
            json += "\"avg_fuel\":18,"; // Placeholder/Calculated
            json += "\"tires\":{";
            json += "\"fl\":" + String(vData.tpms_press_fl) + ",";
            json += "\"fr\":" + String(vData.tpms_press_fr) + ",";
            json += "\"rl\":" + String(vData.tpms_press_rl) + ",";
            json += "\"rr\":" + String(vData.tpms_press_rr) + "}}";

            client.publish(mqtt_topic_status, json.c_str());
            lastMqttPeriodic = currentMillis;
        }

        // 2. Event Report (Door Change) - Format B
        bool doorChanged = false;
        if (vData.door_fl != lastDoorState.door_fl ||
            vData.door_fr != lastDoorState.door_fr ||
            vData.door_rl != lastDoorState.door_rl ||
            vData.door_rr != lastDoorState.door_rr ||
            vData.door_trunk != lastDoorState.door_trunk)
        {
            doorChanged = true;
        }

        if (doorChanged)
        {
            String json = "{\"_type\":\"location\",\"tid\":\"obd\",";
            json += "\"Door_FL_Open\":" + String(vData.door_fl) + ",";
            json += "\"Door_FR_Open\":" + String(vData.door_fr) + ",";
            json += "\"Door_RL_Open\":" + String(vData.door_rl) + ",";
            json += "\"Door_RR_Open\":" + String(vData.door_rr) + ",";
            json += "\"Door_Trunk_Open\":" + String(vData.door_trunk) + "}";

            client.publish(mqtt_topic_status, json.c_str());

            // Update Cache
            lastDoorState = vData;
        }
    }
}
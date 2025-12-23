#ifndef CONFIG_H
#define CONFIG_H

// Wi-Fi 設定 (STA 模式 - 連接外部熱點)
const char *wifi_ssid = "YOUR_WIFI_SSID";
const char *wifi_password = "YOUR_WIFI_PASSWORD";

// Wi-Fi 設定 (AP 模式 - 本機熱點)
const char *ap_ssid = "ESP32_OBD_Gateway";
const char *ap_password = "password1234";

// MQTT Broker 設定
const char *mqtt_server = "broker.hivemq.com"; // 範例 Broker
const int mqtt_port = 1883;
const char *mqtt_user = "";
const char *mqtt_pass = "";
const char *mqtt_topic_status = "car/obd/status";

#endif // CONFIG_H

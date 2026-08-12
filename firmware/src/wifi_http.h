#pragma once
#include <Arduino.h>
#include "sensors.h"

// Kết nối WiFi, chờ tối đa timeout_ms ms
// Trả về true nếu kết nối thành công
bool wifi_connect(const char* ssid, const char* password, uint32_t timeout_ms = 15000);

// Gửi JSON lên server qua HTTP POST
// Trả về HTTP status code, -1 nếu lỗi kết nối
int send_reading(const char* server_url, const char* device_id, const SensorReading &r);

#include "wifi_http.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

bool wifi_connect(const char* ssid, const char* password, uint32_t timeout_ms) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid, password);
    Serial.printf("[WiFi] Kết nối %s", ssid);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > timeout_ms) {
            Serial.println("\n[WiFi] Timeout!");
            return false;
        }
        delay(500);
        Serial.print(".");
    }
    Serial.printf("\n[WiFi] OK — IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
}

int send_reading(const char* server_url, const char* device_id, const SensorReading &r) {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[HTTP] Mất WiFi — bỏ qua lần gửi này");
        return -1;
    }

    // Làm tròn để giảm kích thước payload
    StaticJsonDocument<512> doc;
    doc["device_id"]     = device_id;
    doc["aqi"]           = r.aqi;
    doc["co2_ppm"]       = round(r.co2_ppm     * 10.0f)   / 10.0f;
    doc["nh3_ppm"]       = round(r.nh3_ppm     * 100.0f)  / 100.0f;
    doc["benzene_ppm"]   = round(r.benzene_ppm * 1000.0f) / 1000.0f;
    doc["co_ppm"]        = round(r.co_ppm      * 100.0f)  / 100.0f;
    doc["pm1_ugm3"]      = round(r.pm1_ugm3    * 10.0f)   / 10.0f;
    doc["pm25_ugm3"]     = round(r.pm25_ugm3   * 10.0f)   / 10.0f;
    doc["pm10_ugm3"]     = round(r.pm10_ugm3   * 10.0f)   / 10.0f;
    doc["temperature_c"] = round(r.temperature_c * 10.0f) / 10.0f;
    doc["humidity_pct"]  = round(r.humidity_pct  * 10.0f) / 10.0f;
    doc["pressure_hpa"]  = round(r.pressure_hpa  * 10.0f) / 10.0f;

    String body;
    serializeJson(doc, body);

    HTTPClient http;
    http.begin(server_url);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(5000);  // 5s — không chờ lâu hơn để không block loop()

    int code = http.POST(body);

    if (code == 200) {
        Serial.printf("[HTTP] OK — AQI=%d PM2.5=%.1f\n", r.aqi, r.pm25_ugm3);
    } else if (code < 0) {
        Serial.printf("[HTTP] Lỗi kết nối: %s\n", http.errorToString(code).c_str());
    } else {
        Serial.printf("[HTTP] Server trả lỗi: %d\n", code);
    }

    http.end();
    return code;
}

#include <Arduino.h>
#include "sensors.h"
#include "aqi_calculator.h"
#include "wifi_http.h"

// ═══════════════════════════════════════════════════════════════════
//  CẤU HÌNH — Thay đổi trước khi nạp firmware lên thiết bị
// ═══════════════════════════════════════════════════════════════════
static const char* WIFI_SSID     = "YOUR_WIFI_SSID";
static const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
static const char* SERVER_URL    = "http://YOUR_VPS_IP:3000/api/reading";
static const char* DEVICE_ID     = "SA-001";

// ── Pin LED RGB (common cathode: HIGH = bật) ───────────────────────
#define LED_R    4
#define LED_G    5
#define LED_B    6
#define BUZZER   7

// ── Khoảng thời gian đọc ──────────────────────────────────────────
#define FAST_INTERVAL_MS   10000UL   // BME280 + PMS5003: 10 giây
#define SLOW_INTERVAL_MS   30000UL   // MQ-135 + MQ-7:   30 giây
#define SEND_INTERVAL_MS   60000UL   // Gửi lên server:  60 giây

// ── Trạng thái toàn cục ───────────────────────────────────────────
static SampleBuffer  buf       = {};
static unsigned long last_fast = 0;
static unsigned long last_slow = 0;
static unsigned long last_send = 0;

// ═══════════════════════════════════════════════════════════════════
//  HÀM TIỆN ÍCH
// ═══════════════════════════════════════════════════════════════════

static void update_led_buzzer(int aqi) {
    bool r, g, b;
    aqi_to_rgb(aqi, r, g, b);
    digitalWrite(LED_R, r ? HIGH : LOW);
    digitalWrite(LED_G, g ? HIGH : LOW);
    digitalWrite(LED_B, b ? HIGH : LOW);

    if (aqi > 150) {
        tone(BUZZER, 1000, 3000);  // 1kHz trong 3 giây
    } else {
        noTone(BUZZER);
    }
}

static void print_reading(const SensorReading &r) {
    Serial.println("─────────────────────────────────────");
    Serial.printf("AQI:    %d  [%s]\n", r.aqi, aqi_level_str(r.aqi));
    Serial.printf("PM2.5:  %.1f µg/m³\n", r.pm25_ugm3);
    Serial.printf("PM10:   %.1f µg/m³\n", r.pm10_ugm3);
    Serial.printf("CO₂:   %.0f ppm\n",   r.co2_ppm);
    Serial.printf("CO:     %.1f ppm\n",   r.co_ppm);
    Serial.printf("NH₃:   %.1f ppm\n",   r.nh3_ppm);
    Serial.printf("Temp:   %.1f °C\n",   r.temperature_c);
    Serial.printf("Hum:    %.1f %%\n",   r.humidity_pct);
    Serial.printf("Press:  %.1f hPa\n",  r.pressure_hpa);
    Serial.println("─────────────────────────────────────");
}

// ═══════════════════════════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════════════════════════
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n[SmartAir] Khởi động...");

    // LED + Buzzer
    pinMode(LED_R,  OUTPUT); pinMode(LED_G,  OUTPUT);
    pinMode(LED_B,  OUTPUT); pinMode(BUZZER, OUTPUT);
    digitalWrite(LED_R, LOW); digitalWrite(LED_G, LOW);
    digitalWrite(LED_B, LOW); digitalWrite(BUZZER, LOW);

    // Cảm biến
    sensors_init();

    // WiFi (không dừng hệ thống nếu thất bại — vẫn đọc cảm biến)
    wifi_connect(WIFI_SSID, WIFI_PASSWORD, 15000);

    Serial.println("[SmartAir] Setup xong — bắt đầu thu thập dữ liệu");
}

// ═══════════════════════════════════════════════════════════════════
//  LOOP
// ═══════════════════════════════════════════════════════════════════
void loop() {
    unsigned long now = millis();

    // ── Đọc BME280 + PMS5003 mỗi 10 giây ────────────────────────
    if (now - last_fast >= FAST_INTERVAL_MS) {
        read_fast_sensors(buf);
        last_fast = now;
    }

    // ── Đọc MQ-135 + MQ-7 mỗi 30 giây ───────────────────────────
    if (now - last_slow >= SLOW_INTERVAL_MS) {
        read_slow_sensors(buf);
        last_slow = now;
    }

    // ── Sau 60 giây: tính trung bình → LED → gửi server ──────────
    if (now - last_send >= SEND_INTERVAL_MS) {
        SensorReading r = average_buffer(buf);

        if (!r.valid) {
            Serial.println("[Main] Buffer chưa đủ mẫu — bỏ qua chu kỳ này");
            last_send = now;
            return;
        }

        // Tính AQI và cập nhật LED + Buzzer (không cần internet)
        r.aqi = calculate_aqi(r.pm25_ugm3, r.co_ppm);
        update_led_buzzer(r.aqi);

        // In dữ liệu ra Serial Monitor
        print_reading(r);

        // Gửi lên server
        send_reading(SERVER_URL, DEVICE_ID, r);

        last_send = now;
    }

    // ── Tự reconnect WiFi nếu mất kết nối ────────────────────────
    if (WiFi.status() != WL_CONNECTED) {
        static unsigned long last_reconnect = 0;
        if (now - last_reconnect > 30000UL) {  // Thử lại mỗi 30s
            Serial.println("[WiFi] Đang reconnect...");
            WiFi.reconnect();
            last_reconnect = now;
        }
    }
}

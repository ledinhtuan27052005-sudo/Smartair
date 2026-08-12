#include "sensors.h"
#include <Wire.h>
#include <Adafruit_BME280.h>
#include <PMS.h>

// ── Pin assignment ────────────────────────────────────────────────
#define MQ135_PIN    34
#define MQ7_PIN      35
#define PMS_RX_PIN   16
#define PMS_TX_PIN   17
#define BME_SDA      21
#define BME_SCL      22

// ── Hằng số calibration MQ ────────────────────────────────────────
// R0 = điện trở cảm biến đo được trong không khí sạch (kΩ)
// → Phải đo thực tế sau 24h warm-up (xem hướng dẫn calibration)
#define MQ135_R0    10.0f
#define MQ7_R0      27.0f
#define RL_KOHM     10.0f   // Điện trở tải trên mạch

static Adafruit_BME280 bme;
static HardwareSerial  pmsSerial(1);
static PMS             pms(pmsSerial);
static PMS::DATA       pmsData;

// Chuyển giá trị ADC (0–4095) → điện trở cảm biến Rs (kΩ)
static float adc_to_rs(int raw) {
    float volt = raw * 3.3f / 4095.0f;
    if (volt < 0.01f) return 999.0f;  // Tránh chia 0
    return RL_KOHM * (3.3f - volt) / volt;
}

void sensors_init() {
    Wire.begin(BME_SDA, BME_SCL);

    if (!bme.begin(0x76)) {
        Serial.println("[BME280] WARN: Không tìm thấy sensor tại 0x76, thử 0x77...");
        if (!bme.begin(0x77)) {
            Serial.println("[BME280] ERROR: Không kết nối được!");
        }
    } else {
        Serial.println("[BME280] OK");
    }

    pmsSerial.begin(9600, SERIAL_8N1, PMS_RX_PIN, PMS_TX_PIN);
    pms.passiveMode();  // Chỉ đọc khi được yêu cầu (tiết kiệm điện)
    delay(100);
    Serial.println("[PMS5003] OK");

    // MQ sensors cần thời gian warm-up (~20s sau khi cấp điện)
    Serial.println("[MQ] Đang warm-up...");
}

void read_fast_sensors(SampleBuffer &buf) {
    if (buf.fast_count >= 6) return;
    int i = buf.fast_count;

    // BME280
    buf.temp[i]  = bme.readTemperature();
    buf.hum[i]   = bme.readHumidity();
    buf.press[i] = bme.readPressure() / 100.0f;  // Pa → hPa

    // PMS5003 (passive mode: yêu cầu đọc, chờ tối đa 1.5s)
    pms.requestRead();
    if (pms.readUntil(pmsData, 1500)) {
        buf.pm1[i]  = pmsData.PM_AE_UG_1_0;
        buf.pm25[i] = pmsData.PM_AE_UG_2_5;
        buf.pm10[i] = pmsData.PM_AE_UG_10_0;
    } else if (i > 0) {
        // PMS5003 không phản hồi → giữ mẫu trước để không bị null
        buf.pm1[i]  = buf.pm1[i - 1];
        buf.pm25[i] = buf.pm25[i - 1];
        buf.pm10[i] = buf.pm10[i - 1];
        Serial.println("[PMS5003] WARN: Timeout, dùng mẫu trước");
    }

    buf.fast_count++;
}

void read_slow_sensors(SampleBuffer &buf) {
    if (buf.slow_count >= 2) return;
    int i = buf.slow_count;

    float rs135    = adc_to_rs(analogRead(MQ135_PIN));
    float rs7      = adc_to_rs(analogRead(MQ7_PIN));
    float ratio135 = rs135 / MQ135_R0;
    float ratio7   = rs7   / MQ7_R0;

    // Công thức power law từ datasheet MQ
    // QUAN TRỌNG: Cần hiệu chỉnh hệ số với thiết bị chuẩn thực tế
    buf.co2[i]     = 116.6f   * powf(ratio135, -2.769f);
    buf.nh3[i]     = 102.2f   * powf(ratio135, -2.473f);
    buf.benzene[i] = 0.00484f * powf(ratio135, -3.254f);
    buf.co[i]      = 26.717f  * powf(ratio7,   -1.179f);

    // Clamp giá trị âm (xảy ra khi chưa calibrate R0)
    if (buf.co2[i]     < 0) buf.co2[i]     = 0;
    if (buf.nh3[i]     < 0) buf.nh3[i]     = 0;
    if (buf.benzene[i] < 0) buf.benzene[i] = 0;
    if (buf.co[i]      < 0) buf.co[i]      = 0;

    buf.slow_count++;
}

SensorReading average_buffer(SampleBuffer &buf) {
    SensorReading r = {};
    r.valid = false;

    if (buf.fast_count == 0) return r;

    float fn = (float)buf.fast_count;
    for (int i = 0; i < buf.fast_count; i++) {
        r.temperature_c += buf.temp[i];
        r.humidity_pct  += buf.hum[i];
        r.pressure_hpa  += buf.press[i];
        r.pm1_ugm3      += buf.pm1[i];
        r.pm25_ugm3     += buf.pm25[i];
        r.pm10_ugm3     += buf.pm10[i];
    }
    r.temperature_c /= fn;
    r.humidity_pct  /= fn;
    r.pressure_hpa  /= fn;
    r.pm1_ugm3      /= fn;
    r.pm25_ugm3     /= fn;
    r.pm10_ugm3     /= fn;

    if (buf.slow_count > 0) {
        float sn = (float)buf.slow_count;
        for (int i = 0; i < buf.slow_count; i++) {
            r.co2_ppm     += buf.co2[i];
            r.nh3_ppm     += buf.nh3[i];
            r.benzene_ppm += buf.benzene[i];
            r.co_ppm      += buf.co[i];
        }
        r.co2_ppm     /= sn;
        r.nh3_ppm     /= sn;
        r.benzene_ppm /= sn;
        r.co_ppm      /= sn;
    }

    // Reset buffer cho chu kỳ 60 giây tiếp theo
    buf.fast_count = 0;
    buf.slow_count = 0;
    r.valid = true;
    return r;
}

#pragma once
#include <Arduino.h>

// Tính AQI từ PM2.5 và CO theo chuẩn US EPA
// Trả về giá trị lớn hơn giữa AQI_PM25 và AQI_CO
int calculate_aqi(float pm25_ugm3, float co_ppm);

// Trả về màu LED tương ứng với mức AQI
// r, g, b: 0 hoặc 1 (HIGH/LOW cho LED common cathode)
void aqi_to_rgb(int aqi, bool &r, bool &g, bool &b);

// Trả về chuỗi mô tả mức AQI (để in Serial)
const char* aqi_level_str(int aqi);

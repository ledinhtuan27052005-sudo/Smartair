#include "aqi_calculator.h"

// ── PM2.5 breakpoints (US EPA) ───────────────────────────────────
static const float PM_LO[]  = {0.0f,  12.1f,  35.5f,  55.5f,  150.5f, 250.5f};
static const float PM_HI[]  = {12.0f, 35.4f,  55.4f,  150.4f, 250.4f, 500.4f};
static const int   AQI_LO[] = {0,     51,     101,    151,    201,    301};
static const int   AQI_HI[] = {50,    100,    150,    200,    300,    500};
static const int   N_BREAKS = 6;

static int pm25_to_aqi(float pm25) {
    if (pm25 < 0.0f) return 0;
    for (int i = 0; i < N_BREAKS; i++) {
        if (pm25 <= PM_HI[i]) {
            return (int)(
                (float)(AQI_HI[i] - AQI_LO[i]) / (PM_HI[i] - PM_LO[i])
                * (pm25 - PM_LO[i]) + AQI_LO[i]
            );
        }
    }
    return 500;
}

// CO đơn giản: tuyến tính 0–35 ppm → AQI 0–400
static int co_to_aqi(float co_ppm) {
    if (co_ppm <= 0.0f) return 0;
    return (int)(co_ppm / 35.0f * 400.0f);
}

int calculate_aqi(float pm25_ugm3, float co_ppm) {
    return max(pm25_to_aqi(pm25_ugm3), co_to_aqi(co_ppm));
}

void aqi_to_rgb(int aqi, bool &r, bool &g, bool &b) {
    r = false; g = false; b = false;
    if      (aqi <= 50)  { g = true; }              // Xanh lá  — Tốt
    else if (aqi <= 100) { r = true; g = true; }     // Vàng     — Trung bình
    else if (aqi <= 150) { r = true; }               // Cam      — Không tốt
    else if (aqi <= 200) { r = true; }               // Đỏ       — Có hại
    else if (aqi <= 300) { r = true; b = true; }     // Tím      — Rất có hại
    else                 { r = true; g = true; b = true; } // Trắng — Nguy hiểm
}

const char* aqi_level_str(int aqi) {
    if (aqi <= 50)  return "TOT";
    if (aqi <= 100) return "TRUNG_BINH";
    if (aqi <= 150) return "KHONG_TOT";
    if (aqi <= 200) return "CO_HAI";
    if (aqi <= 300) return "RAT_CO_HAI";
    return "NGUY_HIEM";
}

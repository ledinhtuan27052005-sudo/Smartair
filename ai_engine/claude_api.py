"""
Tích hợp AI Engine qua OpenAI-compatible API (ckey.vn) cho 2 chức năng:
1. generate_summary()  — nhận xét + khuyến nghị cuối ngày
2. answer_chat()       — trả lời chatbox dựa trên dữ liệu thực
"""
import os
import json
import urllib.request
from dotenv import load_dotenv
from random_forest import AQI_LEVEL_VN

load_dotenv()


def _call_api(prompt: str, max_tokens: int = 400) -> str:
    """
    Gọi OpenAI-compatible API (ckey.vn) qua HTTP POST.
    """
    api_key = os.getenv("API_KEY")
    base_url = os.getenv("API_BASE_URL", "https://api.xah.io/v1").rstrip("/")
    model = os.getenv("MODEL_NAME", "claude-haiku-4.5")

    if not api_key:
        raise ValueError("API_KEY is not set in environment variables")

    url = f"{base_url}/chat/completions"
    payload = {
        "model": model,
        "messages": [{"role": "user", "content": prompt}],
        "max_tokens": max_tokens,
        "temperature": 0.3
    }
    headers = {
        "Authorization": f"Bearer {api_key}",
        "Content-Type": "application/json",
        "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
    }
    req = urllib.request.Request(
        url,
        data=json.dumps(payload).encode("utf-8"),
        headers=headers,
        method="POST"
    )
    with urllib.request.urlopen(req, timeout=30) as response:
        res_data = json.loads(response.read().decode("utf-8"))
        return res_data["choices"][0]["message"]["content"]


def generate_summary(
    hourly_rows: list,
    level: str,
    main_pollutant: str,
    anomaly_hours: list[int] | None = None,
) -> tuple[str, str]:
    """
    Tạo nhận xét + khuyến nghị cuối ngày bằng model đã chọn.

    Returns:
        (ai_summary: str, ai_advice: str)
    """
    # Chuẩn bị chuỗi dữ liệu gọn cho prompt
    hourly_str = ", ".join(
        f"{i}h→AQI={r[5]},PM2.5={r[2]:.0f},CO₂={r[0]:.0f}"
        for i, r in enumerate(hourly_rows)
    )

    anomaly_note = ""
    if anomaly_hours:
        anomaly_note = f"\nCác giờ bất thường (spike): {', '.join(str(h) + 'h' for h in anomaly_hours)}"

    level_vn = AQI_LEVEL_VN.get(level, level)

    prompt = f"""Bạn là chuyên gia phân tích chất lượng không khí tại Việt Nam.

Dữ liệu theo giờ hôm nay (0h–{len(hourly_rows)-1}h):
{hourly_str}{anomaly_note}

Mức ô nhiễm tổng thể: {level_vn}
Khí/chất gây ô nhiễm chính: {main_pollutant}

Viết CHÍNH XÁC 2 dòng, mỗi dòng bắt đầu bằng nhãn sau:
NHẬN XÉT: (2–3 câu mô tả xu hướng AQI trong ngày, giờ cao điểm, nguyên nhân có thể)
KHUYẾN NGHỊ: (1–2 câu hành động cụ thể, thực tế cho người dùng)"""

    try:
        text = _call_api(prompt, max_tokens=400)

        summary = ""
        advice  = ""
        for line in text.strip().split("\n"):
            line = line.strip()
            if line.startswith("NHẬN XÉT:"):
                summary = line.removeprefix("NHẬN XÉT:").strip()
            elif line.startswith("KHUYẾN NGHỊ:"):
                advice = line.removeprefix("KHUYẾN NGHỊ:").strip()

        # Fallback nếu không đúng format
        if not summary:
            summary = text[:300]

        return summary, advice

    except Exception as e:
        print(f"[API] generate_summary error: {e}")
        return (
            f"Mức ô nhiễm hôm nay: {level_vn}. Khí chính: {main_pollutant}.",
            "Theo dõi chỉ số AQI thường xuyên và hạn chế ra ngoài khi AQI > 100.",
        )


def answer_chat(question: str, context: dict) -> str:
    """
    Trả lời câu hỏi của người dùng dựa trên dữ liệu thực từ DB.

    context = {
        "current": { bản đọc mới nhất từ readings_buffer },
        "hourly":  [ 24 bản ghi hourly_summary gần nhất ],
        "daily":   { bản ghi daily_summary hôm nay },
    }
    """
    current  = context.get("current", {})
    daily    = context.get("daily",   {})
    hourly   = context.get("hourly",  [])

    # Dữ liệu hiện tại
    aqi      = current.get("aqi",           "chưa có")
    pm25     = current.get("pm25_ugm3",     "chưa có")
    co2      = current.get("co2_ppm",       "chưa có")
    co       = current.get("co_ppm",        "chưa có")
    temp     = current.get("temperature_c", "chưa có")
    hum      = current.get("humidity_pct",  "chưa có")

    # Báo cáo ngày
    level_vn = AQI_LEVEL_VN.get(daily.get("pollution_level", ""), "Chưa có báo cáo hôm nay")
    pollutant = daily.get("main_pollutant", "chưa xác định")
    ai_sum   = daily.get("ai_summary",  "")
    aqi_max  = daily.get("aqi_max",     "chưa có")

    # Tóm tắt xu hướng 6h gần nhất
    recent_trend = ""
    if hourly:
        last_6 = hourly[:6]
        trend_str = ", ".join(f"{r.get('aqi_avg','?')}" for r in last_6)
        recent_trend = f"\nAQI 6h gần nhất (mới → cũ): {trend_str}"

    prompt = f"""Bạn là trợ lý thông minh của ứng dụng SmartAir giám sát chất lượng không khí.

=== Dữ liệu không khí hiện tại ===
AQI: {aqi}  |  PM2.5: {pm25} µg/m³  |  CO₂: {co2} ppm  |  CO: {co} ppm
Nhiệt độ: {temp}°C  |  Độ ẩm: {hum}%{recent_trend}

=== Báo cáo ngày hôm nay ===
Mức ô nhiễm: {level_vn}
AQI cao nhất: {aqi_max}
Khí gây ô nhiễm chính: {pollutant}
Nhận xét: {ai_sum or "Chưa có nhận xét"}

=== Câu hỏi của người dùng ===
{question}

Trả lời ngắn gọn (tối đa 3 câu), cụ thể, dựa trên dữ liệu thực ở trên. Dùng tiếng Việt.
Nếu câu hỏi không liên quan đến chất lượng không khí, lịch sự từ chối và hướng dẫn người dùng."""

    try:
        return _call_api(prompt, max_tokens=300).strip()
    except Exception as e:
        print(f"[API] answer_chat error: {e}")
        return "Xin lỗi, tôi không thể trả lời lúc này. Vui lòng thử lại sau."


def generate_realtime_warning(readings: list, is_anomaly: bool) -> str:
    """
    Phân tích chuỗi dữ liệu readings_buffer gần đây và tạo câu cảnh báo kèm dự đoán ngắn gọn từ AI.
    Không liệt kê số liệu thô.
    """
    # Xây dựng chuỗi dữ liệu đo từ cũ đến mới (chuỗi đầu vào thường từ mới đến cũ -> reversed)
    readings_str = "\n".join([
        f"- AQI={r.get('aqi') or '?'}, PM2.5={r.get('pm25_ugm3') or '?'}ug/m3, CO2={r.get('co2_ppm') or '?'}ppm, CO={r.get('co_ppm') or '?'}ppm, Temp={r.get('temperature_c') or '?'}C, Hum={r.get('humidity_pct') or '?'}%"
        for r in reversed(readings)
    ])

    prompt = f"""Bạn là trợ lý AI giám sát chất lượng không khí. Dưới đây là chuỗi dữ liệu đo gần đây nhất từ thiết bị (từ cũ đến mới):
{readings_str}

Trạng thái phát hiện bất thường (AI Outlier): {"Phát hiện dị thường" if is_anomaly else "Bình thường"}

Nhiệm vụ: Hãy phân tích các số liệu đã đo này và viết một câu cảnh báo ngắn gọn (tối đa 2 câu) bằng tiếng Việt để làm nội dung thông báo đẩy (push notification) gửi tới điện thoại người dùng.
Yêu cầu:
- Nhận định nhanh về tình trạng hiện tại và đưa ra dự đoán xu hướng tiếp theo (Ví dụ: Dự đoán bạn sẽ thấy đau đầu, nên mở cửa sổ; hoặc dự đoán ô nhiễm sẽ kéo dài...).
- KHÔNG liệt kê cụ thể các con số thô (ví dụ: tránh viết "PM2.5 là 150ug/m3" hay "CO2 là 1800ppm"). Hãy nói về tình trạng chung như "nồng độ bụi mịn tăng cao", "khí CO2 tích tụ".
- Nội dung ngắn gọn, tự nhiên, mang tính cảnh báo và dự đoán rõ ràng. Chỉ trả về đúng nội dung câu cảnh báo, không thêm bớt lời dẫn."""

    try:
        return _call_api(prompt, max_tokens=300).strip()
    except Exception as e:
        print(f"[API] generate_realtime_warning error: {e}")
        return ""


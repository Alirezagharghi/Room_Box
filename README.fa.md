<div dir="rtl">

# RoomBox

**مرکز کنترل IoT خودمیزبان برای ESP8266**

یک کنترلر خانه هوشمند کاملاً محلی با داشبورد WebSocket لحظه‌ای، ۱۸ جلوه نوری، موتور قوانین خودکارسازی Edge-triggered، و رابط کاربری دوزبانه — بدون نیاز به اینترنت یا سرور ابری.

> 🌐 [English Version](README.md)

[![License: MIT](https://img.shields.io/badge/License-MIT-8B5CF6.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-ESP8266-EC4899.svg)](https://www.espressif.com/)
[![Version](https://img.shields.io/badge/Version-4.3.0-F97316.svg)]()

</div>

---

<div dir="rtl">

## تصاویر برنامه

</div>

| داشبورد | کنترل |
|:---:|:---:|
| ![داشبورد](https://github.com/user-attachments/assets/f67796b7-6814-4522-840b-6d43f829d029) | ![کنترل](https://github.com/user-attachments/assets/3e8b9865-98fd-4bc6-be3b-452e0dc9bcfa) |

| سنسورها | خودکارسازی |
|:---:|:---:|
| ![سنسورها](https://github.com/user-attachments/assets/3e2d29c2-396f-40cb-acee-ecb8cf10a6e0) | ![خودکارسازی](https://github.com/user-attachments/assets/aedc6f15-b75d-49a6-9c35-4a0f478df51b) |

---

<div dir="rtl">

## ویژگی‌ها

- **داشبورد لحظه‌ای** — به‌روزرسانی WebSocket بدون رفرش صفحه
- **کنترل ۴ رله** — تایمر مستقل با تنظیم ±۳۰ثانیه/±۱دقیقه
- **۱۸ جلوه نوری** — موج، نفس، آتش، ضربان، رندوم، جادو و... — فقط روی رله‌های روشن
- **سروو موتور** — حرکت نرم با نگه‌داشتن دکمه، ۵ موقعیت پیش‌فرض
- **سنسورها** — SHT21 (دما/رطوبت)، LDR (نور)، HY-SRF05 (فاصله) — هرکدام با بازه نمایش قابل تنظیم
- **LCD 16×2** — اسکرول متن بلند، سرعت قابل تنظیم، کنترل صفحات
- **موتور خودکارسازی** — Edge-triggered، منطق AND/OR، چند اکشن، تاخیر، خاموش خودکار، برگشت خودکار
- **پشتیبان‌گیری** — خروجی/ورودی تمام تنظیمات به JSON
- **دوزبانه** — فارسی / انگلیسی با یک کلیک

---

## معماری سیستم

</div>

```mermaid
graph TD
    subgraph Presentation
        UI[Web UI] --> WS[WebSocket :81]
        UI --> REST[HTTP API :80]
    end
    subgraph Service
        WS --> RuleEngine[Rule Engine]
        WS --> Effects[Light Effects]
        REST --> Auth[Auth]
    end
    subgraph Hardware
        RuleEngine --> Relays[4x Relay]
        Effects --> Relays
        WS --> Servo[Servo]
        SHT21[SHT21 I2C] --> WS
        LDR[LDR A0] --> WS
        HYSRF05[HY-SRF05] --> WS
        LCD[LCD I2C] --> WS
    end
```

<div dir="rtl">

فریمور روی یک ESP8266 و در یک event loop اجرا می‌شود که همزمان دو پروتکل را سرویس می‌دهد: یک REST API (پورت ۸۰) برای احراز هویت و خواندن/نوشتن یک‌باره تنظیمات، و یک WebSocket سرور (پورت ۸۱) برای همگام‌سازی لحظه‌ای وضعیت. تمام خواندن‌های سنسور به‌صورت Non-blocking هستند (state machine یا polling با timeout کوتاه) تا loop هرگز WebSocket را متوقف نکند. موتور قوانین در هر tick شرط‌ها را ارزیابی می‌کند و اکشن‌ها را فقط در **لبه صعودی (rising edge)** اجرا می‌کند — یعنی یک قانون فقط زمانی که شرطش از نادرست به درست تبدیل می‌شود fire می‌کند، نه در هر تیکی که شرط برقرار است.

---

## سخت‌افزار

</div>

| پین | GPIO | کاربرد |
|-----|------|---------|
| D0  | 16   | رله ۱ — Active LOW |
| D7  | 13   | رله ۲ — Active LOW |
| D3  | 0    | رله ۳ — Active LOW ⚠️ پین بوت |
| D4  | 2    | رله ۴ — Active LOW ⚠️ پین بوت |
| D8  | 15   | سروو SG90 (500–2500 µs) |
| D1  | 5    | I2C SCL — SHT21، LCD |
| D2  | 4    | I2C SDA |
| D5  | 14   | HY-SRF05 TRIG |
| D6  | 12   | HY-SRF05 ECHO |
| A0  | ADC  | LDR — سیم‌بندی: `3.3V → LDR → A0 → 10kΩ → GND` |

<div dir="rtl">

> رله‌های D3 و D4 باید حتماً **Active LOW** باشند (ماژول‌های رله معمول بازار از این نوع هستند). این دو پین به دلیل رفتار بوت ESP8266 هنگام ریست برای لحظه‌ای چشمک می‌زنند — این یک محدودیت سخت‌افزاری است، نه باگ فریمور.

---

## کتابخانه‌های لازم

از **Library Manager** نصب کنید:

</div>

| کتابخانه | نویسنده |
|----------|---------|
| ESP8266 board package | ESP8266 Community |
| ArduinoJson 6.x | Benoit Blanchon |
| WebSockets | Markus Sattler |
| LiquidCrystal_I2C | Frank de Brabander |

<div dir="rtl">

`Servo`، `Wire` و `LittleFS` داخل هسته ESP8266 هستند.

---

## راه‌اندازی

**۱. تنظیم اطلاعات WiFi**

فایل `RoomBox3.ino` را باز کنید:

</div>

```cpp
const char* WIFI_SSID     = "نام-شبکه";
const char* WIFI_PASSWORD = "رمز-شبکه";
const char* LOGIN_PASS    = "roombox123";
```

<div dir="rtl">

**۲. تنظیمات Arduino IDE**

</div>

```
Board:      NodeMCU 1.0 (ESP-12E Module)
Flash Size: 4MB (FS:2MB, OTA:~1MB)
```

<div dir="rtl">

**۳. آپلود فایل‌های وب**

پلاگین [LittleFS Upload](https://github.com/earlephilhower/arduino-littlefs-upload) را نصب کرده، سپس:
`Tools → ESP8266 LittleFS Data Upload`

**۴. آپلود فریمور**

دکمه **Upload** معمولی آردوینو را بزنید.

**۵. ورود به داشبورد**

Serial Monitor را با baud 115200 باز کنید تا IP را ببینید، سپس به `http://<IP>/login.html` بروید.

---

## ساختار پروژه

</div>

```
RoomBox3/
├── RoomBox3.ino          # فریمور
└── data/                 # فایل‌های وب (LittleFS)
    ├── app.js            # WebSocket + i18n + احراز هویت
    ├── style.css         # سیستم طراحی
    ├── login.html        # ورود
    ├── index.html        # داشبورد
    ├── control.html      # رله‌ها + جلوه‌ها + سروو
    ├── sensors.html      # نمودارهای زنده
    ├── automation.html   # موتور قوانین
    └── settings.html     # تنظیمات، LCD، پشتیبان‌گیری
```

---

<div dir="rtl">

## پروتکل WebSocket

</div>

**سرور → کلاینت** (هر ۳ ثانیه):
```json
{
  "t":"s",
  "r":{"r1":true,"r2":false,"r3":false,"r4":false},
  "tr":[0,0,0,0],
  "su":1500, "ne":0, "ns":5,
  "tmp":24.5, "hum":48.2, "dst":125.0, "lux":65,
  "fh":28672, "up":3600, "rssi":-58,
  "l1":"", "l2":"", "lc":false, "lp":7
}
```

**کلاینت → سرور:**
```json
{"a":"relay",     "id":"r1",  "v":true}
{"a":"timer",     "id":"r1",  "s":300}
{"a":"timer_adj", "id":"r1",  "delta":-30}
{"a":"effect",    "e":3,      "s":7}
{"a":"servo_set", "us":2000}
{"a":"servo_step","d":20}
{"a":"lcd_set",   "l1":"سلام","l2":"دنیا","custom":true}
{"a":"lcd_speed", "ms":200}
{"a":"lcd_pages", "pages":5}
```

---

<div dir="rtl">

## REST API

</div>

| Method | Endpoint | توضیح |
|--------|----------|-------|
| POST | `/api/login` | `{password, remember}` |
| POST | `/api/logout` | پاک‌کردن نشست |
| GET  | `/api/auth-check` | ۲۰۰ = احراز هویت شده |
| GET  | `/api/status` | حافظه، آپتایم، IP، RSSI |
| GET/POST | `/api/rules` | قوانین خودکارسازی |
| GET/POST | `/api/devices` | نام دستگاه‌ها |
| POST | `/api/restart` | ری‌استارت ESP8266 |

---

<div dir="rtl">

## قوانین خودکارسازی

قوانین از ساختار **اگر / سپس** با ارزیابی Edge-triggered پیروی می‌کنند:

</div>

```json
{
  "id": 1,
  "name": "خنک‌سازی",
  "enabled": true,
  "condition": {
    "logic": "AND",
    "conditions": [
      {"source": "tmp", "operator": ">", "value": 28}
    ]
  },
  "actions": [
    {"target": "r3", "state": "on", "delay_sec": 0, "auto_off_sec": 600}
  ],
  "auto_reverse": true,
  "cooldown_sec": 30
}
```

<div dir="rtl">

- **logic**: `SINGLE`، `AND` یا `OR` روی حداکثر ۳ شرط
- **actions**: تا ۴ دستگاه هدف، هرکدام با تاخیر و خاموش خودکار مستقل
- **auto_reverse**: برگرداندن تمام اکشن‌ها وقتی شرط دیگر برقرار نیست
- **cooldown_sec**: حداقل فاصله زمانی بین دو trigger یک قانون

---

## نکات مهم برای توسعه‌دهندگان

- هرگز `lcd.clear()` استفاده نکنید — باعث فلیکر می‌شود؛ به‌جای آن از `setCursor` + چاپ با padding استفاده کنید
- از `server.collectHeaders("Cookie")` استفاده کنید نه آرایه (تغییر شکسته در ESP8266 core 3.1.2)
- همه مقادیر تایمر به **ثانیه** هستند، نه دقیقه
- موتور قوانین **Edge-triggered** است — فقط در تبدیل false→true اجرا می‌شود
- خواندن SHT21 باید **Non-blocking** باشد (الگوی state machine)
- `pulseIn()` سنسور اولتراسونیک با timeout ۸ میلی‌ثانیه و فراخوانی `yield()` در اطرافش کار می‌کند — بدون افزودن yield بیشتر، این مقدار را افزایش ندهید، وگرنه WebSocket متوقف می‌شود
- جلوه‌های نوری فقط روی رله‌هایی که `rState[i] == true` هستند اعمال شوند

---

## مجوز

MIT — فایل [LICENSE](LICENSE) را ببینید

---

*ساخته شده با ❤️ برای جامعه سازندگان*

</div>

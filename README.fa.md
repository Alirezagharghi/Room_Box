<div dir="rtl">

# RoomBox

**مرکز کنترل IoT خودمیزبان برای ESP8266**

یک کنترلر خانه هوشمند کاملاً محلی با داشبورد WebSocket لحظه‌ای، ۱۸ جلوه نوری، موتور قوانین خودکارسازی، و رابط کاربری دوزبانه — بدون نیاز به اینترنت یا سرور ابری.

> 🌐 [English Version](README.md)

[![License: MIT](https://img.shields.io/badge/License-MIT-8B5CF6.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-NodeMCU-Ec4948.svg)](https://www.espressif.com/)
[![Version](https://img.shields.io/badge/Version-4.2.0-F97316.svg)]()

---

## ویژگی‌ها

- **داشبورد لحظه‌ای** — به‌روزرسانی WebSocket بدون رفرش صفحه
- **کنترل ۴ رله** — تایمر مستقل با تنظیم ±۳۰ثانیه/±۱دقیقه/±۱۰دقیقه
- **۱۸ جلوه نوری** — موج، نفس، آتش، ضربان، رندوم، جادو و... — فقط روی رله‌های روشن
- **سروو موتور** — حرکت نرم با نگه‌داشتن دکمه، ۵ موقعیت پیش‌فرض
- **سنسورها** — SHT21 (دما/رطوبت)، LDR (نور)، HY-SRF05 (فاصله)
- **LCD 16×2** — اسکرول متن بلند، سرعت قابل تنظیم، کنترل صفحات
- **موتور خودکارسازی** — Edge-triggered، منطق AND/OR، چند اکشن، تاخیر، خاموش خودکار
- **پشتیبان‌گیری** — خروجی/ورودی تمام تنظیمات به JSON
- **دوزبانه** — فارسی / انگلیسی با یک کلیک

---

## سخت‌افزار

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

> رله‌های D3 و D4 باید حتماً **Active LOW** باشند (ماژول‌های رله معمول بازار از این نوع هستند).

> ⚠️ **هشدار مهم:** به دلیل فلاش زدن رله‌ها در زمان راه‌اندازی، به هیچ عنوان وسایل حساس (مانند قفل برقی درب یا آژیر خطر) را به رله ۳ و رله ۴ متصل نکنید. برای وسایل حساس از رله ۱ و رله ۲ استفاده کنید.
---

## کتابخانه‌های لازم

از **Library Manager** نصب کنید:

| کتابخانه | نویسنده |
|----------|---------|
| ESP8266 board package | ESP8266 Community |
| ArduinoJson 6.x | Benoit Blanchon |
| WebSockets | Markus Sattler |
| LiquidCrystal_I2C | Frank de Brabander |

`Servo`، `Wire` و `LittleFS` داخل هسته ESP8266 هستند.

---

## راه‌اندازی

**۱. تنظیم اطلاعات WiFi**

فایل `RoomBoxX.X.X.ino` را باز کنید:
```cpp
const char* WIFI_SSID     = "نام-شبکه";
const char* WIFI_PASSWORD = "رمز-شبکه";
const char* LOGIN_PASS    = "roombox123";
```

**۲. تنظیمات Arduino IDE**
```
Board:      NodeMCU 1.0 (ESP-12E Module)
Flash Size: 4MB (FS:2MB, OTA:~1MB)
```

**۳. آپلود فایل‌های وب**

پلاگین [LittleFS Upload](https://github.com/earlephilhower/arduino-littlefs-upload) را نصب کرده، سپس:
`Tools → ESP8266 LittleFS Data Upload`

**۴. آپلود فریمور**

دکمه **Upload** معمولی آردوینو را بزنید.

**۵. ورود به داشبورد**

Serial Monitor را با baud 115200 باز کنید تا IP را ببینید، سپس به `http://<IP>/login.html` بروید.

---

## ساختار پروژه

```
RoomBox/
├── RoomBox.ino          # فریمور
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
## معماری پروژه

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
        RuleEngine --> Relays[4× Relay]
        Effects --> Relays
        WS --> Servo[Servo]
        SHT21 --> WS
        LDR --> WS
        HYSRF05 --> WS
        LCD --> WS
    end
```

---

## نکات مهم برای توسعه‌دهندگان

- هرگز `lcd.clear()` استفاده نکنید — باعث فلیکر می‌شود
- از `server.collectHeaders("Cookie")` استفاده کنید نه آرایه (تغییر در ESP8266 core 3.1.2)
- همه مقادیر تایمر به **ثانیه** هستند
- موتور قوانین **Edge-triggered** است — فقط در تبدیل false→true اجرا می‌شود
- خواندن SHT21 باید **Non-blocking** باشد
- جلوه‌های نوری فقط روی رله‌هایی که `rState[i] == true` هستند اعمال شوند

---

## مجوز

MIT — فایل [LICENSE](LICENSE) را ببینید

---

*ساخته شده با ❤️ برای جامعه سازندگان*

</div>

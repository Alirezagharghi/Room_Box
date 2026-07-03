# RoomBox

**Self-hosted IoT control center for ESP8266**

A fully local smart room controller with real-time WebSocket dashboard, 18 light effects, edge-triggered automation rules, and bilingual (FA/EN) UI — no cloud required.

> 🇮🇷 [نسخه فارسی](README.fa.md)

[![License: MIT](https://img.shields.io/badge/License-MIT-8B5CF6.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-ESP8266-EC4899.svg)](https://www.espressif.com/)
[![Version](https://img.shields.io/badge/Version-4.3.0-F97316.svg)]()

---

## Screenshots

| Dashboard | Control |
|:---:|:---:|
| ![Dashboard](https://github.com/user-attachments/assets/2fe04b54-fbe6-4cda-b505-34d4085a351c) | ![Control](https://github.com/user-attachments/assets/9b732b48-26e0-4f66-be24-632890a9d84c) |

| Sensors | Automation |
|:---:|:---:|
| ![Sensors](https://github.com/user-attachments/assets/b23d1cfd-f57f-49c6-aac4-f1f4b992f3ef) | ![Automation](https://github.com/user-attachments/assets/0d1bcabc-b124-4f1e-ac0c-b0c088672038) |

---

## Features

- **Real-time dashboard** — WebSocket updates, no page refresh
- **4-channel relay control** — independent timers, ±30s/±1m adjustments
- **18 light effects** — Wave, Breathe, Fire, Heartbeat, Random, Magic, and more — applied only to ON relays
- **Servo motor** — smooth hold-to-move control, 5 presets
- **Sensors** — SHT21 (temp/humidity), LDR (light), HY-SRF05 (distance), each with adjustable display range
- **LCD 16×2** — scrolling text, configurable speed, per-page toggle
- **Automation engine** — edge-triggered rules, AND/OR logic, multi-action, delay, auto-off, auto-reverse
- **Backup & restore** — export/import full config as JSON
- **Bilingual UI** — Persian / English toggle

---

## Architecture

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

The firmware runs a single ESP8266 event loop that serves two concurrent protocols: a REST API (port 80) for authentication and one-shot config reads/writes, and a WebSocket server (port 81) for real-time state sync. All sensor reads are non-blocking (state-machine or short-timeout polling) so the loop never stalls the WebSocket. The Rule Engine evaluates conditions every tick and fires actions on **rising edge only** — a rule triggers once when its condition becomes true, not on every tick it remains true.

---

## Hardware

| Pin | GPIO | Function |
|-----|------|----------|
| D0  | 16   | Relay 1 — Active LOW |
| D7  | 13   | Relay 2 — Active LOW |
| D3  | 0    | Relay 3 — Active LOW ⚠️ boot pin |
| D4  | 2    | Relay 4 — Active LOW ⚠️ boot pin |
| D8  | 15   | Servo SG90 (500–2500 µs) |
| D1  | 5    | I2C SCL — SHT21, LCD |
| D2  | 4    | I2C SDA |
| D5  | 14   | HY-SRF05 TRIG |
| D6  | 12   | HY-SRF05 ECHO |
| A0  | ADC  | LDR — wire: `3.3V → LDR → A0 → 10kΩ → GND` |

> Relays on D3 and D4 must be **Active LOW** (standard relay modules are). They flash briefly on reset due to ESP8266 boot pin behavior — this is a hardware limitation, not a firmware bug.

---

## Dependencies

Install via Arduino Library Manager:

| Library | Author |
|---------|--------|
| ESP8266 board package | ESP8266 Community |
| ArduinoJson 6.x | Benoit Blanchon |
| WebSockets | Markus Sattler |
| LiquidCrystal_I2C | Frank de Brabander |

`Servo`, `Wire`, and `LittleFS` are included in the ESP8266 core.

---

## Getting Started

**1. Configure credentials**

Open `RoomBox3.ino` and set:
```cpp
const char* WIFI_SSID     = "your-ssid";
const char* WIFI_PASSWORD = "your-password";
const char* LOGIN_PASS    = "roombox123";
```

**2. Arduino IDE settings**
```
Board:      NodeMCU 1.0 (ESP-12E Module)
Flash Size: 4MB (FS:2MB, OTA:~1MB)
```

**3. Upload web files**

Install the [LittleFS upload plugin](https://github.com/earlephilhower/arduino-littlefs-upload), then:
`Tools → ESP8266 LittleFS Data Upload`

**4. Upload firmware**

Hit the standard **Upload** button.

**5. Access the dashboard**

Open Serial Monitor at 115200 baud to get the IP, then navigate to `http://<IP>/login.html`.

---

## Project Structure

```
RoomBox3/
├── RoomBox3.ino          # firmware
└── data/                 # served from LittleFS
    ├── app.js            # shared WebSocket + i18n + auth
    ├── style.css          # design system
    ├── login.html
    ├── index.html         # dashboard
    ├── control.html       # relays + effects + servo
    ├── sensors.html        # live sensor charts
    ├── automation.html     # rule engine
    └── settings.html       # config, LCD, backup
```

---

## WebSocket API

**Server → Client** (every 3s):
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

**Client → Server:**
```json
{"a":"relay",     "id":"r1",  "v":true}
{"a":"timer",     "id":"r1",  "s":300}
{"a":"timer_adj", "id":"r1",  "delta":-30}
{"a":"effect",    "e":3,      "s":7}
{"a":"servo_set", "us":2000}
{"a":"servo_step","d":20}
{"a":"lcd_set",   "l1":"Hello","l2":"World","custom":true}
{"a":"lcd_speed", "ms":200}
{"a":"lcd_pages", "pages":5}
```

---

## REST API

| Method | Endpoint | Description |
|--------|----------|-------------|
| POST | `/api/login` | `{password, remember}` |
| POST | `/api/logout` | clear session |
| GET  | `/api/auth-check` | 200 = authenticated |
| GET  | `/api/status` | heap, uptime, IP, RSSI |
| GET/POST | `/api/rules` | automation rules |
| GET/POST | `/api/devices` | device names |
| POST | `/api/restart` | reboot ESP8266 |

---

## Automation Rules

Rules follow an **IF / THEN** structure with edge-triggered evaluation:

```json
{
  "id": 1,
  "name": "Cool down",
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

- **logic**: `SINGLE`, `AND`, or `OR` across up to 3 conditions
- **actions**: up to 4 targets, each with independent delay and auto-off
- **auto_reverse**: undo all actions when the condition becomes false
- **cooldown_sec**: minimum time between two triggers of the same rule

---

## Notes for Contributors

- Never use `lcd.clear()` — causes flicker; use `setCursor` + padded print instead
- Use `server.collectHeaders("Cookie")` not array form (ESP8266 core 3.1.2 breaking change)
- All timer values are in **seconds**, not minutes
- Rule engine is **edge-triggered** — fires only on false→true transition
- SHT21 reads must be **non-blocking** (state machine pattern)
- `pulseIn()` for the ultrasonic sensor uses an 8ms timeout with `yield()` calls around it — do not increase this without adding more yields, or the WebSocket will stall
- Light effects only apply to relays where `rState[i] == true`

---

## License

MIT — see [LICENSE](LICENSE)

---

*Built with ❤️ for the maker community*

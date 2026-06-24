//https://github.com/Alirezagharghi/Room-box
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* LOGIN_PASS    = "roombox123";
const char* FW_VER        = "4.2.0";

#define PIN_R1  16   // D0  Relay 1
#define PIN_R2  13   // D7  Relay 2
#define PIN_R3   0   // D3  Fan
#define PIN_R4   2   // D4  LED Strip

#define PIN_SERVO 15  // D8

#define PIN_SDA  4   // D2
#define PIN_SCL  5   // D1

#define PIN_TRIG 14  // D5
#define PIN_ECHO 12  // D6

#define PIN_LDR  A0  // Analog input

#define RELAY_COUNT 4
#define R_ON  LOW
#define R_OFF HIGH
#define SESSION_TTL 86400000UL

#define SERVO_MIN_US  500
#define SERVO_MAX_US  2500
#define SERVO_CENTER  1500   // 90°

ESP8266WebServer  server(80);
WebSocketsServer  ws(81);
Servo             sg90;
LiquidCrystal_I2C lcd(0x27, 16, 2);

const uint8_t rPins[RELAY_COUNT] = {PIN_R1, PIN_R2, PIN_R3, PIN_R4};
const char*   rIds[RELAY_COUNT]  = {"r1","r2","r3","r4"};

bool          rState[RELAY_COUNT]    = {};
unsigned long rTimerEnd[RELAY_COUNT] = {};

int           servoUs      = SERVO_CENTER;
bool          servoAttached = false;
unsigned long servoDetachAt = 0;

uint8_t       neonEff   = 0;
uint8_t       neonSpd   = 5;
unsigned long neonNext  = 0;
bool          neonPhase = false;
float         neonBreath= 0.0f;
int           neonWavePos = 0;
uint8_t       rNeonSave[RELAY_COUNT] = {}; // relay states before effect preview

float         sTemp = 0, sHum = 0, sDist = 0, sLux = -1;
unsigned long lastSensor  = 0;
unsigned long lastBroadcast = 0;
unsigned long lastLcd     = 0;
unsigned long lastWifi    = 0;

char lcdLine1[65] = "RoomBox 3.0";
char lcdLine2[65] = "Self-Hosted IoT";
bool lcdCustom    = false;
uint8_t lcdPage   = 0;
uint8_t lcdScroll1 = 0;
uint8_t lcdScroll2 = 0;
uint16_t lcdScrollMs = 400;
uint8_t  lcdPages    = 0x07; // bitmask: bit0=page1, bit1=page2, bit2=page3

String        sessionTok = "";
unsigned long sessionAt  = 0;

#define MAX_RULES   15
#define MAX_CONDS    3
#define MAX_ACTIONS  4

struct Condition { char src[8]; char op[3]; float val; };

struct RuleAction {
  char          target[4];      // r1-r4
  char          state[4];       // on / off
  uint16_t      delaySec;       // delay after trigger
  uint16_t      autoOffSec;     // 0 = no auto-off
  unsigned long execAt;         // millis() when to execute (0=not pending)
  unsigned long offAt;          // millis() when to auto-off (0=not armed)
};

struct Rule {
  uint8_t       id;
  bool          enabled;
  char          name[32];
  char          logic[7];       // SINGLE AND OR
  Condition     cond[MAX_CONDS];
  uint8_t       condCount;
  RuleAction    actions[MAX_ACTIONS];
  uint8_t       actionCount;
  uint16_t      cooldown;
  bool          autoReverse;
  bool          prevCondMet;    // edge detection: was condition true last tick?
  unsigned long lastFired;      // millis() of last fire (for cooldown)
};
Rule    rules[MAX_RULES];
uint8_t ruleCount = 0;

#define SHT21_ADDR 0x40
#define SHT21_CMD_TEMP 0xF3
#define SHT21_CMD_HUM  0xF5
#define SHT21_DELAY_TEMP 85  // ms
#define SHT21_DELAY_HUM  30  // ms

enum SHT21State { SHT_IDLE, SHT_WAIT_TEMP, SHT_WAIT_HUM };
SHT21State sht21St = SHT_IDLE;
unsigned long sht21Due = 0;

void sht21Trigger(uint8_t cmd) {
  Wire.beginTransmission(SHT21_ADDR);
  Wire.write(cmd);
  Wire.endTransmission();
}

bool sht21Tick() {
  unsigned long now = millis();
  switch (sht21St) {
    case SHT_IDLE:
      sht21Trigger(SHT21_CMD_TEMP);
      sht21Due = now + SHT21_DELAY_TEMP;
      sht21St  = SHT_WAIT_TEMP;
      return false;

    case SHT_WAIT_TEMP:
      if (now < sht21Due) return false;
      Wire.requestFrom((uint8_t)SHT21_ADDR, (uint8_t)3);
      if (Wire.available() >= 3) {
        uint16_t raw = ((uint16_t)Wire.read() << 8) | Wire.read();
        Wire.read(); // CRC
        raw &= 0xFFFC;
        sTemp = -46.85f + 175.72f * ((float)raw / 65536.0f);
      }
      sht21Trigger(SHT21_CMD_HUM);
      sht21Due = now + SHT21_DELAY_HUM;
      sht21St  = SHT_WAIT_HUM;
      return false;

    case SHT_WAIT_HUM:
      if (now < sht21Due) return false;
      Wire.requestFrom((uint8_t)SHT21_ADDR, (uint8_t)3);
      if (Wire.available() >= 3) {
        uint16_t raw = ((uint16_t)Wire.read() << 8) | Wire.read();
        Wire.read();
        raw &= 0xFFFC;
        sHum = constrain(-6.0f + 125.0f * ((float)raw / 65536.0f), 0.0f, 100.0f);
      }
      sht21St = SHT_IDLE;
      return true; // cycle done
  }
  return false;
}

float readLDR() {
  int raw = analogRead(PIN_LDR);
  return raw / 10.23f;  // map 0-1023 → 0.0-100.0%
}

float readUltrasonic() {

  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(4);

  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  unsigned long dur = pulseIn(PIN_ECHO, HIGH, 25000UL);
  if (dur == 0) return -1.0f;
  float cm = dur * 0.01716f;  // (duration * 0.0343) / 2
  if (cm < 2.0f || cm > 400.0f) return -1.0f;
  return cm;
}

int rIdx(const char* id) {
  for (int i = 0; i < RELAY_COUNT; i++) if (strcmp(rIds[i], id)==0) return i;
  return -1;
}
void applyRelay(int i) { digitalWrite(rPins[i], rState[i] ? R_ON : R_OFF); }

void setRelay(int i, bool on, bool save = true) {
  if (i<0||i>=RELAY_COUNT) return;
  rState[i] = on; rTimerEnd[i] = 0;
  applyRelay(i);
  if (save) saveState();
}

void setTimer(int i, unsigned long sec) {
  if (i<0||i>=RELAY_COUNT||sec==0) return;
  rState[i] = true; applyRelay(i);
  rTimerEnd[i] = millis() + sec * 1000UL;
}

void adjTimer(int i, long deltaSec) {
  if (i<0||i>=RELAY_COUNT) return;
  unsigned long now = millis();
  unsigned long cur = (rTimerEnd[i] > now) ? rTimerEnd[i] - now : 0;
  long newMs = (long)cur + deltaSec * 1000L;
  if (newMs <= 0) { rTimerEnd[i]=0; setRelay(i,false); return; }
  rTimerEnd[i] = now + (unsigned long)newMs;
  if (!rState[i]) { rState[i]=true; applyRelay(i); }
}

void checkTimers() {
  unsigned long now = millis();
  for (int i=0;i<RELAY_COUNT;i++)
    if (rTimerEnd[i] && now >= rTimerEnd[i]) { rTimerEnd[i]=0; setRelay(i,false); }
}

bool neonActive() { return neonEff > 0; }

void tickNeon() {
  if (neonEff == 0) return;
  unsigned long interval = map(neonSpd, 1, 10, 900, 60);
  if (millis() - neonNext < interval) return;
  neonNext = millis();

  int onList[RELAY_COUNT], onCount = 0;
  for (int i=0;i<RELAY_COUNT;i++) if (rState[i]) onList[onCount++] = i;
  if (onCount == 0) return;

  switch (neonEff) {
    case 1: { // Wave
      neonWavePos = neonWavePos % onCount;
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], k==neonWavePos ? R_ON : R_OFF);
      neonWavePos = (neonWavePos + 1) % onCount;
      break;
    }
    case 2: { // Blink
      neonPhase = !neonPhase;
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], neonPhase ? R_ON : R_OFF);
      break;
    }
    case 3: { // Breathe
      neonBreath += 0.18f;
      if (neonBreath > 2*PI) neonBreath -= 2*PI;
      bool a = (sinf(neonBreath) > 0);
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], ((k%2==0)==a) ? R_ON : R_OFF);
      break;
    }
    case 4: { // Lightning
      bool anyOn = false;
      for (int k=0;k<onCount;k++) if(digitalRead(rPins[onList[k]])==R_ON) anyOn=true;
      for (int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], R_OFF);
      if (!anyOn && random(3)!=0)
        digitalWrite(rPins[onList[random(0,onCount)]], R_ON);
      break;
    }
    case 5: { // Pulse
      static uint8_t pulsePhase = 0;
      bool on = (pulsePhase==0 || pulsePhase==2);
      for (int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], on ? R_ON : R_OFF);
      pulsePhase = (pulsePhase + 1) % 4;
      break;
    }
    case 6: { // Random
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], random(2) ? R_ON : R_OFF);
      break;
    }
    case 7: { // Chase ping-pong
      static int8_t chaseDir = 1;
      neonWavePos = constrain(neonWavePos, 0, onCount-1);
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], k==neonWavePos ? R_ON : R_OFF);
      neonWavePos += chaseDir;
      if (neonWavePos >= onCount) { neonWavePos = onCount-2; chaseDir=-1; }
      if (neonWavePos < 0)        { neonWavePos = 1;          chaseDir= 1; }
      break;
    }
    case 8: { // Burst
      static uint8_t burstPhase = 0;
      if (burstPhase == 0) for(int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], R_ON);
      else if (burstPhase <= onCount) digitalWrite(rPins[onList[burstPhase-1]], R_OFF);
      burstPhase = (burstPhase+1) % (onCount+2);
      break;
    }
    case 9: { // Cascade fill
      static uint8_t cascFill = 0;
      static bool cascDir = true;
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], k<(int)cascFill ? R_ON : R_OFF);
      if (cascDir) { cascFill++; if(cascFill>=(uint8_t)onCount) cascDir=false; }
      else         { if(cascFill>0) cascFill--; else cascDir=true; }
      break;
    }
    case 10: { // Fire flicker
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], random(4)!=0 ? R_ON : R_OFF);
      break;
    }
    case 11: { // Freeze alternate
      static uint8_t freezeStep = 0;
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], (k + freezeStep) % 2 == 0 ? R_ON : R_OFF);
      if (freezeStep++ > 8) freezeStep = 0;
      break;
    }
    case 12: { // Heartbeat
      static uint8_t hbPhase = 0;
      bool isBeat = (hbPhase==0 || hbPhase==2);
      for (int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], isBeat ? R_ON : R_OFF);
      hbPhase = (hbPhase+1) % 8;
      break;
    }
    case 13: { // Strobe
      neonPhase = !neonPhase;
      for (int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], neonPhase ? R_ON : R_OFF);
      break;
    }
    case 14: { // Ping bounce
      static int8_t pingPos = 0;
      static int8_t pingDir = 1;
      for (int k=0;k<onCount;k++) digitalWrite(rPins[onList[k]], k==pingPos ? R_ON : R_OFF);
      pingPos += pingDir;
      if (pingPos >= onCount) { pingPos = onCount-2; pingDir=-1; }
      if (pingPos < 0)        { pingPos = 1;          pingDir= 1; }
      break;
    }
    case 15: { // Fade fill
      static uint8_t fadePos = 0;
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], k<=(int)(fadePos%(onCount+1)) ? R_ON : R_OFF);
      fadePos = (fadePos+1) % ((onCount+1)*2);
      break;
    }
    case 16: { // Circus random mask
      static uint8_t cMask = 0;
      cMask ^= (1 << random(0, onCount));
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], (cMask>>k)&1 ? R_ON : R_OFF);
      break;
    }
    case 17: { // Magic — auto-cycles through effects
      static uint8_t magicTick = 0;
      static uint8_t magicSub  = 1;
      if (++magicTick > 18) { magicTick=0; magicSub = (magicSub % 16) + 1; }
      for (int k=0;k<onCount;k++)
        digitalWrite(rPins[onList[k]], k==(magicTick%onCount) ? R_ON : R_OFF);
      break;
    }
  }
}

void stopNeon() {
  for (int i=0;i<RELAY_COUNT;i++) applyRelay(i);
}

void attachSG90() { if (!servoAttached) { sg90.attach(PIN_SERVO, SERVO_MIN_US, SERVO_MAX_US); servoAttached=true; } }
void detachSG90() { sg90.detach(); servoAttached=false; servoDetachAt=0; }

void writeServoUs(int us) {
  us = constrain(us, SERVO_MIN_US, SERVO_MAX_US);
  servoUs = us;
  attachSG90();
  sg90.writeMicroseconds(us);
  servoDetachAt = millis() + 600;
}

void stepServoUs(int delta) {
  writeServoUs(servoUs + delta);
  saveState();
}

void tickServo() {
  if (servoAttached && servoDetachAt && millis() >= servoDetachAt) detachSG90();
}

void saveState() {
  StaticJsonDocument<512> doc;
  JsonArray r = doc.createNestedArray("r");
  for (int i=0;i<RELAY_COUNT;i++) r.add(rState[i]);
  doc["su"] = servoUs;
  doc["ne"] = neonEff;
  doc["ns"] = neonSpd;
  doc["l1"] = lcdLine1;
  doc["l2"] = lcdLine2;
  doc["lc"] = lcdCustom;
  doc["sm"] = lcdScrollMs;
  doc["lp"] = lcdPages;
  File f = LittleFS.open("/state.json","w");
  if (f) { serializeJson(doc,f); f.close(); }
}

void loadState() {
  File f = LittleFS.open("/state.json","r");
  if (!f) return;
  StaticJsonDocument<512> doc;
  if (!deserializeJson(doc,f)) {
    JsonArray r = doc["r"];
    for (int i=0;i<RELAY_COUNT&&i<(int)r.size();i++) rState[i]=r[i];
    servoUs   = doc["su"] | SERVO_CENTER;
    neonEff   = doc["ne"] | 0;
    neonSpd   = doc["ns"] | 5;
    lcdCustom = doc["lc"] | false;
    strlcpy(lcdLine1, doc["l1"] | "RoomBox 3.0",    64);
    strlcpy(lcdLine2, doc["l2"] | "Self-Hosted IoT", 64);
    lcdScrollMs = doc["sm"] | 400;
    lcdPages    = doc["lp"] | 0x07;
  }
  f.close();
}

void lcdShow(const char* l1, const char* l2) {
  lcd.clear();
  lcd.setCursor(0,0); lcd.print(l1);
  lcd.setCursor(0,1); lcd.print(l2);
}

void lcdWriteLine(uint8_t row, const char* text) {
  char buf[17];
  snprintf(buf, 17, "%-16s", text);
  lcd.setCursor(0, row);
  lcd.print(buf);
}

void lcdPrintScrolled(uint8_t row, const char* src, uint8_t& pos) {
  uint8_t len = strlen(src);
  char display[17] = "                ";
  display[16] = '\0';
  if (len <= 16) {
    memcpy(display, src, len);
    pos = 0;
  } else {
    char padded[80];
    snprintf(padded, sizeof(padded), "%s   ", src);
    uint8_t total = strlen(padded);
    for (int i = 0; i < 16; i++) display[i] = padded[(pos + i) % total];
    pos = (pos + 1) % total;
  }
  lcd.setCursor(0, row);
  lcd.print(display);
}

void tickLcd() {
  if (lcdCustom) {
    lcdPrintScrolled(0, lcdLine1, lcdScroll1);
    lcdPrintScrolled(1, lcdLine2, lcdScroll2);
    return;
  }

  uint8_t tried = 0;
  while (tried < 3) {
    uint8_t pg = lcdPage % 3;
    if (lcdPages & (1 << pg)) break;  // this page is enabled
    lcdPage++;
    tried++;
  }
  char buf1[17], buf2[17];
  switch (lcdPage % 3) {
    case 0:
      snprintf(buf1, 17, "T:%.1fC  H:%.0f%%", sTemp, sHum);
      snprintf(buf2, 17, "Dist: %.0fcm", sDist);
      break;
    case 1:
      snprintf(buf1, 17, "Servo: %d us", servoUs);
      snprintf(buf2, 17, "Relays:%c%c%c%c",
        rState[0]?'1':'0', rState[1]?'1':'0',
        rState[2]?'1':'0', rState[3]?'1':'0');
      break;
    case 2:
      snprintf(buf1, 17, "%-16s", WiFi.localIP().toString().c_str());
      snprintf(buf2, 17, "Heap:%uKB", ESP.getFreeHeap()/1024);
      break;
  }
  lcdWriteLine(0, buf1);
  lcdWriteLine(1, buf2);
  lcdPage++;
}

float sensorValue(const char* src) {
  if (strcmp(src,"tmp")==0) return sTemp;
  if (strcmp(src,"hum")==0) return sHum;
  if (strcmp(src,"dst")==0) return sDist;
  if (strcmp(src,"lux")==0) return sLux;
  return 0;
}

bool evalCond(const Condition& c) {
  float v = sensorValue(c.src);
  if (strcmp(c.op,">")==0)  return v >  c.val;
  if (strcmp(c.op,"<")==0)  return v <  c.val;
  if (strcmp(c.op,">=")==0) return v >= c.val;
  if (strcmp(c.op,"<=")==0) return v <= c.val;
  if (strcmp(c.op,"==")==0) return fabsf(v - c.val) < 0.5f;
  return false;
}

bool evalRule(const Rule& ru) {
  if (ru.condCount == 0) return false;
  bool results[MAX_CONDS];
  for (int i = 0; i < ru.condCount; i++) results[i] = evalCond(ru.cond[i]);
  if (ru.condCount == 1 || strcmp(ru.logic,"SINGLE")==0) return results[0];
  if (strcmp(ru.logic,"AND")==0) {
    for (int i=0;i<ru.condCount;i++) if(!results[i]) return false;
    return true;
  }
  if (strcmp(ru.logic,"OR")==0) {
    for (int i=0;i<ru.condCount;i++) if(results[i]) return true;
    return false;
  }
  return results[0];
}

void tickRules() {
  unsigned long now = millis();
  bool changed = false;

  for (int i = 0; i < ruleCount; i++) {
    Rule& ru = rules[i];
    if (!ru.enabled) continue;

    bool condMet = evalRule(ru);

    for (int j = 0; j < ru.actionCount; j++) {
      RuleAction& act = ru.actions[j];

      if (act.execAt != 0 && now >= act.execAt) {
        int ri = rIdx(act.target);
        if (ri >= 0) { rState[ri] = (strcmp(act.state,"on")==0); applyRelay(ri); changed=true; }
        act.offAt  = (act.autoOffSec > 0) ? now + (unsigned long)act.autoOffSec*1000UL : 0;
        act.execAt = 0;
      }

      if (act.offAt != 0 && now >= act.offAt) {
        int ri = rIdx(act.target);
        if (ri >= 0 && rState[ri]) { rState[ri]=false; applyRelay(ri); changed=true; }
        act.offAt = 0;
      }
    }

    bool rising  = condMet  && !ru.prevCondMet;
    bool falling = !condMet && ru.prevCondMet;

    if (falling && ru.autoReverse) {
      for (int j = 0; j < ru.actionCount; j++) {
        RuleAction& act = ru.actions[j];
        act.execAt = 0; act.offAt = 0;
        int ri = rIdx(act.target);
        if (ri >= 0) { rState[ri]=(strcmp(act.state,"on")!=0); applyRelay(ri); changed=true; }
      }
    }

    if (rising && (now - ru.lastFired >= (unsigned long)ru.cooldown*1000UL)) {
      ru.lastFired = now;
      for (int j = 0; j < ru.actionCount; j++) {
        RuleAction& act = ru.actions[j];
        act.execAt = 0; act.offAt = 0;
        if (act.delaySec == 0) {
          int ri = rIdx(act.target);
          if (ri >= 0) { rState[ri]=(strcmp(act.state,"on")==0); applyRelay(ri); changed=true; }
          act.offAt = (act.autoOffSec > 0) ? now + (unsigned long)act.autoOffSec*1000UL : 0;
        } else {
          act.execAt = now + (unsigned long)act.delaySec*1000UL;
        }
      }
    }

    ru.prevCondMet = condMet;
  }

  if (changed) { saveState(); broadcast(); }
}

void loadRules() {
  ruleCount = 0;
  File f = LittleFS.open("/rules.json","r");
  if (!f) return;
  DynamicJsonDocument doc(4096);
  if (deserializeJson(doc,f)) { f.close(); return; }
  f.close();
  JsonArray arr = doc["rules"];
  for (JsonObject obj : arr) {
    if (ruleCount >= MAX_RULES) break;
    Rule& ru = rules[ruleCount];
    memset(&ru, 0, sizeof(ru));   // zero all fields including prevCondMet
    ru.id        = obj["id"]          | (uint8_t)(ruleCount+1);
    ru.enabled   = obj["enabled"]     | true;
    ru.cooldown  = obj["cooldown_sec"]| 30;
    ru.autoReverse = obj["auto_reverse"] | false;
    strlcpy(ru.name,  obj["name"]  |"", 32);
    strlcpy(ru.logic, obj["condition"]["logic"] | "SINGLE", 7);

    JsonArray conds = obj["condition"]["conditions"];
    ru.condCount = 0;
    for (JsonObject c : conds) {
      if (ru.condCount >= MAX_CONDS) break;
      strlcpy(ru.cond[ru.condCount].src, c["source"]   | "tmp", 8);
      strlcpy(ru.cond[ru.condCount].op,  c["operator"] | ">",   3);
      ru.cond[ru.condCount].val = c["value"] | 0.0f;
      ru.condCount++;
    }

    ru.actionCount = 0;
    if (obj.containsKey("actions")) {
      JsonArray acts = obj["actions"];
      for (JsonObject a : acts) {
        if (ru.actionCount >= MAX_ACTIONS) break;
        RuleAction& act = ru.actions[ru.actionCount];
        strlcpy(act.target,    a["target"] | "r1", 4);
        strlcpy(act.state,     a["state"]  | "on", 4);
        act.delaySec   = a["delay_sec"]   | 0;
        act.autoOffSec = a["auto_off_sec"]| 0;
        act.execAt = 0; act.offAt = 0;
        ru.actionCount++;
      }
    } else if (obj.containsKey("action")) {

      JsonObject a = obj["action"];
      strlcpy(ru.actions[0].target, a["target"] | "r1", 4);
      strlcpy(ru.actions[0].state,  a["state"]  | "on", 4);
      ru.actions[0].delaySec   = 0;
      ru.actions[0].autoOffSec = obj["auto_off_sec"] | 0;
      ru.actions[0].execAt = 0; ru.actions[0].offAt = 0;
      ru.actionCount = 1;
    }
    if (ru.actionCount == 0 || ru.condCount == 0) continue; // skip invalid
    ruleCount++;
  }
}

void broadcast() {
  StaticJsonDocument<512> doc;
  doc["t"] = "s";
  JsonObject r = doc.createNestedObject("r");
  for (int i=0;i<RELAY_COUNT;i++) r[rIds[i]] = rState[i];
  JsonArray tr = doc.createNestedArray("tr");
  unsigned long now = millis();
  for (int i=0;i<RELAY_COUNT;i++)
    tr.add((rTimerEnd[i]>now) ? (rTimerEnd[i]-now)/1000 : 0);
  doc["su"]  = servoUs;
  doc["ne"]  = neonEff;
  doc["ns"]  = neonSpd;

  if (sTemp != 0 || sHum != 0) { doc["tmp"] = sTemp; doc["hum"] = sHum; }
  if (sDist > 0)  doc["dst"] = sDist;
  if (sLux  >= 0) doc["lux"] = (int)sLux;  // 0-100%
  doc["fh"]  = ESP.getFreeHeap();
  doc["up"]  = millis()/1000;
  doc["rssi"]= WiFi.RSSI();
  doc["l1"]  = lcdLine1;
  doc["l2"]  = lcdLine2;
  doc["lc"]  = lcdCustom;
  doc["lp"]  = lcdPages;
  String out; serializeJson(doc,out);
  ws.broadcastTXT(out);
}

void onWs(uint8_t num, WStype_t type, uint8_t* payload, size_t len) {
  if (type == WStype_CONNECTED) { broadcast(); return; }
  if (type != WStype_TEXT) return;
  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, payload, len)) return;
  const char* a = doc["a"] | "";

  if (!strcmp(a,"relay")) {
    int i = rIdx(doc["id"] | "");
    bool on = doc["v"] | false;

    if (!on && neonActive()) { neonEff=0; stopNeon(); }
    setRelay(i, on);
    broadcast();
  }
  else if (!strcmp(a,"timer"))     { setTimer(rIdx(doc["id"]|""), doc["s"]|0); broadcast(); }
  else if (!strcmp(a,"timer_adj")) { adjTimer(rIdx(doc["id"]|""), doc["delta"]|0); broadcast(); }
  else if (!strcmp(a,"effect")) {
    uint8_t prev = neonEff;
    neonEff = constrain((int)(doc["e"]|0), 0, 17);
    neonSpd = constrain((int)(doc["s"]|5), 1, 10);
    if (neonEff == 0 && prev != 0) stopNeon();
    saveState(); broadcast();
  }
  else if (!strcmp(a,"servo_set")) {
    writeServoUs(doc["us"] | SERVO_CENTER);
    saveState();

  }
  else if (!strcmp(a,"servo_step")) {
    stepServoUs(doc["d"] | 0);

  }
  else if (!strcmp(a,"servo_hold_stop")) {
    saveState(); // save final position when user releases
    broadcast();
  }
  else if (!strcmp(a,"lcd_set")) {
    strlcpy(lcdLine1, doc["l1"] | "", 64);
    strlcpy(lcdLine2, doc["l2"] | "", 64);
    lcdCustom = doc["custom"] | false;
    lcdScroll1 = 0; lcdScroll2 = 0;
    if (!lcdCustom) { lcdWriteLine(0,"                "); lcdWriteLine(1,"                "); }
    saveState();
    broadcast();
  }
  else if (!strcmp(a,"lcd_speed")) {
    lcdScrollMs = constrain((int)(doc["ms"]|400), 80, 2000);
    saveState();
  }
  else if (!strcmp(a,"lcd_pages")) {
    lcdPages = doc["pages"] | 0x07;
    saveState();
  }
  else if (!strcmp(a,"save_rules")) {

  }
}

String mkToken() {
  const char ch[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  String t=""; randomSeed(micros());
  for (int i=0;i<32;i++) t+=ch[random(0,36)];
  return t;
}
bool isAuth() {
  if (!sessionTok.length()) return false;
  if (millis()-sessionAt > SESSION_TTL) { sessionTok=""; return false; }
  String ck = server.header("Cookie");
  int idx = ck.indexOf("rb_s=");
  if (idx<0) return false;
  String tk = ck.substring(idx+5);
  int sep = tk.indexOf(';');
  if (sep>=0) tk=tk.substring(0,sep);
  tk.trim();
  return tk.equals(sessionTok);
}
bool reqAuth() { if (isAuth()) return true; server.send(401,"application/json","{\"ok\":false}"); return false; }

void handleLogin() {
  StaticJsonDocument<128> doc;
  if (deserializeJson(doc, server.arg("plain"))) { server.send(400,"application/json","{}"); return; }
  if (strcmp(doc["password"]|"", LOGIN_PASS)==0) {
    sessionTok = mkToken(); sessionAt = millis();
    bool rem = doc["remember"]|false;
    String ck = "rb_s="+sessionTok+"; Path=/; HttpOnly; SameSite=Strict";
    if (rem) ck += "; Max-Age=2592000";
    server.sendHeader("Set-Cookie", ck);
    server.send(200,"application/json","{\"ok\":true}");
  } else {
    server.send(401,"application/json","{\"ok\":false}");
  }
}
void handleLogout() {
  sessionTok="";
  server.sendHeader("Set-Cookie","rb_s=; Path=/; Max-Age=0");
  server.send(200,"application/json","{\"ok\":true}");
}
void handleAuthCheck() { server.send(isAuth()?200:401,"application/json",isAuth()?"{\"ok\":true}":"{\"ok\":false}"); }

String contentType(const String& f) {
  if (f.endsWith(".html")) return "text/html";
  if (f.endsWith(".css"))  return "text/css";
  if (f.endsWith(".js"))   return "application/javascript";
  if (f.endsWith(".json")) return "application/json";
  return "text/plain";
}
bool serveFile(const String& p) {
  String path = p.endsWith("/") ? p+"index.html" : p;
  if (!LittleFS.exists(path)) return false;
  File f = LittleFS.open(path,"r");
  server.streamFile(f, contentType(path));
  f.close(); return true;
}

void handleStatus() {
  if (!reqAuth()) return;
  StaticJsonDocument<256> doc;
  doc["fh"]  = ESP.getFreeHeap();
  doc["up"]  = millis()/1000;
  doc["rssi"]= WiFi.RSSI();
  doc["ip"]  = WiFi.localIP().toString();
  doc["ver"] = FW_VER;
  String o; serializeJson(doc,o); server.send(200,"application/json",o);
}

void handleGetFile(const char* path, const char* def) {
  if (!reqAuth()) return;
  if (!serveFile(path)) server.send(200,"application/json",def);
}

void handleSaveFile(const char* path) {
  if (!reqAuth()) return;
  File f = LittleFS.open(path,"w");
  if (!f) { server.send(500,"application/json","{\"ok\":false}"); return; }
  f.print(server.arg("plain")); f.close();
  if (strcmp(path,"/rules.json")==0) loadRules(); // hot-reload
  server.send(200,"application/json","{\"ok\":true}");
}

void handleChangePass() {
  if (!reqAuth()) return;
  StaticJsonDocument<128> doc;
  if (deserializeJson(doc,server.arg("plain"))) { server.send(400,"application/json","{}"); return; }
  const char* np = doc["password"]|"";
  if (strlen(np)<6) { server.send(400,"application/json","{\"ok\":false}"); return; }

  StaticJsonDocument<64> cfg; cfg["password"]=np;
  File f=LittleFS.open("/config.json","w");
  if (f) { serializeJson(cfg,f); f.close(); }
  server.send(200,"application/json","{\"ok\":true}");
}

void handleRestart() {
  if (!reqAuth()) return;
  server.send(200,"application/json","{\"ok\":true}");
  delay(300); ESP.restart();
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  for (int i=0; i<50 && WiFi.status()!=WL_CONNECTED; i++) delay(400);
}

void setup() {

  for (int i=0;i<RELAY_COUNT;i++) { pinMode(rPins[i],OUTPUT); digitalWrite(rPins[i],R_OFF); }
  pinMode(PIN_TRIG, OUTPUT); digitalWrite(PIN_TRIG, LOW);
  pinMode(PIN_ECHO, INPUT);

  Wire.begin(PIN_SDA, PIN_SCL);
  lcd.init(); lcd.backlight();
  lcdShow("RoomBox 3.0", "Booting...");

  LittleFS.begin();
  loadState();
  loadRules();

  for (int i=0;i<RELAY_COUNT;i++) applyRelay(i);
  writeServoUs(servoUs);

  connectWiFi();
  lcdShow("IP:", WiFi.localIP().toString().c_str());

  server.collectHeaders("Cookie");

  server.on("/api/login",           HTTP_POST, handleLogin);
  server.on("/api/logout",          HTTP_POST, handleLogout);
  server.on("/api/auth-check",      HTTP_GET,  handleAuthCheck);
  server.on("/api/status",          HTTP_GET,  handleStatus);
  server.on("/api/rules",           HTTP_GET,  []{ handleGetFile("/rules.json","{\"rules\":[]}"); });
  server.on("/api/rules",           HTTP_POST, []{ handleSaveFile("/rules.json"); });
  server.on("/api/devices",         HTTP_GET,  []{ handleGetFile("/devices.json",
    "{\"devices\":["
    "{\"id\":\"r1\",\"name\":\"Relay 1\",\"nameFA\":\"\\u0631\\u0644\\u0647 \\u06f1\"},"
    "{\"id\":\"r2\",\"name\":\"Relay 2\",\"nameFA\":\"\\u0631\\u0644\\u0647 \\u06f2\"},"
    "{\"id\":\"r3\",\"name\":\"Fan\",\"nameFA\":\"\\u067e\\u0646\\u06a9\\u0647\"},"
    "{\"id\":\"r4\",\"name\":\"LED Strip\",\"nameFA\":\"LED Strip\"}"
    "]}"); });
  server.on("/api/devices",         HTTP_POST, []{ handleSaveFile("/devices.json"); });
  server.on("/api/change-password", HTTP_POST, handleChangePass);
  server.on("/api/restart",         HTTP_POST, handleRestart);
  server.onNotFound([]{ if(!serveFile(server.uri())) server.send(404,"text/plain","Not Found"); });

  server.begin();
  ws.begin(); ws.onEvent(onWs);
}

void loop() {
  server.handleClient();
  ws.loop();
  checkTimers();
  tickServo();
  tickNeon();
  tickRules();
  if (millis()-lastBroadcast > 3000) { lastBroadcast=millis(); broadcast(); }

  static unsigned long lastLcdScroll = 0;
  if (lcdCustom) {
    if (millis()-lastLcdScroll > lcdScrollMs) { lastLcdScroll=millis(); tickLcd(); }
  } else {
    if (millis()-lastLcd > 5000) { lastLcd=millis(); tickLcd(); }
  }

  if (sht21St == SHT_IDLE) {
    static unsigned long lastSht = 0;
    if (millis() - lastSht > 4000) { lastSht = millis(); sht21Tick(); }
  } else {
    sht21Tick();
  }

  static unsigned long lastLux = 0;
  if (millis() - lastLux > 500) {
    lastLux = millis();
    sLux = readLDR();
  }

  static unsigned long lastUs = 0;
  if (millis() - lastUs > 150) {
    lastUs = millis();
    float d = readUltrasonic();
    if (d > 0) sDist = d;
  }

  if (millis()-lastWifi > 30000) {
    lastWifi=millis();
    if (WiFi.status()!=WL_CONNECTED) { WiFi.disconnect(); WiFi.begin(WIFI_SSID,WIFI_PASSWORD); }
  }
}
//https://github.com/Alirezagharghi/Room-box
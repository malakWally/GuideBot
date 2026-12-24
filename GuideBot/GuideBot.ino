// ========================= GuideBot - main code =========================
// Libraries (Sketch > Include Library > Manage Libraries):
//   "Adafruit ADXL345"  (also installs "Adafruit Unified Sensor")
// SD, SPI, Wire are built in.
// Upload: battery OFF, Serial Monitor closed. Serial Monitor = 115200.
// Bluetooth backup (9600): send  PERSON,0.9  STAIRS,0.9  CLEAR,0.9
//
// Behaviour:
//  - Switch on -> waits 3 s -> drives forward ONLY while the handle (FSR) is held
//  - Avoids obstacles (turns toward the side with more space)
//  - Tells the user through the vibration motor (patterns below)
//  - Buzzer ONLY in extreme cases (cliff, obstacle < 5 cm), after vibrating first
//  - LED turns on only in darkness

#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_ADXL345_U.h>

// ======================= SETTINGS (change these) =======================
bool USE_IMU         = true;    // ADXL345 on pins 20/21. false = skip it
bool REQUIRE_HANDLE  = true;    // drive only while FSR is pressed

// --- motor direction: if a WHOLE side drives backward, flip it here ---
bool FLIP_LEFT  = false;
bool FLIP_RIGHT = false;

// --- speeds (0-255). Lower = slower ---
int SPEED_NORMAL = 110;
int SPEED_SLOW   = 85;
int SPEED_TURN   = 140;
int KICK         = 180;          // short push so the wheels start together

// --- distances (cm) ---
int SLOW_CM      = 60;           // slow down + start vibrating
int TURN_CM      = 30;           // stop going forward and turn away
int TOO_CLOSE_CM = 5;            // extreme: stop + back up + buzzer
int HEAD_CM      = 100;          // head-level obstacle (0 = head sensor off)

// --- sensor thresholds (calibrate with the Serial Monitor) ---
int FSR_HELD       = 200;        // FSR number when the handle is gripped
int WATER_WET      = 300;        // water number when wet
int CLIFF_NO_FLOOR = HIGH;       // if it says CLIFF on a normal floor, change to LOW
int LDR_DARK       = HIGH;       // if the LED is on in daylight, change to LOW

unsigned long START_DELAY_MS   = 3000;   // wait after switch-on
unsigned long BUZZER_AFTER_MS  = 1000;   // extreme case: vibrate first, buzzer after this
float CAM_MIN_CONF = 0.70;
unsigned long CAM_TIMEOUT_MS = 2000;

// ================================ PINS =================================
const int IN1 = 5, IN2 = 6, IN3 = 10, IN4 = 11;     // MX1508
const int VIB = 7, BUZZ = 8, LED = 9;
const int TRIG_F = 30, ECHO_F = 31;   // front
const int TRIG_L = 32, ECHO_L = 33;   // left
const int TRIG_R = 34, ECHO_R = 35;   // right
const int TRIG_H = 36, ECHO_H = 37;   // head (on the handle)
const int CLIFF_L = 38, CLIFF_R = 39, WATER_PWR = 40;
const int FSR = A0, WATER = A1, LDR = A2, SD_CS = 53;

// ================================ STATES ===============================
enum State { ST_RELEASED, ST_CLIFF, ST_TOO_CLOSE, ST_HEAD, ST_TURN, ST_STAIRS,
             ST_SLOW, ST_PERSON, ST_WET, ST_CLEAR };
const char* NAMES[] = {"RELEASED", "CLIFF", "TOO_CLOSE", "HEAD", "TURN", "STAIRS",
                       "SLOW", "PERSON", "WET", "CLEAR"};
State state = ST_RELEASED, prevState = ST_RELEASED;
unsigned long stateStart = 0;

// =============================== GLOBALS ===============================
Adafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(12345);
bool imuOK = false, sdOK = false;
File logFile;
unsigned long logCount = 0;

long dFront, dLeft, dRight, dHead;
int cliffL, cliffR, waterVal, fsrVal, ldrVal;
float ax = 0, ay = 0, az = 0;

String camLabel = "NONE"; float camConf = 0; unsigned long camTime = 0;
String bufCam = "", bufBT = "";

// ================================ MOTORS ===============================
int curL = 0, curR = 0;

void setSide(int pinA, int pinB, int sp) {
  analogWrite(pinA, sp > 0 ? sp : 0);
  analogWrite(pinB, sp < 0 ? -sp : 0);
}

void drive(int L, int R) {
  L = constrain(L, -255, 255); R = constrain(R, -255, 255);
  if (FLIP_LEFT)  L = -L;
  if (FLIP_RIGHT) R = -R;
  bool starting = (curL == 0 && curR == 0) && (L != 0 || R != 0);
  if (starting) {                                   // kick start
    setSide(IN1, IN2, L > 0 ? KICK : (L < 0 ? -KICK : 0));
    setSide(IN3, IN4, R > 0 ? KICK : (R < 0 ? -KICK : 0));
    delay(120);
  }
  setSide(IN1, IN2, L);
  setSide(IN3, IN4, R);
  curL = L; curR = R;
}

// ========================== VIBRATION PATTERNS =========================
// numbers = ON ms, OFF ms, ON ms, OFF ms ...
const int PAT_NONE[]   = {0};
const int PAT_CLIFF[]  = {700, 150, 200, 700};               // one long + one short
const int PAT_CLOSE[]  = {80, 80};                           // very fast pulses
const int PAT_HEAD[]   = {80, 80, 80, 80, 80, 700};          // 3 quick buzzes
const int PAT_STAIRS[] = {900, 900};                         // 1 long buzz
const int PAT_WATER[]  = {150, 150, 150, 900};               // 2 buzzes
const int PAT_PERSON[] = {40, 400};                          // light taps
int patObst[] = {60, 300};                                   // faster when closer

int vibDur[8]; int vibLen = 0, vibStep = 0, vibId = -1;
bool vibOn = false; unsigned long vibT = 0;

void setPattern(int id, const int* p, int len) {
  if (id == vibId) return;
  vibId = id; vibLen = len;
  for (int i = 0; i < len; i++) vibDur[i] = p[i];
  vibStep = 0; vibT = millis(); vibOn = (len > 0);
}

void updateOutputs(bool buzzerAllowed) {
  if (vibLen == 0) vibOn = false;
  else if (millis() - vibT >= (unsigned long)vibDur[vibStep]) {
    vibStep = (vibStep + 1) % vibLen;
    vibOn = (vibStep % 2 == 0);
    vibT = millis();
  }
  digitalWrite(VIB, vibOn ? HIGH : LOW);
  digitalWrite(BUZZ, (buzzerAllowed && vibOn) ? HIGH : LOW);
}

// =============================== SENSORS ===============================
long dist(int trig, int echo) {
  digitalWrite(trig, LOW);  delayMicroseconds(2);
  digitalWrite(trig, HIGH); delayMicroseconds(10);
  digitalWrite(trig, LOW);
  long t = pulseIn(echo, HIGH, 25000);
  return t == 0 ? 300 : t / 58;            // no echo = far away
}

void readSensors() {
  dFront = dist(TRIG_F, ECHO_F); delay(15);
  dLeft  = dist(TRIG_L, ECHO_L); delay(15);
  dRight = dist(TRIG_R, ECHO_R); delay(15);
  dHead  = (HEAD_CM > 0) ? dist(TRIG_H, ECHO_H) : 300;
  cliffL = digitalRead(CLIFF_L);
  cliffR = digitalRead(CLIFF_R);
  digitalWrite(WATER_PWR, HIGH); delay(5);
  waterVal = analogRead(WATER);
  digitalWrite(WATER_PWR, LOW);
  fsrVal = analogRead(FSR);
  ldrVal = digitalRead(LDR);
  if (imuOK) {
    sensors_event_t e; accel.getEvent(&e);
    ax = e.acceleration.x; ay = e.acceleration.y; az = e.acceleration.z;
  }
}

// ======================= CAMERA / BLUETOOTH LABELS =====================
void parseLine(String line) {
  line.trim();
  int c = line.indexOf(',');
  if (c < 1) return;
  String name = line.substring(0, c); name.toUpperCase();
  float conf = line.substring(c + 1).toFloat();
  if (conf >= CAM_MIN_CONF) { camLabel = name; camConf = conf; camTime = millis(); }
}

void readLabels(Stream& s, String& buf) {
  while (s.available()) {
    char ch = s.read();
    if (ch == '\n') { parseLine(buf); buf = ""; }
    else if (buf.length() < 40) buf += ch;
  }
}

String camNow() { return (millis() - camTime > CAM_TIMEOUT_MS) ? "NONE" : camLabel; }

// ================================ DECIDE ===============================
State decide() {
  String lbl = camNow();
  bool held  = !REQUIRE_HANDLE || fsrVal > FSR_HELD;
  bool cliff = (cliffL == CLIFF_NO_FLOOR) || (cliffR == CLIFF_NO_FLOOR);

  if (!held)                  return ST_RELEASED;   // handle let go: stop
  if (cliff)                  return ST_CLIFF;      // extreme
  if (dFront < TOO_CLOSE_CM)  return ST_TOO_CLOSE;  // extreme
  if (dHead < HEAD_CM)        return ST_HEAD;
  if (dFront < TURN_CM)       return ST_TURN;
  if (lbl == "STAIRS")        return ST_STAIRS;
  if (dFront < SLOW_CM)       return ST_SLOW;
  if (lbl == "PERSON")        return ST_PERSON;
  if (waterVal > WATER_WET)   return ST_WET;
  return ST_CLEAR;
}

// ================================= ACT =================================
void act() {
  bool extreme = false;

  switch (state) {
    case ST_RELEASED:
      drive(0, 0); setPattern(0, PAT_NONE, 0); break;

    case ST_CLIFF:                                   // back up, then stop
      if (prevState != ST_CLIFF) { drive(-SPEED_SLOW, -SPEED_SLOW); delay(400); }
      drive(0, 0); setPattern(1, PAT_CLIFF, 4); extreme = true; break;

    case ST_TOO_CLOSE:                               // back up, then stop
      if (prevState != ST_TOO_CLOSE) { drive(-SPEED_SLOW, -SPEED_SLOW); delay(300); }
      drive(0, 0); setPattern(2, PAT_CLOSE, 2); extreme = true; break;

    case ST_HEAD:
      drive(0, 0); setPattern(3, PAT_HEAD, 6); break;

    case ST_TURN:                                    // turn toward more space
      if (dLeft > dRight) drive(-SPEED_TURN, SPEED_TURN);
      else                drive(SPEED_TURN, -SPEED_TURN);
      patObst[1] = 80; setPattern(4, patObst, 2); vibDur[1] = 80; break;

    case ST_STAIRS:
      drive(0, 0); setPattern(5, PAT_STAIRS, 2); break;

    case ST_SLOW: {                                  // closer = faster pulses
      drive(SPEED_SLOW, SPEED_SLOW);
      int off = map(dFront, TURN_CM, SLOW_CM, 80, 400);
      off = constrain(off, 80, 400);
      setPattern(4, patObst, 2); vibDur[1] = off; break;
    }

    case ST_PERSON:
      drive(SPEED_SLOW, SPEED_SLOW); setPattern(6, PAT_PERSON, 2); break;

    case ST_WET:
      drive(SPEED_SLOW, SPEED_SLOW); setPattern(7, PAT_WATER, 4); break;

    case ST_CLEAR:
      drive(SPEED_NORMAL, SPEED_NORMAL); setPattern(8, PAT_NONE, 0); break;
  }

  // buzzer: extreme cases only, and only after vibrating first
  bool buzzer = extreme && (millis() - stateStart > BUZZER_AFTER_MS);
  updateOutputs(buzzer);

  // LED: only in darkness
  digitalWrite(LED, (ldrVal == LDR_DARK) ? HIGH : LOW);
}

// ================================= LOG =================================
void logData() {
  String line = String(millis()) + "," + dFront + "," + dLeft + "," + dRight + "," + dHead + "," +
                cliffL + "," + cliffR + "," + waterVal + "," + fsrVal + "," + ldrVal + "," +
                String(ax, 2) + "," + String(ay, 2) + "," + String(az, 2) + "," +
                camNow() + "," + String(camConf, 2) + "," + NAMES[state];
  if (sdOK) { logFile.println(line); if (++logCount % 10 == 0) logFile.flush(); }
  Serial.println(line);     // USB
  Serial1.println(line);    // Bluetooth
}

// ================================ SETUP ================================
void setup() {
  Serial.begin(115200);     // USB
  Serial1.begin(9600);      // HC-06 Bluetooth
  Serial2.begin(115200);    // ESP32-CAM
  Serial.println("GuideBot starting...");

  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT); pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT);
  drive(0, 0);
  pinMode(TRIG_F, OUTPUT); pinMode(ECHO_F, INPUT);
  pinMode(TRIG_L, OUTPUT); pinMode(ECHO_L, INPUT);
  pinMode(TRIG_R, OUTPUT); pinMode(ECHO_R, INPUT);
  pinMode(TRIG_H, OUTPUT); pinMode(ECHO_H, INPUT);
  pinMode(CLIFF_L, INPUT); pinMode(CLIFF_R, INPUT);
  pinMode(WATER_PWR, OUTPUT); pinMode(LDR, INPUT);
  pinMode(VIB, OUTPUT); pinMode(BUZZ, OUTPUT); pinMode(LED, OUTPUT);
  pinMode(SD_CS, OUTPUT);

  if (USE_IMU) {
    Wire.begin();
    Wire.setWireTimeout(3000, true);   // never freeze if the I2C wiring is bad
    imuOK = accel.begin();
    if (imuOK) accel.setRange(ADXL345_RANGE_4_G);
  }
  Serial.print("ADXL345: "); Serial.println(imuOK ? "OK" : "OFF");

  sdOK = SD.begin(SD_CS);
  if (sdOK) {
    bool isNew = !SD.exists("LOG.CSV");
    logFile = SD.open("LOG.CSV", FILE_WRITE);
    if (!logFile) sdOK = false;
    else if (isNew) logFile.println("time_ms,us_front,us_left,us_right,us_head,cliff_l,cliff_r,"
                                    "water,fsr,ldr,ax,ay,az,cam_label,cam_conf,state");
  }
  Serial.print("SD:      "); Serial.println(sdOK ? "OK" : "OFF");

  // wait after switch-on, with one short vibration so the user knows it's ready
  delay(START_DELAY_MS);
  digitalWrite(VIB, HIGH); delay(300); digitalWrite(VIB, LOW);
  stateStart = millis();
}

// ================================= LOOP ================================
void loop() {
  readLabels(Serial2, bufCam);   // camera
  readLabels(Serial1, bufBT);    // Bluetooth backup
  readSensors();
  prevState = state;
  state = decide();
  if (state != prevState) stateStart = millis();
  act();
  logData();
}

#include "LGFX_Setup.h" // Your existing, working configuration file
#include <Keypad.h>
#include <Preferences.h>
#include <time.h>
#include <WiFi.h>
#include <WiFiManager.h>

#define ROW_NUM     4
#define COLUMN_NUM  4

int sec_ntp, minute_ntp, hour_ntp, day_ntp, month_ntp;

Preferences preferences;
char keys[ROW_NUM][COLUMN_NUM] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', '\0'},
  {'7', '8', '9', '\b'},
  {'\0', '0', '#', '\r'}
};



// --- Application Variables ---
enum AppPage { MAIN_MENU, DISPENSE, ALARM };
AppPage currentPage = MAIN_MENU;

//Wifi Class
WiFiManager wm;


// NTP CONFIG
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 28800;
const int   daylightOffset_sec = 0;

// DISPENSE
int selectedVolume = 0;       // Current volume selected (5-30)
float dispenseProgress = 0.0; // 0.0 to 1.0 (0% to 100%)
unsigned long lastFrameTime = 0;
unsigned long lastHour = 0;

struct Pump {
  uint8_t pin;
  bool isActive;
  int targetVolume;
  float progress;
  unsigned long lastTick;
  int barX;
  int barY;
};



bool touched;
int32_t touchX, touchY;

//RESERVED PINS
const uint8_t PUMP1_PIN = 4;
const uint8_t PUMP2_PIN = 35;
Pump pump1 = {PUMP1_PIN, false, 0, 0.0, 0, 30, 260};
Pump pump2 = {PUMP2_PIN, false, 0, 0.0, 0, 310, 260};
const uint8_t WATERSENSOR_PIN[2] = {5, 36};
const uint8_t BUZZER_PIN = 47;
const uint8_t WATERSENSOR_OUTPUT[2] = {37, 38};
byte rowPins[ROW_NUM] = {6, 7, 15, 16}; 
byte colPins[COLUMN_NUM] = {17, 18, 8, 3};


Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROW_NUM, COLUMN_NUM);
//ALARM
char inputTime[5] = "";
int inputIdx = 0;
bool isPM = false;
unsigned long pressStartTime = 0;
bool isPressingResetBtn = false;
short savedHour[2] = {-1, -1};
short savedMinute[2] = {-1, -1};
int currentAlarmIndex = 0;


// Button Coordinates (Simple bounding boxes)
// Format: {x, y, w, h}
const int VOL_BTNS[6][4] = {
  {30,  70,  120, 50}, // 5ml
  {180, 70,  120, 50}, // 10ml
  {330, 70,  120, 50}, // 15ml
  {30,  140, 120, 50}, // 20ml
  {180, 140, 120, 50}, // 25ml
  {330, 140, 120, 50}  // 30ml
};
const int BTN_BACK[4] = {10, 5, 80, 40};
const int BTN_DISPENSE[4] = {140, 70, 200, 60};
const int BTN_ALARM[4] = {140, 160, 200, 60};
const int BTN_ALARM_SWITCH[4] = {300, 5, 140, 40};
const int BTN_START[4] = {30,  220, 180, 60};
const int BTN_STOP[4]  = {270, 220, 180, 60};
const int BTN_START_P1[4] = {30,  220, 140, 60};
const int BTN_STOP_P1[4]  = {30,  285, 140, 30};
const int BTN_START_P2[4] = {310, 220, 140, 60};
const int BTN_STOP_P2[4]  = {310, 285, 140, 30};
const int BTN_OK[4]    = {160, 200, 160, 60}; // Popup OK button

void drawMainMenuPage();
void drawDispensePage();
void drawAlarmPage();
void updateAlarmDisplay();
void showAlarmSavedPopup(short h, short m);
void alarmLoadedPopUp(const char* label, short savedHr, short savedMin);
void updatePump(Pump &p, int progressBarX, int progressBarY);
void drawProgressBar(int x, int y, float percentage, uint16_t color);

// --- Drawing Helper Functions ---
void drawHeader(const char* title) {
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0, 480, 50, 0x001555); // Dark Blue Header
  tft.setTextColor(TFT_WHITE, 0x001555);
  tft.setTextSize(2);
  tft.setTextDatum(middle_center);
  tft.drawString(title, 240, 25);
}

void drawButton(const int btn[4], const char* label, uint16_t color, bool active) {
  if (active) {
    tft.fillRoundRect(btn[0], btn[1], btn[2], btn[3], 8, color);
    tft.drawRoundRect(btn[0], btn[1], btn[2], btn[3], 8, TFT_WHITE);
    tft.setTextColor(TFT_WHITE, color);
  } else {
    tft.fillRoundRect(btn[0], btn[1], btn[2], btn[3], 8, TFT_BLACK);
    tft.drawRoundRect(btn[0], btn[1], btn[2], btn[3], 8, color);
    tft.setTextColor(color, TFT_BLACK);
  }
  tft.setTextDatum(middle_center);
  tft.drawString(label, btn[0] + (btn[2]/2), btn[1] + (btn[3]/2));
}

void drawMainMenuPage() {
  drawHeader("Main Menu");
  tft.setTextSize(3);
  drawButton(BTN_DISPENSE, "Dispense", TFT_DARKGREY, true);
  drawButton(BTN_ALARM, "Alarm", TFT_DARKGREY, true);
}
void startPump(Pump &p) {
  if (selectedVolume <= 0) return;
  p.targetVolume = selectedVolume;
  p.isActive = true;
  p.lastTick = millis();
  digitalWrite(p.pin, HIGH);
  switch(p.pin) {
    case PUMP1_PIN: drawProgressBar(30, 260, pump1.progress, TFT_GREEN); break;
    case PUMP2_PIN: drawProgressBar(310, 260, pump2.progress, TFT_ORANGE); break;
  }
    
}
void stopPump(Pump &p) {
  clearProgressBar(p.barX, p.barY);
  p.isActive = false;
  p.progress = 0;
  p.lastTick = 0;
  p.targetVolume = 0;
  digitalWrite(p.pin, LOW);
  switch(p.pin) {
    case PUMP1_PIN: drawButton(BTN_START_P1, "PUMP 1", TFT_GREEN, true); break;
    case PUMP2_PIN: drawButton(BTN_START_P2, "PUMP 2", TFT_ORANGE, true); break;
  }
}
void updatePump(Pump &p) {
  if (!p.isActive) return;
  if (millis() - p.lastTick > 10) {
    p.lastTick = millis();
    // change 0.0027
    // Formula:
    // INCREMENT = (10ms / time of 5ML in milliseconds) x (5 (ml) / selected volume)
    float increment = 0.0027 * (5.0 / (float)p.targetVolume);
    p.progress += increment;
    if (currentPage == DISPENSE)
      drawProgressBar(p.barX, p.barY, p.progress, (p.pin == PUMP1_PIN) ? TFT_GREEN : TFT_ORANGE);
    if (p.progress >= 1.0) {
      stopPump(p);
    }
  }
}
void drawDispensePage() {
  drawHeader("DISPENSE");
  drawButton(BTN_BACK, "Back", TFT_DARKGREY, true);

  // Volume Buttons
  tft.setTextSize(2); // Reset size for button drawing logic
  char label[10];
  for (int i = 0; i < 6; i++) {
    int val = (i + 1) * 5;
    sprintf(label, "%dml", val);
    // Highlight if this volume is selected
    drawButton(VOL_BTNS[i], 
               label, (selectedVolume == val) ? TFT_CYAN : TFT_DARKGREY, (selectedVolume == val));
  }

  // Pump 1 Controls (Left)
  drawButton(BTN_START_P1, "PUMP 1", TFT_GREEN, true);
  drawButton(BTN_STOP_P1, "STOP 1", TFT_RED, true);
  
  // Pump 2 Controls (Right)
  drawButton(BTN_START_P2, "PUMP 2", TFT_ORANGE, true);
  drawButton(BTN_STOP_P2, "STOP 2", TFT_RED, true);
  
  // Draw empty bars initially
}

void drawAlarmPage() {
  short h = savedHour[currentAlarmIndex];
  short m = savedMinute[currentAlarmIndex];
  if (h != -1 && m != -1) {
    int displayH = savedHour[currentAlarmIndex];
    isPM = (h >= 12);
    if (h == 0)
      displayH = 12;
    else if (h > 12)
      displayH -= 12;
    sprintf(inputTime, "%02d%02d", displayH, m);
    inputIdx = 4;
  } else {
    inputIdx = 0;
    isPM = false;
    memset(inputTime, 0, sizeof(inputTime));
  }
  switch(currentAlarmIndex) {
    case 0 : drawHeader("ALARM 1"); break;
    case 1 : drawHeader("ALARM 2"); break;
  }
  char switchLabel[15];
  sprintf(switchLabel, "EDIT: #%d", currentAlarmIndex + 1);
  drawButton(BTN_ALARM_SWITCH, switchLabel, TFT_BLUE, true);
  drawButton(BTN_BACK, "Back", TFT_DARKGREY, true);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.setTextSize(2);
  tft.setTextDatum(middle_center);
  tft.drawString("Enter Time (HHMM)", 240, 80);
  tft.drawRoundRect(140, 100, 200, 80, 10, TFT_WHITE);
  tft.setTextSize(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("[A] AM/PM", 90, 220);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("[C] Bksp", 240, 220);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("[D] Save", 390, 220);
  updateAlarmDisplay();
}

void updateAlarmDisplay() {
  tft.fillRoundRect(142, 102, 196, 76, 10, TFT_BLACK);
  char displayStr[9] = "--:-- AM";
  for (int i = 0; i < inputIdx; i++) {
    int displayPos = (i >= 2) ? i + 1 : i;
    displayStr[displayPos] = inputTime[i];
  }
  if (isPM)
    displayStr[6] = 'P';
  else
    displayStr[6] = 'A';
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextSize(4);
  tft.setTextDatum(middle_center);
  tft.drawString(displayStr, 240, 140);
}
void loadAlarmTime() {
  preferences.begin("dispenser", true);
  savedHour[0] = preferences.getShort("almH0", -1);
  savedMinute[0] = preferences.getShort("almM0", -1);

  savedHour[1] = preferences.getShort("almH1", -1);
  savedMinute[1] = preferences.getShort("almM1", -1);
  
  preferences.end();
  
  Serial.printf("Loaded A1: %d:%d, A2: %d:%d\n", 
    savedHour[0], savedMinute[0], savedHour[1], savedMinute[1]);
}
void saveAlarmTime(char* time, bool isPM) {
  if (strlen(time) < 4) {
    int w = 260, h_box = 120;
    int x = (480 - w) / 2;
    int y = (320 - h_box) / 2;

    tft.fillRoundRect(x, y, w, h_box, 15, TFT_RED);
    tft.drawRoundRect(x, y, w, h_box, 15, TFT_WHITE);

    tft.setTextColor(TFT_WHITE, TFT_RED);
    tft.setTextSize(2);
    tft.setTextDatum(middle_center);
    tft.drawString("INVALID TIME!", 240, y + 40);
    
    tft.setTextSize(1);
    tft.drawString("Please enter 4 digits", 240, y + 80);
    
    delay(1000);
    drawAlarmPage();
    return;
  }
  int tempH = (time[0] - '0') * 10 + (time[1] - '0');
  int tempM = (time[2] - '0') * 10 + (time[3] - '0');

  if (!isPM && tempH == 12) {
    tempH = 0; 
  } else if (isPM && tempH < 12) {
    tempH += 12;
  }

  // 3. Update global variables (Cast to short)
  savedHour[currentAlarmIndex] = (short)tempH;
  savedMinute[currentAlarmIndex] = (short)tempM;
  char keyH[6], keyM[6];
  sprintf(keyH, "almH%d", currentAlarmIndex);
  sprintf(keyM, "almM%d", currentAlarmIndex);

  preferences.begin("dispenser", false);
  preferences.putShort(keyH, savedHour[currentAlarmIndex]);
  preferences.putShort(keyM, savedMinute[currentAlarmIndex]);
  preferences.end();
  showAlarmSavedPopup(savedHour[currentAlarmIndex], savedMinute[currentAlarmIndex]);
}
void showAlarmSavedPopup(short h, short m) {
  // 1. Define Popup Size (Centered on 480x320 screen)
  int w = 260;
  int h_box = 120;
  int x = (480 - w) / 2; // Centered X
  int y = (320 - h_box) / 2; // Centered Y

  // 2. Draw "Success" Box (Dark Green Background)
  tft.fillRoundRect(x, y, w, h_box, 15, TFT_DARKGREEN);
  tft.drawRoundRect(x, y, w, h_box, 15, TFT_WHITE);

  // 3. Draw Header Text
  tft.setTextColor(TFT_WHITE, TFT_DARKGREEN);
  tft.setTextSize(2);
  tft.setTextDatum(middle_center);
  tft.drawString("ALARM SAVED!", 240, y + 30); // 240 is screen center X

  // 4. Format Time String (e.g. "02:30 PM")
  bool isPM = (h >= 12);
  int displayH = h;
  if (h == 0) displayH = 12;
  else if (h > 12) displayH -= 12;

  char timeStr[15];
  sprintf(timeStr, "%02d:%02d %s", displayH, m, isPM ? "PM" : "AM");

  // 5. Draw Time
  tft.setTextSize(3);
  tft.drawString(timeStr, 240, y + 80);

  // 6. Pause & Restore
  delay(1500); // Show for 1.5 seconds
  drawAlarmPage(); // Redraw the alarm page behind it
}
void drawProgressBar(int x, int y, float percentage, uint16_t color) {
  int w = 140; // Width of bar
  int h = 15;
  tft.drawRect(x-2, y-2, w+4, h+4, TFT_WHITE);
  int fillWidth = (int)(w * percentage);
  tft.fillRect(x, y, fillWidth, h, color);
  tft.fillRect(x + fillWidth, y, w - fillWidth, h, TFT_BLACK);
}
void clearProgressBar(int x, int y) {
  int w = 140; 
  int h = 15;
  // Overwrite the bar and its border with Black
  tft.fillRect(x - 2, y - 2, w + 5, h + 5, TFT_BLACK);
}
void showPopup() {
  // Semi-transparent overlay simulation (just drawing a box over UI)
  tft.fillRoundRect(100, 80, 280, 200, 10, 0x2124); // Dark Grey background
  tft.drawRoundRect(100, 80, 280, 200, 10, TFT_WHITE);
  
  tft.setTextColor(TFT_WHITE, 0x2124);
  tft.setTextSize(2);
  tft.setTextDatum(middle_center);
  tft.drawString("MEDICINE", 240, 130);
  tft.drawString("READY!", 240, 160);

  // Draw OK Button

  tft.fillRoundRect(BTN_OK[0], BTN_OK[1], BTN_OK[2], BTN_OK[3], 8, TFT_BLUE);
  tft.setTextColor(TFT_WHITE, TFT_BLUE);
  tft.drawString("OK", 240, 230);
}

// --- Main Setup & Loop ---
void timeSync() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Skipping Time Sync: No WiFi.");
    return; 
  }
  struct tm currentTime;
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  if (getLocalTime(&currentTime, 5000)) {
    month_ntp = currentTime.tm_mon;
    day_ntp = currentTime.tm_mday;
    hour_ntp = currentTime.tm_hour;
    minute_ntp = currentTime.tm_min;
    sec_ntp = currentTime.tm_sec;
  } else {
    Serial.println(" OFFLINE ");
  }
  Serial.printf("Today: %02d-%02d Synced Time: %02d:%02d\n", month_ntp, day_ntp, hour_ntp, minute_ntp);
}
void getCurrentTime() {
  if (WiFi.status() != WL_CONNECTED) return;
  struct tm currentTime;
  if (getLocalTime(&currentTime, 5000)) {
    hour_ntp = currentTime.tm_hour;
    minute_ntp = currentTime.tm_min;
    sec_ntp = currentTime.tm_sec;
  }
}
void setup() {
  Serial.begin(115200);
  delay(3000);
  pinMode(PUMP1_PIN, OUTPUT);
  pinMode(PUMP2_PIN, OUTPUT);
  digitalWrite(PUMP1_PIN, LOW);
  digitalWrite(PUMP2_PIN, LOW);
  for (int i = 0; i < 2; i++) {
    pinMode(WATERSENSOR_PIN[i], INPUT);
    pinMode(WATERSENSOR_OUTPUT[i], OUTPUT);
    
    digitalWrite(WATERSENSOR_OUTPUT[i], LOW);
  }
  
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  tft.init();
  tft.setRotation(1);
  tft.setBrightness(255);
  uint16_t calData[] = { 239, 3926, 233, 265, 3856, 3896, 3714, 308 };
  tft.setTouchCalibrate(calData);
  loadAlarmTime();
  drawMainMenuPage();
  bool res = wm.autoConnect("ESP32S3-WIFI-PORTAL", "MyP@$sword");
  if (!res)
    Serial.println("Failed to connect");
  else {
    Serial.println("Connected to Wifi");
    timeSync();
  }
  wm.setConfigPortalTimeout(180);
}

void dispenseLoop() {
  bool isBackBtn = buttonPressed(BTN_BACK);
  if (isBackBtn) {
    currentPage = MAIN_MENU;
    drawMainMenuPage();
    return;
  }
  if (touched) {
    for (int i = 0; i < 6; i++) {
      if (touchX > VOL_BTNS[i][0] && touchX < VOL_BTNS[i][0] + VOL_BTNS[i][2] &&
        touchY > VOL_BTNS[i][1] && touchY < VOL_BTNS[i][1] + VOL_BTNS[i][3]) {

        selectedVolume = (i + 1) * 5;
        char label[10];
        for (int k = 0; k < 6; k++) {
          int val = (k + 1) * 5;
          sprintf(label, "%dml", val);
          drawButton(VOL_BTNS[k], 
                      label, (selectedVolume == val) ? TFT_CYAN : TFT_DARKGREY, (selectedVolume == val));
        }
        delay(150);
      }
    }
  }
  bool isStartPump1 = buttonPressed(BTN_START_P1);
  bool isStartPump2 = buttonPressed(BTN_START_P2);
  if (isStartPump1) {
    startPump(pump1);
    delay(200);
  }
  if (isStartPump2) {
    startPump(pump2);
    delay(200);
  }
  bool isStopPump1 = buttonPressed(BTN_STOP_P1);
  bool isStopPump2 = buttonPressed(BTN_STOP_P2);
  if (isStopPump1) {
    stopPump(pump1);
    delay(200);
  }
  if (isStopPump2) {
    stopPump(pump2);
    delay(200);
  }
}
void mainMenuLoop() {
  bool isDispense = buttonPressed(BTN_DISPENSE);
  bool isAlarm = buttonPressed(BTN_ALARM);
  if (isDispense) {
    currentPage = DISPENSE;
    drawDispensePage();
  }
  if (isAlarm) {
    currentPage = ALARM;
    drawAlarmPage();
  }
}
void alarmLoop(char key) {
  bool isBackBtn = buttonPressed(BTN_BACK);
  if (isBackBtn) {
    currentPage = MAIN_MENU;
    drawMainMenuPage();
    return;
  }
  if (buttonPressed(BTN_ALARM_SWITCH)) {
    currentAlarmIndex = (currentAlarmIndex == 0) ? 1 : 0;
    drawAlarmPage(); // Redraw with new alarm data
    delay(200); // Debounce touch
    return;
  }
  switch(key) {
    case 'A':
      isPM = !isPM;
      updateAlarmDisplay();
      break;
    case '0' ... '9':
      if (inputIdx >= 4) break;
      if (inputIdx == 0 && key > '1') break;
      if (inputIdx == 1 && key > '2') break;
      if (inputIdx == 2 && key > '5') break;
      inputTime[inputIdx] = key;
      inputIdx++;
      inputTime[inputIdx] = '\0';
      updateAlarmDisplay();
      break;
    case '\b':
      if (inputIdx > 0) {
        inputIdx--;
        inputTime[inputIdx] = '\0';
        updateAlarmDisplay();
      }
      break;
    case '\r':
      saveAlarmTime(inputTime, isPM);
      break;
  }
}
bool buttonPressed(const int btn[4]) {
  if (!touched) return false;
  if (touchX >= btn[0] && touchX <= (btn[0] + btn[2]) &&
      touchY >= btn[1] && touchY <= (btn[1] + btn[3])) {
        return true;
      }
    return false;
}
void resetWifiCreds() {
  if (!isPressingResetBtn) {
    pressStartTime = millis();
    isPressingResetBtn = true;
  } else {
    unsigned long duration = millis() - pressStartTime;
    if (duration > 5000) {
      Serial.println("!!! WIFI RESETTING !!!");
      wm.resetSettings();
      isPressingResetBtn = false;
      ESP.restart();
    }
  }
}

void loop() {
  touched = tft.getTouch(&touchX, &touchY);
  char currentKey = keypad.getKey();
  switch(currentPage) {
    case MAIN_MENU: mainMenuLoop(); break;
    case DISPENSE:  dispenseLoop(); break;
    case ALARM:     alarmLoop(currentKey);    break;
  }
  updatePump(pump1);  
  updatePump(pump2);
  getCurrentTime();
  bool alarm1 = savedHour[0] != -1 && hour_ntp == savedHour[0] && minute_ntp == savedMinute[0] && sec_ntp < 15;
  bool alarm2 = savedHour[1] != -1 && hour_ntp == savedHour[1] && minute_ntp == savedMinute[1] && sec_ntp < 15;
  if (alarm1 || alarm2) {
    digitalWrite(BUZZER_PIN, HIGH);
  }
  else
    digitalWrite(BUZZER_PIN, LOW);
  if (millis() - lastHour > 3600000) {
    lastHour = millis();
    timeSync();
  }
  while (currentKey == '#') {
    resetWifiCreds();
  }
  int sensorValue[2] = {digitalRead(WATERSENSOR_PIN[0]), digitalRead(WATERSENSOR_PIN[1])};
  if (sensorValue[0] == HIGH)
    digitalWrite(WATERSENSOR_OUTPUT[0], HIGH);
  else
    digitalWrite(WATERSENSOR_OUTPUT[0], LOW);
  if (sensorValue[1] == HIGH)
    digitalWrite(WATERSENSOR_OUTPUT[1], HIGH);
  else
    digitalWrite(WATERSENSOR_OUTPUT[1], LOW);
}
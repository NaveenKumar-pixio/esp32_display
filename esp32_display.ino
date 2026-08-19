/*
  MediBot — ESP32-S3 Display Firmware
  2-inch ST7789 TFT display
  Shows animated eyes + emotions + vitals

  Wiring:
    TFT_CS   → GPIO 15
    TFT_DC   → GPIO 2
    TFT_RST  → GPIO 4
    TFT_MOSI → GPIO 23
    TFT_SCLK → GPIO 18
    TFT_BL   → GPIO 35
    UART RX  → GPIO 16  (from Pi TX)
    UART TX  → GPIO 17  (to Pi RX)

  Libraries needed (install via Arduino Library Manager):
    - TFT_eSPI  (by Bodmer)
    - Configure User_Setup.h in TFT_eSPI for ST7789 240x320

  In TFT_eSPI/User_Setup.h, set:
    #define ST7789_DRIVER
    #define TFT_WIDTH  240
    #define TFT_HEIGHT 240   (or 320 for 2.0")
    #define TFT_MOSI   23
    #define TFT_SCLK   18
    #define TFT_CS     15
    #define TFT_DC     2
    #define TFT_RST    4
    #define TFT_BL     35
*/

#include <TFT_eSPI.h>
#include <SPI.h>

// ──────────────────────────────────────────────
// DISPLAY & UART
// ──────────────────────────────────────────────
TFT_eSPI tft = TFT_eSPI();
#define SERIAL_PI Serial1        // UART1 for Pi communication
#define BAUD_PI   9600
#define BL_PIN    35

// ──────────────────────────────────────────────
// SCREEN DIMENSIONS
// ──────────────────────────────────────────────
#define SCR_W     240
#define SCR_H     240

// ──────────────────────────────────────────────
// COLORS (16-bit RGB565)
// ──────────────────────────────────────────────
#define C_BG       0x0000   // Black background
#define C_WHITE    0xFFFF
#define C_EYE      0xFFFF   // Eye white
#define C_PUPIL    0x001F   // Blue pupil
#define C_BLINK    0x0000   // Same as background (for blink)
#define C_HAPPY    0x07E0   // Green
#define C_WARN     0xFD20   // Orange
#define C_RED      0xF800
#define C_BLUE     0x001F
#define C_CYAN     0x07FF
#define C_YELLOW   0xFFE0
#define C_GRAY     0x7BEF
#define C_THINKING 0xFD20

// ──────────────────────────────────────────────
// EYE POSITIONS
// ──────────────────────────────────────────────
#define EYE_L_X   75
#define EYE_R_X   165
#define EYE_Y     115
#define EYE_R     38    // outer radius
#define PUPIL_R   14    // pupil radius

// ──────────────────────────────────────────────
// STATE
// ──────────────────────────────────────────────
enum Mode { IDLE, HAPPY, THINKING, SURPRISED, VITALS };
Mode  currentMode    = IDLE;
Mode  prevMode       = IDLE;
bool  blinkState     = false;
unsigned long lastBlink   = 0;
unsigned long blinkDelay  = 3000;  // ms between blinks
unsigned long lastFrame   = 0;
int   animFrame      = 0;

// Vitals data
String vHR   = "--";
String vSpO2 = "--";
String vTemp = "--";

// ──────────────────────────────────────────────
// HELPERS
// ──────────────────────────────────────────────
void drawRoundedEye(int cx, int cy, int r, uint16_t color, bool filled = true) {
  if (filled)
    tft.fillCircle(cx, cy, r, color);
  else
    tft.drawCircle(cx, cy, r, color);
}

void drawPupil(int eyeCX, int eyeCY, int offX, int offY, uint16_t color) {
  tft.fillCircle(eyeCX + offX, eyeCY + offY, PUPIL_R, color);
  // Shine dot
  tft.fillCircle(eyeCX + offX + 5, eyeCY + offY - 5, 4, C_WHITE);
}

void clearScreen() {
  tft.fillScreen(C_BG);
}

// ──────────────────────────────────────────────
// EYE RENDERERS
// ──────────────────────────────────────────────
void drawIdleEyes(bool blink = false) {
  tft.fillScreen(C_BG);

  if (blink) {
    // Draw horizontal blink lines
    tft.fillRoundRect(EYE_L_X - EYE_R, EYE_Y - 5, EYE_R * 2, 10, 5, C_WHITE);
    tft.fillRoundRect(EYE_R_X - EYE_R, EYE_Y - 5, EYE_R * 2, 10, 5, C_WHITE);
  } else {
    // Full open eyes
    drawRoundedEye(EYE_L_X, EYE_Y, EYE_R, C_WHITE);
    drawRoundedEye(EYE_R_X, EYE_Y, EYE_R, C_WHITE);
    drawPupil(EYE_L_X, EYE_Y, 0, 0, C_PUPIL);
    drawPupil(EYE_R_X, EYE_Y, 0, 0, C_PUPIL);
  }

  // Label
  tft.setTextColor(C_GRAY);
  tft.setTextSize(1);
  tft.drawString("MediBot", SCR_W / 2 - 25, SCR_H - 20);
}

void drawHappyEyes() {
  tft.fillScreen(C_BG);

  // Happy = half-moon shaped eyes (top half of circle filled, bottom clipped)
  // Simulate by drawing full circle and covering bottom with bg
  drawRoundedEye(EYE_L_X, EYE_Y + 8, EYE_R, C_WHITE);
  tft.fillRect(EYE_L_X - EYE_R - 2, EYE_Y + 8, EYE_R * 2 + 4, EYE_R + 5, C_BG);
  drawRoundedEye(EYE_R_X, EYE_Y + 8, EYE_R, C_WHITE);
  tft.fillRect(EYE_R_X - EYE_R - 2, EYE_Y + 8, EYE_R * 2 + 4, EYE_R + 5, C_BG);

  // Pupils looking up
  drawPupil(EYE_L_X, EYE_Y - 4, 0, -8, C_PUPIL);
  drawPupil(EYE_R_X, EYE_Y - 4, 0, -8, C_PUPIL);

  // Happy smile
  tft.drawArc(SCR_W / 2, EYE_Y + 55, 30, 22, 20, 160, C_HAPPY, C_BG);

  // Label
  tft.setTextColor(C_HAPPY);
  tft.setTextSize(1);
  tft.drawString(":)  Happy!", SCR_W / 2 - 28, SCR_H - 22);
}

void drawThinkingEyes(int frame) {
  tft.fillScreen(C_BG);

  // Animate pupils looking left-right slowly
  int offX = (frame % 3 == 0) ? -10 : (frame % 3 == 1) ? 0 : 10;
  int offY = -4;

  drawRoundedEye(EYE_L_X, EYE_Y, EYE_R, C_WHITE);
  drawRoundedEye(EYE_R_X, EYE_Y, EYE_R, C_WHITE);
  drawPupil(EYE_L_X, EYE_Y, offX, offY, C_THINKING);
  drawPupil(EYE_R_X, EYE_Y, offX, offY, C_THINKING);

  // Thinking dots
  int dotY = SCR_H - 30;
  for (int i = 0; i < 3; i++) {
    uint16_t col = (i == (frame % 3)) ? C_THINKING : C_GRAY;
    tft.fillCircle(SCR_W / 2 - 20 + i * 20, dotY, 5, col);
  }

  tft.setTextColor(C_THINKING);
  tft.setTextSize(1);
  tft.drawString("Thinking...", SCR_W / 2 - 32, SCR_H - 20);
}

void drawSurprisedEyes() {
  tft.fillScreen(C_BG);

  // Wide open eyes, larger
  drawRoundedEye(EYE_L_X, EYE_Y, EYE_R + 8, C_WHITE);
  drawRoundedEye(EYE_R_X, EYE_Y, EYE_R + 8, C_WHITE);
  // Pupils small and center
  drawPupil(EYE_L_X, EYE_Y, 0, 0, C_RED);
  drawPupil(EYE_R_X, EYE_Y, 0, 0, C_RED);

  // Eyebrows raised
  tft.drawLine(EYE_L_X - 20, EYE_Y - 55, EYE_L_X + 20, EYE_Y - 65, C_WHITE);
  tft.drawLine(EYE_R_X - 20, EYE_Y - 65, EYE_R_X + 20, EYE_Y - 55, C_WHITE);

  // Open mouth
  tft.drawCircle(SCR_W / 2, EYE_Y + 60, 15, C_WHITE);

  tft.setTextColor(C_RED);
  tft.setTextSize(1);
  tft.drawString("!  Alert!", SCR_W / 2 - 24, SCR_H - 22);
}

void drawVitalsScreen() {
  tft.fillScreen(C_BG);

  // Header
  tft.setTextColor(C_CYAN);
  tft.setTextSize(2);
  tft.drawString("VITALS", SCR_W / 2 - 42, 10);
  tft.drawLine(10, 32, SCR_W - 10, 32, C_CYAN);

  // Heart Rate
  tft.setTextColor(C_RED);
  tft.setTextSize(1);
  tft.drawString("Heart Rate", 15, 48);
  tft.setTextSize(3);
  tft.setTextColor(C_WHITE);
  tft.drawString(vHR, 15, 65);
  tft.setTextSize(1);
  tft.setTextColor(C_GRAY);
  tft.drawString("bpm", 15 + vHR.length() * 18 + 4, 78);

  // SpO2
  tft.setTextColor(C_BLUE);
  tft.setTextSize(1);
  tft.drawString("SpO2", 15, 105);
  tft.setTextSize(3);
  tft.setTextColor(C_WHITE);
  tft.drawString(vSpO2, 15, 120);
  tft.setTextSize(1);
  tft.setTextColor(C_GRAY);
  tft.drawString("%", 15 + vSpO2.length() * 18 + 4, 133);

  // Temperature
  tft.setTextColor(C_YELLOW);
  tft.setTextSize(1);
  tft.drawString("Temperature", 15, 160);
  tft.setTextSize(2);
  tft.setTextColor(C_WHITE);
  tft.drawString(vTemp + " C", 15, 175);

  // Divider and footer
  tft.drawLine(10, 205, SCR_W - 10, 205, C_GRAY);
  tft.setTextColor(C_GRAY);
  tft.setTextSize(1);
  tft.drawString("MediBot Vitals", SCR_W / 2 - 40, 215);

  // Mini face
  tft.fillCircle(SCR_W - 30, 20, 12, C_CYAN);
  tft.fillCircle(SCR_W - 35, 17, 3, C_BG);
  tft.fillCircle(SCR_W - 25, 17, 3, C_BG);
  tft.drawLine(SCR_W - 36, 24, SCR_W - 24, 24, C_BG);
}

// ──────────────────────────────────────────────
// PARSE VITALS STRING FROM PI
// Example: "VITALS:HR 85 SpO2 97 Temp 36.8"
// ──────────────────────────────────────────────
void parseVitals(String msg) {
  // Strip "VITALS:"
  String data = msg.substring(7);  // "HR 85 SpO2 97 Temp 36.8"
  data.trim();

  // Parse HR
  int hrIdx = data.indexOf("HR ");
  if (hrIdx >= 0) {
    int start = hrIdx + 3;
    int end   = data.indexOf(' ', start);
    vHR = (end >= 0) ? data.substring(start, end) : data.substring(start);
  }

  // Parse SpO2
  int spo2Idx = data.indexOf("SpO2 ");
  if (spo2Idx >= 0) {
    int start = spo2Idx + 5;
    int end   = data.indexOf(' ', start);
    vSpO2 = (end >= 0) ? data.substring(start, end) : data.substring(start);
  }

  // Parse Temp
  int tempIdx = data.indexOf("Temp ");
  if (tempIdx >= 0) {
    int start = tempIdx + 5;
    int end   = data.indexOf(' ', start);
    vTemp = (end >= 0) ? data.substring(start, end) : data.substring(start);
  }

  Serial.printf("[VITALS] HR=%s SpO2=%s Temp=%s\n",
                vHR.c_str(), vSpO2.c_str(), vTemp.c_str());
}

// ──────────────────────────────────────────────
// SETUP
// ──────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  // Backlight ON
  pinMode(BL_PIN, OUTPUT);
  digitalWrite(BL_PIN, HIGH);

  // TFT init
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(C_BG);
  tft.setTextFont(2);
  tft.setTextDatum(TL_DATUM);

  // UART from Pi (Serial1)
  Serial1.begin(BAUD_PI, SERIAL_8N1, 16, 17);  // RX=16, TX=17

  Serial.println("[MEDIBOT] ESP32-S3 Display Ready");

  // Boot screen
  tft.setTextColor(C_CYAN);
  tft.setTextSize(2);
  tft.drawString("MediBot", SCR_W / 2 - 50, 90);
  tft.setTextColor(C_GRAY);
  tft.setTextSize(1);
  tft.drawString("Starting up...", SCR_W / 2 - 42, 125);

  delay(1500);
  drawIdleEyes();
  currentMode = IDLE;
}

// ──────────────────────────────────────────────
// LOOP
// ──────────────────────────────────────────────
void loop() {
  unsigned long now = millis();

  // ── Read UART from Pi ──────────────────────
  if (Serial1.available()) {
    String rawCmd = Serial1.readStringUntil('\n');
    rawCmd.trim();
    Serial.printf("[CMD] Received: %s\n", rawCmd.c_str());

    // Make an uppercase copy for simple comparisons
    String cmd = rawCmd;
    cmd.toUpperCase();

    if (cmd == "IDLE") {
      currentMode = IDLE;
      drawIdleEyes();

    } else if (cmd == "HAPPY") {
      currentMode = HAPPY;
      drawHappyEyes();
      lastBlink   = millis();   // reset auto-return timer

    } else if (cmd == "THINKING") {
      currentMode = THINKING;
      animFrame   = 0;
      drawThinkingEyes(animFrame);

    } else if (cmd == "SURPRISED") {
      currentMode = SURPRISED;
      lastBlink   = millis();
      drawSurprisedEyes();

    } else if (cmd.startsWith("VITALS:")) {
      // Use rawCmd (original case) for number parsing
      parseVitals(rawCmd);
      currentMode = VITALS;
      drawVitalsScreen();
    }
  }

  // ── Animations ──────────────────────────────
  if (now - lastFrame > 600) {
    lastFrame = now;
    animFrame++;

    if (currentMode == THINKING) {
      drawThinkingEyes(animFrame);
    }
  }

  // ── Auto-blink in IDLE mode ─────────────────
  if (currentMode == IDLE && (now - lastBlink > blinkDelay)) {
    lastBlink  = now;
    blinkDelay = random(2500, 5000);   // vary blink timing

    // Quick blink
    drawIdleEyes(true);
    delay(120);
    drawIdleEyes(false);
  }

  // ── Auto return to IDLE after HAPPY/SURPRISED ─
  if ((currentMode == HAPPY || currentMode == SURPRISED) &&
      (now - lastBlink > 5000)) {
    currentMode = IDLE;
    drawIdleEyes();
  }

  delay(20);
}

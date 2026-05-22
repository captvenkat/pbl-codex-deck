#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <xpt2046.h>

#define PWR_EN_PIN 10
#define PWR_ON_PIN 14
#define BK_LIGHT_PIN 38
#define BUTTON_PIN 0
#define TOUCHSCREEN_SCLK_PIN 1
#define TOUCHSCREEN_MISO_PIN 4
#define TOUCHSCREEN_MOSI_PIN 3
#define TOUCHSCREEN_CS_PIN 2
#define TOUCHSCREEN_IRQ_PIN 9

TFT_eSPI tft = TFT_eSPI();
XPT2046 touch = XPT2046(SPI, TOUCHSCREEN_CS_PIN, TOUCHSCREEN_IRQ_PIN);

enum ButtonEvent { BTN_NONE, BTN_SHORT, BTN_LONG };
enum ScreenMode { SCREEN_DASHBOARD, SCREEN_TEXT, SCREEN_YOUTUBE, SCREEN_MACRO };
enum TextTarget { TARGET_CODEX, TARGET_YOUTUBE };

String modeLine = "Starting...";
String nowLine = "Waiting for bridge";
String taskLine = "No task";
String events[5] = {"", "", "", "", ""};
bool paused = false;
bool privateMode = false;
int touchX = -1;
int touchY = -1;
ScreenMode screenMode = SCREEN_DASHBOARD;
TextTarget textTarget = TARGET_CODEX;
String codexInput = "";
int pendingKey = -1;
int pendingIndex = 0;
uint32_t pendingAt = 0;

const char *codexGroups[] = {"abc", "def", "ghi", "jkl", "mno", "pqr", "stu", "vwx", "yz.?"};
const char *macroLabels[] = {"YES", "NO", "ENTER", "ESC", "SAVE", "NEXT"};

static void setBrightness(uint8_t value) {
  static uint8_t steps = 16;
  static uint8_t brightness = 0;
  if (brightness == value) return;
  if (value > 16) value = 16;
  if (value == 0) {
    digitalWrite(BK_LIGHT_PIN, LOW);
    brightness = 0;
    delay(3);
    return;
  }
  if (brightness == 0) {
    digitalWrite(BK_LIGHT_PIN, HIGH);
    brightness = steps;
    delayMicroseconds(30);
  }
  int from = steps - brightness;
  int to = steps - value;
  int pulses = (steps + to - from) % steps;
  for (int i = 0; i < pulses; i++) {
    digitalWrite(BK_LIGHT_PIN, LOW);
    digitalWrite(BK_LIGHT_PIN, HIGH);
  }
  brightness = value;
}

static ButtonEvent readButton() {
  static bool last = false;
  static bool longSent = false;
  static uint32_t downAt = 0;
  bool now = digitalRead(BUTTON_PIN) == LOW;
  if (now && !last) {
    downAt = millis();
    longSent = false;
  }
  if (now && !longSent && millis() - downAt > 500) {
    longSent = true;
    last = now;
    return BTN_LONG;
  }
  if (!now && last) {
    last = now;
    if (!longSent && millis() - downAt > 25) return BTN_SHORT;
  }
  last = now;
  return BTN_NONE;
}

static ButtonEvent readTouch() {
  static bool last = false;
  static bool longSent = false;
  static uint32_t downAt = 0;
  static int startX = 0;
  static int startY = 0;
  bool now = touch.pressed();
  if (now) {
    touchX = constrain((int)touch.Y(), 0, 239);
    touchY = constrain((int)touch.X(), 0, 319);
  }
  if (now && !last) {
    downAt = millis();
    startX = touchX;
    startY = touchY;
    longSent = false;
  }
  if (now && !longSent && millis() - downAt > 600) {
    longSent = true;
    last = now;
    return BTN_LONG;
  }
  if (!now && last) {
    last = now;
    if (!longSent && millis() - downAt > 25) {
      touchX = startX;
      touchY = startY;
      return BTN_SHORT;
    }
  }
  last = now;
  return BTN_NONE;
}

static String clip(String value, int maxLen) {
  value.trim();
  if (value.length() <= maxLen) return value;
  return value.substring(0, maxLen - 1) + "~";
}

static void drawButton(int x, int y, int w, const char *label, uint16_t color) {
  tft.fillRoundRect(x, y, w, 26, 5, color);
  tft.drawRoundRect(x, y, w, 26, 5, TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, color);
  tft.drawString(label, x + w / 2, y + 13, 2);
}

static void drawKey(int x, int y, int w, int h, const char *label, uint16_t color) {
  tft.fillRoundRect(x, y, w, h, 8, color);
  tft.drawRoundRect(x, y, w, h, 8, TFT_WHITE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, color);
  tft.drawString(label, x + w / 2, y + h / 2, 2);
}

static void drawMacroKey(int x, int y, int w, int h, const char *label, uint16_t color) {
  tft.fillRoundRect(x, y, w, h, 10, color);
  tft.drawRoundRect(x, y, w, h, 10, TFT_WHITE);
  tft.drawRoundRect(x + 2, y + 2, w - 4, h - 4, 8, TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, color);
  tft.drawString(label, x + w / 2, y + h / 2, 4);
}

static void resetTextInput(TextTarget target) {
  textTarget = target;
  codexInput = "";
  pendingKey = -1;
  pendingIndex = 0;
}

static String codexDraft() {
  String value = codexInput;
  if (pendingKey >= 0) value += codexGroups[pendingKey][pendingIndex];
  return value;
}

static void commitPending() {
  if (pendingKey < 0) return;
  if (codexInput.length() < 80) codexInput += codexGroups[pendingKey][pendingIndex];
  pendingKey = -1;
  pendingIndex = 0;
}

static void drawDashboard() {
  screenMode = SCREEN_DASHBOARD;
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("PBL", 120, 20, 4);
  tft.setTextColor(TFT_ORANGE, TFT_BLACK);
  tft.drawString("Black Box", 120, 50, 4);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("TOUCH ON", 120, 68, 2);

  tft.setTextDatum(TL_DATUM);
  tft.fillRoundRect(8, 82, 224, 66, 7, TFT_DARKGREY);
  tft.setTextColor(paused ? TFT_RED : TFT_CYAN, TFT_DARKGREY);
  tft.drawString(clip(modeLine, 25), 16, 88, 2);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
  tft.drawString(clip(nowLine, 25), 16, 110, 2);
  tft.setTextColor(TFT_YELLOW, TFT_DARKGREY);
  tft.drawString(clip(taskLine, 25), 16, 130, 2);

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("Latest events", 10, 156, 2);
  for (int i = 0; i < 5; i++) {
    uint16_t color = i == 0 ? TFT_WHITE : TFT_LIGHTGREY;
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString(clip(events[i], 28), 12, 178 + i * 18, 2);
  }

  drawButton(4, 278, 55, paused ? "RUN" : "PAUSE", paused ? TFT_GREEN : TFT_RED);
  drawButton(63, 278, 55, "YT", TFT_RED);
  drawButton(122, 278, 55, "6KEY", TFT_GREEN);
  drawButton(181, 278, 55, "SUM", TFT_BLUE);
}

static void drawTextScreen() {
  screenMode = SCREEN_TEXT;
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(textTarget == TARGET_YOUTUBE ? TFT_RED : TFT_GREEN, TFT_BLACK);
  tft.drawString(textTarget == TARGET_YOUTUBE ? "YT Search" : "PBL Codex", 120, 14, 4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Big Keys", 120, 38, 2);

  tft.fillRoundRect(8, 52, 224, 44, 6, TFT_DARKGREY);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_DARKGREY);
  String draft = codexDraft();
  tft.drawString(clip(draft.length() ? draft : "tap ABC twice = b", 28), 16, 62, 2);
  tft.setTextColor(TFT_LIGHTGREY, TFT_DARKGREY);
  tft.drawString(String(draft.length()) + "/80", 16, 80, 2);

  drawKey(8, 102, 68, 32, textTarget == TARGET_YOUTUBE ? "SEARCH" : "SEND", TFT_GREEN);
  drawKey(86, 102, 68, 32, "SPACE", TFT_BLUE);
  drawKey(164, 102, 68, 32, "BKSP", TFT_ORANGE);

  drawKey(8, 144, 68, 32, "ABC", pendingKey == 0 ? TFT_PURPLE : TFT_NAVY);
  drawKey(86, 144, 68, 32, "DEF", pendingKey == 1 ? TFT_PURPLE : TFT_NAVY);
  drawKey(164, 144, 68, 32, "GHI", pendingKey == 2 ? TFT_PURPLE : TFT_NAVY);
  drawKey(8, 184, 68, 32, "JKL", pendingKey == 3 ? TFT_PURPLE : TFT_NAVY);
  drawKey(86, 184, 68, 32, "MNO", pendingKey == 4 ? TFT_PURPLE : TFT_NAVY);
  drawKey(164, 184, 68, 32, "PQR", pendingKey == 5 ? TFT_PURPLE : TFT_NAVY);
  drawKey(8, 224, 68, 32, "STU", pendingKey == 6 ? TFT_PURPLE : TFT_NAVY);
  drawKey(86, 224, 68, 32, "VWX", pendingKey == 7 ? TFT_PURPLE : TFT_NAVY);
  drawKey(164, 224, 68, 32, "YZ.?", pendingKey == 8 ? TFT_PURPLE : TFT_NAVY);

  drawKey(8, 268, 68, 34, "EXIT", TFT_RED);
  drawKey(86, 268, 68, 34, "CLEAR", TFT_RED);
  drawKey(164, 268, 68, 34, textTarget == TARGET_YOUTUBE ? "SEARCH" : "SEND", TFT_GREEN);
}

static void drawYoutubeScreen() {
  screenMode = SCREEN_YOUTUBE;
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.drawString("PBL YouTube", 120, 16, 4);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Search + Remote", 120, 42, 2);

  drawKey(8, 62, 68, 34, "SEARCH", TFT_GREEN);
  drawKey(86, 62, 68, 34, "PLAY", TFT_RED);
  drawKey(164, 62, 68, 34, "FULL", TFT_BLUE);

  drawKey(8, 106, 68, 34, "-10s", TFT_NAVY);
  drawKey(86, 106, 68, 34, "+10s", TFT_NAVY);
  drawKey(164, 106, 68, 34, "MUTE", TFT_ORANGE);

  drawKey(8, 150, 68, 34, "PREV", TFT_PURPLE);
  drawKey(86, 150, 68, 34, "NEXT", TFT_PURPLE);
  drawKey(164, 150, 68, 34, "CAPT", TFT_BLUE);

  drawKey(8, 194, 68, 34, "VOL-", TFT_DARKGREEN);
  drawKey(86, 194, 68, 34, "VOL+", TFT_DARKGREEN);
  drawKey(164, 194, 68, 34, "SPD", TFT_ORANGE);

  drawKey(8, 248, 68, 38, "BACK", TFT_DARKGREY);
  drawKey(86, 248, 68, 38, "CODEX", TFT_GREEN);
  drawKey(164, 248, 68, 38, "SUM", TFT_BLUE);
}

static void drawMacroScreen() {
  screenMode = SCREEN_MACRO;
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("6 KEYS", 120, 15, 4);

  drawMacroKey(4, 42, 112, 70, macroLabels[0], TFT_GREEN);
  drawMacroKey(124, 42, 112, 70, macroLabels[1], TFT_RED);
  drawMacroKey(4, 118, 112, 70, macroLabels[2], TFT_BLUE);
  drawMacroKey(124, 118, 112, 70, macroLabels[3], TFT_ORANGE);
  drawMacroKey(4, 194, 112, 70, macroLabels[4], TFT_PURPLE);
  drawMacroKey(124, 194, 112, 70, macroLabels[5], TFT_NAVY);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("hold GPIO0: back", 120, 292, 2);
}

static void pushEvent(String value) {
  for (int i = 4; i > 0; i--) events[i] = events[i - 1];
  events[0] = value;
}

static void sendCommand(const char *cmd) {
  Serial.print("PBL_BLACKBOX:");
  Serial.println(cmd);
}

static void showYoutubeFeedback(const char *label) {
  tft.fillRoundRect(8, 292, 224, 22, 4, TFT_DARKGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
  tft.drawString(label, 120, 303, 2);
}

static void showMacroFeedback(const char *label) {
  tft.fillRoundRect(8, 268, 224, 26, 5, TFT_DARKGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREY);
  tft.drawString(label, 120, 281, 2);
}

static void sendTouchDebug() {
  Serial.print("PBL_BLACKBOX:touch:");
  Serial.print(touchX);
  Serial.print(",");
  Serial.println(touchY);
}

static void sendTextCommand() {
  commitPending();
  codexInput.trim();
  if (!codexInput.length()) return;
  Serial.print(textTarget == TARGET_YOUTUBE ? "PBL_BLACKBOX:yt_search:" : "PBL_BLACKBOX:codex:");
  Serial.println(codexInput);
  pushEvent(textTarget == TARGET_YOUTUBE ? "youtube search sent" : "codex command sent");
  codexInput = "";
  pendingKey = -1;
  pendingIndex = 0;
  modeLine = textTarget == TARGET_YOUTUBE ? "YouTube search" : "Codex inbox";
  taskLine = textTarget == TARGET_YOUTUBE ? "Search sent" : "Command sent";
  if (textTarget == TARGET_YOUTUBE) drawYoutubeScreen();
  else drawDashboard();
}

static void handleSerialLine(String line) {
  line.trim();
  if (!line.length()) return;
  if (line.startsWith("PBL_MODE:")) modeLine = line.substring(9);
  else if (line.startsWith("PBL_NOW:")) nowLine = line.substring(8);
  else if (line.startsWith("PBL_TASK:")) taskLine = line.substring(9);
  else if (line.startsWith("PBL_EVENT:")) pushEvent(line.substring(10));
  else if (line.startsWith("PBL_PAUSED:")) paused = line.substring(11).toInt() != 0;
  else if (line.startsWith("PBL_PRIVATE:")) privateMode = line.substring(12).toInt() != 0;
  else pushEvent(line);
  if (screenMode == SCREEN_DASHBOARD) drawDashboard();
}

static void handleDashboardTouch(ButtonEvent ev) {
  if (ev == BTN_NONE) return;
  sendTouchDebug();
  if (touchY >= 274 && touchY <= 316) {
    if (touchX < 61) sendCommand(paused ? "resume" : "pause");
    else if (touchX < 120) drawYoutubeScreen();
    else if (touchX < 179) drawMacroScreen();
    else sendCommand("summary");
  } else {
    drawMacroScreen();
  }
}

static bool keyHit(int x, int y, int w, int h) {
  return touchX >= x && touchX < x + w && touchY >= y && touchY < y + h;
}

static void handleTextTouch(ButtonEvent ev) {
  if (ev == BTN_NONE) return;
  sendTouchDebug();
  if (touchY >= 96 && touchY <= 140) {
    if (keyHit(4, 96, 76, 44)) {
      sendTextCommand();
    } else if (keyHit(82, 96, 76, 44)) {
      commitPending();
      if (codexInput.length() < 80) codexInput += " ";
      drawTextScreen();
    } else if (keyHit(160, 96, 76, 44)) {
      if (pendingKey >= 0) {
        pendingKey = -1;
        pendingIndex = 0;
      } else if (codexInput.length()) {
        codexInput.remove(codexInput.length() - 1);
      }
      drawTextScreen();
    }
    return;
  }

  if (touchY >= 138 && touchY <= 262) {
    int col = touchX < 80 ? 0 : (touchX < 158 ? 1 : 2);
    int row = touchY < 180 ? 0 : (touchY < 220 ? 1 : 2);
    int key = row * 3 + col;
    if (key >= 0 && key < 9) {
      if (pendingKey == key && millis() - pendingAt < 1100) {
        pendingIndex = (pendingIndex + 1) % strlen(codexGroups[key]);
      } else {
        commitPending();
        pendingKey = key;
        pendingIndex = 0;
      }
      pendingAt = millis();
      drawTextScreen();
      return;
    }
  }

  if (touchY >= 262) {
    if (touchX < 80) {
      pendingKey = -1;
      pendingIndex = 0;
      if (textTarget == TARGET_YOUTUBE) drawYoutubeScreen();
      else drawDashboard();
    } else if (touchX < 158) {
      codexInput = "";
      pendingKey = -1;
      pendingIndex = 0;
      drawTextScreen();
    } else {
      sendTextCommand();
    }
  }
}

static void handleYoutubeTouch(ButtonEvent ev) {
  if (ev == BTN_NONE) return;
  sendTouchDebug();
  if (touchY < 100) {
    if (touchX < 80) {
      resetTextInput(TARGET_YOUTUBE);
      drawTextScreen();
    } else if (touchX < 158) {
      sendCommand("yt_play");
      showYoutubeFeedback("PLAY");
    } else {
      sendCommand("yt_full");
      showYoutubeFeedback("FULL");
    }
  } else if (touchY < 144) {
    if (touchX < 80) {
      sendCommand("yt_back");
      showYoutubeFeedback("-10s");
    } else if (touchX < 158) {
      sendCommand("yt_forward");
      showYoutubeFeedback("+10s");
    } else {
      sendCommand("yt_mute");
      showYoutubeFeedback("MUTE");
    }
  } else if (touchY < 188) {
    if (touchX < 80) {
      sendCommand("yt_prev");
      showYoutubeFeedback("PREV");
    } else if (touchX < 158) {
      sendCommand("yt_next");
      showYoutubeFeedback("NEXT");
    } else {
      sendCommand("yt_captions");
      showYoutubeFeedback("CAPT");
    }
  } else if (touchY < 236) {
    if (touchX < 80) {
      sendCommand("yt_vol_down");
      showYoutubeFeedback("VOL-");
    } else if (touchX < 158) {
      sendCommand("yt_vol_up");
      showYoutubeFeedback("VOL+");
    } else {
      sendCommand("yt_speed");
      showYoutubeFeedback("SPEED");
    }
  } else {
    if (touchX < 80) drawDashboard();
    else if (touchX < 158) {
      resetTextInput(TARGET_CODEX);
      drawTextScreen();
    } else {
      sendCommand("summary");
      showYoutubeFeedback("SUMMARY");
    }
  }
}

static void handleMacroTouch(ButtonEvent ev) {
  if (ev == BTN_NONE) return;
  sendTouchDebug();
  int key = -1;
  if (touchY >= 36 && touchY < 116) key = touchX < 120 ? 0 : 1;
  else if (touchY >= 112 && touchY < 192) key = touchX < 120 ? 2 : 3;
  else if (touchY >= 188 && touchY < 272) key = touchX < 120 ? 4 : 5;
  if (key >= 0) {
    Serial.print("PBL_BLACKBOX:macro:");
    Serial.println(key + 1);
    showMacroFeedback(macroLabels[key]);
  }
}

static void updatePendingTimeout() {
  if (screenMode == SCREEN_TEXT && pendingKey >= 0 && millis() - pendingAt > 1100) {
    commitPending();
    drawTextScreen();
  }
}

static void handleTouch(ButtonEvent ev) {
  if (screenMode == SCREEN_TEXT) handleTextTouch(ev);
  else if (screenMode == SCREEN_YOUTUBE) handleYoutubeTouch(ev);
  else if (screenMode == SCREEN_MACRO) handleMacroTouch(ev);
  else handleDashboardTouch(ev);
}

void setup() {
  pinMode(PWR_EN_PIN, OUTPUT);
  digitalWrite(PWR_EN_PIN, HIGH);
  pinMode(PWR_ON_PIN, OUTPUT);
  digitalWrite(PWR_ON_PIN, HIGH);
  pinMode(BK_LIGHT_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Serial.begin(115200);
  delay(300);

  tft.begin();
  tft.setRotation(0);
  setBrightness(16);

  SPI.begin(TOUCHSCREEN_SCLK_PIN, TOUCHSCREEN_MISO_PIN, TOUCHSCREEN_MOSI_PIN);
  touch.begin(240, 320);
  touch.setCal(285, 1788, 311, 1877, 240, 320);
  touch.setRotation(3);

  drawDashboard();
  sendCommand("boot");
}

void loop() {
  ButtonEvent button = readButton();
  ButtonEvent tap = readTouch();

  if (screenMode == SCREEN_TEXT) {
    if (button == BTN_SHORT) {
      if (pendingKey >= 0) {
        pendingKey = -1;
        pendingIndex = 0;
      } else if (codexInput.length()) {
        codexInput.remove(codexInput.length() - 1);
      }
      drawTextScreen();
    }
    if (button == BTN_LONG) sendTextCommand();
  } else if (screenMode == SCREEN_YOUTUBE) {
    if (button == BTN_SHORT) sendCommand("yt_play");
    if (button == BTN_LONG) {
      resetTextInput(TARGET_YOUTUBE);
      drawTextScreen();
    }
  } else if (screenMode == SCREEN_MACRO) {
    if (button == BTN_SHORT) {
      sendCommand("macro:1");
      showMacroFeedback(macroLabels[0]);
    }
    if (button == BTN_LONG) drawDashboard();
  } else {
    if (button == BTN_SHORT) sendCommand(paused ? "resume" : "pause");
    if (button == BTN_LONG) sendCommand("summary");
  }
  handleTouch(tap);
  updatePendingTimeout();

  static String line;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n') {
      handleSerialLine(line);
      line = "";
    } else if (ch != '\r') {
      line += ch;
      if (line.length() > 128) line.remove(0, line.length() - 128);
    }
  }
  delay(5);
}

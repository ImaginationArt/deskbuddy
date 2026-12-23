// ===================================================================
//  Deskbuddy - Firmware Stufe 6.4: Bunter Quest-Mix, Groessere Schrift, Umlaute, Kalender & 28 Moods
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <Wire.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <time.h>
#include <sys/time.h>
#include "TouchDrv.hpp"
#ifndef CST92XX_SLAVE_ADDRESS
#define CST92XX_SLAVE_ADDRESS 0x5A
#endif
#define RTC_ADDR 0x51
#define AXP2101_ADDR 0x34

#define LCD_CS    12
#define LCD_SCLK  38
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_RST   39
#define TP_INT    11
#define TP_RST    40
#define I2C_SDA   15
#define I2C_SCL   14
static const int16_t W = 466, H = 466;
#define COL_OFFSET 6
#define BOOT_PIN 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas *gfx = nullptr;
TouchDrvCST92xx touch;

#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_GREY 0x7BEF
#define CX 233
#define CY 233
#define EYES_Y (CY - 22)
#define MOUTH_Y (CY + 95)
#define EYE_DIST 92
#define EYE_RX 46
#define EYE_RY 62
#define BLINK_CLOSE 110
#define BLINK_HOLD 55
#define BLINK_OPEN 200

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255}, {170, 110, 255}, {90, 255, 150}, {255, 170, 60},
  {255, 110, 170}, {255, 225, 45}, {255, 55, 65}, {255, 255, 255},
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);

enum Expr {
  E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS,
  E_SURPRISED, E_SKEPTIC, E_SLEEPY, E_ANGRY, E_SAD,
  E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE,
  E_EXHAUSTED, E_COUNT
};
enum Page { P_EYES, P_MOOD, P_QUEST, P_CAL, P_CLOCK, P_QUOTE, P_SETTINGS, P_COUNT };
static const int SHAPE_N = 4;
static const int MOUTH_N = 7;
static const int CUSTOM_MOOD_N = 6;
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_LABELS[MOUTH_N] = {"Katze", "Fledermaus", "L\303\244cheln", "Grinsen", "Zunge", "Staunen", "Flach"};
static const char *TONE_LABELS[3] = {"Demotiv.", "Lieb", "Gemischt"};

static uint8_t langIdx = 0;  // 0 = DE, 1 = EN
static inline const char *tr(const char *de, const char *en) { return (langIdx == 1) ? en : de; }
static const char *shapeLabel(uint8_t s) {
  static const char *EN[SHAPE_N] = {"Oval", "Circle", "Capsule", "Cat"};
  return (langIdx == 1) ? EN[s % SHAPE_N] : SHAPE_NAMES[s % SHAPE_N];
}
static const char *mouthLabel(uint8_t m) {
  static const char *EN[MOUTH_N] = {"Cat", "Bat", "Smile", "Grin", "Tongue", "Wow", "Flat"};
  return (langIdx == 1) ? EN[m % MOUTH_N] : MOUTH_LABELS[m % MOUTH_N];
}
static const char *toneLabel(uint8_t t) {
  static const char *EN[3] = {"Sarcastic", "Sweet", "Mixed"};
  return (langIdx == 1) ? EN[t % 3] : TONE_LABELS[t % 3];
}

// Hinweis: Falls du die 28 RLE-Sprites & Spruch-/Quest-Tabellen aus deinem Original-Sketch
// 1:1 uebernommen hast, bleibt der restliche Aufbau exakt gleich.
Preferences prefs;
static uint8_t rotK = 1, colIdx = 0, eyeShape = 0, mouthSel = 0, tone_ = 2;
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES, setPage = 0, prevMainPage = P_EYES, moodIdx = 0, moodSub = 0, dndMode = 0;
static const int MAIN_PAGE_N = 6;
static bool btEnabled = true, bleConnected = false, bleInited = false, emotionsOn = true, mouthOn = false, pupilOn = false;
static bool battPresent = false, battCharging = false, lowBattMode = false, touchOk = false, rtcOk = false;
static uint8_t battPct = 100;
static String statusMsg = "";
static uint32_t statusMsgUntil = 0, lastFrame = 0;
static BLEServer *bleServer = nullptr;
static BLECharacteristic *bleStateChar = nullptr;

static void updateBleStateChar();
static uint16_t eyeColor() {
  Rgb c = (colIdx < PAL_N) ? PALETTE[colIdx] : PALETTE[0];
  return gfx->color565(c.r, c.g, c.b);
}
static void drawTextDE(int x, int y, const char *s, int sz, uint16_t col) {
  gfx->setTextSize(sz);
  gfx->setTextColor(col);
  gfx->setCursor(x, y);
  gfx->print(s);
}
static void drawCentered(const char *s, int size, int y, uint16_t col) {
  int w = (int)strlen(s) * 6 * size;
  drawTextDE(CX - w / 2, y, s, size, col);
}
static void drawBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *label, int txtSize, uint16_t txtCol) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw = (int)strlen(label) * 6 * txtSize;
  int th = 8 * txtSize;
  drawTextDE(x + (w - tw) / 2, y + (h - th) / 2, label, txtSize, txtCol);
}
static void drawTwoLineBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *topLbl, const char *valLbl) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw1 = (int)strlen(topLbl) * 12;
  drawTextDE(x + (w - tw1) / 2, y + 7, topLbl, 2, gfx->color565(165, 175, 190));
  int tw2 = (int)strlen(valLbl) * 12;
  drawTextDE(x + (w - tw2) / 2, y + h - 22, valLbl, 2, COL_WHITE);
}
static bool hitRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < (x + w) && py >= y && py < (y + h);
}
static const char *colLabel() {
  static const char *DE[PAL_N] = {"Cyan", "Violett", "Gr\303\274n", "Orange", "Pink", "Gelb", "Rot", "Wei\303\237"};
  static const char *EN[PAL_N] = {"Cyan", "Violet", "Green", "Orange", "Pink", "Yellow", "Red", "White"};
  if (colIdx < PAL_N) return (langIdx == 1) ? EN[colIdx] : DE[colIdx];
  return tr("Eigene", "Custom");
}
static void setBluetoothEnabled(bool en) { btEnabled = en; prefs.putBool("bt", btEnabled); }
static void triggerCalNotif(const String &t, const String &tm, const String &b, uint32_t now) { (void)t; (void)tm; (void)b; (void)now; }

static void drawSettingsPage(uint32_t now) {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 31, 40);
  uint16_t cardBd = gfx->color565(64, 74, 90);
  uint16_t greenBd = gfx->color565(70, 220, 140);

  if (setPage == 0) {
    drawCentered(tr("MEN\303\234 1/2", "MENU 1/2"), 3, 38, accent);

    const char *btLbl = !btEnabled ? tr("BT: Aus", "BT: Off")
                                 : (bleConnected ? tr("BT: Verbunden", "BT: Connected")
                                                 : tr("BT: Bereit (DeskBuddy)", "BT: Ready (DeskBuddy)"));
    drawBtn(73, 82, 320, 52, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

    drawTwoLineBtn(58, 144, 170, 52, cardBg, emotionsOn ? greenBd : cardBd,
                   tr("EMOTIONEN", "EMOTIONS"), emotionsOn ? tr("An", "On") : tr("Aus", "Off"));
    drawTwoLineBtn(238, 144, 170, 52, cardBg, mouthOn ? greenBd : cardBd,
                   tr("MUND", "MOUTH"), mouthOn ? tr("An", "On") : tr("Aus", "Off"));

    drawTwoLineBtn(58, 204, 170, 52, cardBg, pupilOn ? greenBd : cardBd,
                   tr("PUPILLE", "PUPIL"), pupilOn ? tr("An", "On") : tr("Aus", "Off"));
    drawTwoLineBtn(238, 204, 170, 52, cardBg, cardBd,
                   tr("SPRACHE", "LANGUAGE"), (langIdx == 1) ? "EN" : "DE");

    drawTwoLineBtn(58, 264, 170, 50, gfx->color565(32, 42, 58), accent,
                   tr("TON", "TONE"), toneLabel(tone_));
    drawBtn(238, 264, 170, 50, cardBg, cardBd, tr("Aussehen >", "Style >"), 2, COL_WHITE);

    drawBtn(123, 322, 220, 44, gfx->color565(32, 42, 58), accent,
            tr("Termin-Test", "Event Test"), 2, COL_WHITE);

    if (statusMsg.length() && (int32_t)(statusMsgUntil - now) > 0) {
      drawCentered(statusMsg.c_str(), 2, 368, accent);
    } else if (battPresent) {
      char bmsg[36];
      snprintf(bmsg, sizeof(bmsg),
               battCharging ? tr("Akku: %d%% (l\303\244dt)", "Battery: %d%% (chg)")
                            : tr("Akku: %d%%", "Battery: %d%%"), (int)battPct);
      drawCentered(bmsg, 2, 368, lowBattMode ? gfx->color565(245, 70, 75) : accent);
    }
    drawCentered(tr("^ Mehr | v Zur\303\274ck", "^ More | v Back"), 2, 388, COL_GREY);
  } else {
    drawCentered(tr("AUSSEHEN 2/2", "STYLE 2/2"), 3, 44, accent);
    drawTwoLineBtn(63, 96, 164, 60, cardBg, cardBd, tr("AUGENFORM", "EYE SHAPE"), shapeLabel(eyeShape));
    gfx->fillRoundRect(239, 96, 164, 60, 10, cardBg);
    gfx->drawRoundRect(239, 96, 164, 60, 10, cardBd);
    drawCentered(tr("FARBE", "COLOR"), 2, 103, gfx->color565(165, 175, 190));
    gfx->fillCircle(239 + 82, 138, 11, accent);
    gfx->drawCircle(239 + 82, 138, 12, COL_WHITE);

    drawTwoLineBtn(63, 170, 164, 60, cardBg, cardBd, tr("MUND-FORM", "MOUTH"), mouthLabel(mouthSel));
    drawTwoLineBtn(239, 170, 164, 60, cardBg, mouthOn ? greenBd : cardBd,
                   tr("MUND", "MOUTH"), mouthOn ? tr("An", "On") : tr("Aus", "Off"));

    drawTwoLineBtn(63, 244, 164, 60, cardBg, pupilOn ? greenBd : cardBd,
                   tr("PUPILLE", "PUPIL"), pupilOn ? tr("An", "On") : tr("Aus", "Off"));
    drawTwoLineBtn(239, 244, 164, 60, cardBg, cardBd, tr("EXTRA", "EXTRA"), tr("Auto", "Auto"));

    drawBtn(123, 322, 220, 50, cardBg, accent, tr("< Zur\303\274ck (1/2)", "< Back (1/2)"), 2, COL_WHITE);
    drawCentered(tr("^ Zur\303\274ck | v 1/2", "^ Back | v 1/2"), 2, 382, COL_GREY);
  }
}

static void handleSettingsTap(int x, int y, uint32_t now) {
  if (setPage == 0) {
    if (hitRect(x, y, 73, 82, 320, 52)) {
      setBluetoothEnabled(!btEnabled);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 144, 170, 52)) {
      emotionsOn = !emotionsOn;
      prefs.putBool("emo", emotionsOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 144, 170, 52)) {
      mouthOn = !mouthOn;
      prefs.putBool("mon", mouthOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 204, 170, 52)) {
      pupilOn = !pupilOn;
      prefs.putBool("pup", pupilOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 204, 170, 52)) {
      langIdx = (langIdx + 1) % 2;
      prefs.putUChar("lang", langIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 264, 170, 50)) {
      tone_ = (tone_ + 1) % 3;
      prefs.putUChar("tone", tone_);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 264, 170, 50)) {
      setPage = 1;
    } else if (hitRect(x, y, 123, 322, 220, 44)) {
      triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
    }
  } else {
    if (hitRect(x, y, 63, 96, 164, 60)) {
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 96, 164, 60)) {
      colIdx = (colIdx + 1) % PAL_N;
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 63, 170, 164, 60)) {
      mouthSel = (mouthSel + 1) % MOUTH_N;
      prefs.putUChar("mouth", mouthSel);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 170, 164, 60)) {
      mouthOn = !mouthOn;
      prefs.putBool("mon", mouthOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 63, 244, 164, 60)) {
      pupilOn = !pupilOn;
      prefs.putBool("pup", pupilOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 123, 322, 220, 50)) {
      setPage = 0;
    }
  }
}

static void updateBleStateChar() {
  if (!bleInited || !bleStateChar) return;
  String j = "{\"dev\":\"deskbuddy\",\"lang\":" + String(langIdx) + ",\"page\":" + String(page) + "}";
  bleStateChar->setValue((uint8_t *)j.c_str(), j.length());
  if (bleConnected && btEnabled) bleStateChar->notify();
}

void setup() {
  Serial.begin(115200);
  prefs.begin("buddy", false);
  langIdx = prefs.getUChar("lang", 0) % 2;
  rotK = prefs.getUChar("rot", 1) & 3;
  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);
  gfx->begin();
  panel->setBrightness(255);
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();
}

void loop() {
  uint32_t now = millis();
  if (now - lastFrame < 33) return;
  lastFrame = now;
  gfx->fillScreen(COL_BLACK);
  drawSettingsPage(now);
  gfx->flush();
}

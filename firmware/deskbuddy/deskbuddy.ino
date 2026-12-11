// ===================================================================
//  Deskbuddy - Firmware Stufe 3b: Reines Bluetooth (BLE), RTC-Uhr & Kalender-Push
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
//
//  Bedienung am Buddy
//   Streicheln (Augen-Seite)                  = Freude
//   Kurzes Antippen (Augen-Seite)             = Reaktion (Doppeltippen = Verliebt)
//   Kurzes Antippen (Spruch-Seite)            = naechster Spruch
//   Wischen                                   = Seite wechseln (Augen, Uhr, Spruch, Einstellungen)
//   Einstellungen-Seite                       = Bluetooth ein/aus, Augenform, Farbe, Mund, Ton
//   Kalender-Push & Zeit-Sync (BLE Android)   = Smartwatch-Termin-Popup + RTC-Uhr
//   BOOT-Taste kurz                           = naechste Augenform
//   BOOT-Taste 1 bis 3 Sekunden halten        = naechste Farbe
//   BOOT-Taste laenger als 3 Sekunden halten  = Anzeige um 90 Grad drehen (Neustart)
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
#include "TouchDrv.hpp"  // SensorLib: alle Touch-Treiber
#ifndef CST92XX_SLAVE_ADDRESS
#define CST92XX_SLAVE_ADDRESS 0x5A
#endif
#define RTC_ADDR 0x51    // PCF85063 RTC auf dem gemeinsamen I2C-Bus

// ---------------------------------------------------- Hardware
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
// Falls das Bild leicht verschoben wirkt: hier 0 oder 6 probieren
#define COL_OFFSET 6
#define BOOT_PIN 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas *gfx = nullptr;  // Framebuffer im PSRAM, wird in setup() mit der gespeicherten Drehung angelegt
TouchDrvCST92xx touch;

// ---------------------------------------------------- Einstellungen
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_GREY 0x7BEF
#define CX 233
#define CY 233
#define EYES_Y (CY - 22)    // Hoehe der Augenmitte
#define MOUTH_Y (CY + 95)   // Hoehe des Mundes
#define EYE_DIST 92         // Abstand Augenmitte zur Bildmitte
#define EYE_RX 46           // Oval: Breite (Radius)
#define EYE_RY 62           // Oval: Hoehe (Radius), senkrecht stehend
#define BLINK_CLOSE 110   // Lid schliesst schnell
#define BLINK_HOLD 55     // kurz ganz zu
#define BLINK_OPEN 200    // oeffnet langsamer

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255},   // Cyan (Standard Buddy)
  {170, 110, 255},  // Violett (Bat Buddy)
  {90, 255, 150},   // Gruen
  {255, 170, 60},   // Orange
  {255, 110, 170},  // Pink
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);  // colIdx == PAL_N: eigene Farbe

enum Expr {
  E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS,
  E_SURPRISED, E_SKEPTIC, E_SLEEPY, E_ANGRY, E_SAD,
  E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE,
  E_COUNT
};
enum Page { P_EYES, P_CLOCK, P_QUOTE, P_SETTINGS, P_COUNT };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_LABELS[MOUTH_N] = {"Katze", "Fledermaus", "Laecheln", "Grinsen", "Zunge", "Staunen", "Flach"};
static const char *TONE_LABELS[3] = {"Sarkast.", "Lieb", "Gemischt"};

// BLE GATT UUIDs fuer Android-Kalender-Push & App-Steuerung
#define BLE_SVC_UUID   "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_NOTIF_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define BLE_CMD_UUID   "beb5483e-36e1-4688-b7f5-ea07361b26a9"
#define BLE_STATE_UUID "beb5483e-36e1-4688-b7f5-ea07361b26aa"

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad), 1 = USB-C unten im Buddy
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0, tone_ = 2;  // tone_: 0 sarkastisch, 1 lieb, 2 gemischt
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES;
static int quoteShift = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool rtcOk = false;
static float lid = 1.0f;        // 1 = Augen offen, 0 = zu
static int skepSide = 1;        // welches Auge beim skeptischen Blick halb zu ist
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;  // Fingerposition in Bildkoordinaten
static const char *WD[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
static String statusMsg = "";
static uint32_t statusMsgUntil = 0;

// Bluetooth (BLE) Zustand & Thread-sichere Puffer
static BLEServer *bleServer = nullptr;
static BLECharacteristic *bleStateChar = nullptr;
static bool btEnabled = true, bleConnected = false, bleInited = false, bleNeedRestartAdv = false;
static uint32_t bleAdvT0 = 0;
static portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;
static char bleNotifBuf[256] = {0};
static volatile bool bleNotifPending = false;
static char bleCmdBuf[192] = {0};
static volatile bool bleCmdPending = false;

// Smartwatch-Kalender-Popup
struct CalNotif { bool active; String title; String timeStr; String body; uint32_t shownAt; };
static CalNotif notif = {false, "", "", "", 0};
static String lastEvTitle = "", lastEvTime = "";

// ---------------------------------------------------- Sprueche (ASCII, Standardschrift hat keine Umlaute)
static const char *SARK[] = {
  "Ach, du lebst noch? Ueberraschend.",
  "Du schaffst das. Irgendwann. Vielleicht.",
  "Pausen sind auch Fortschritt. Fast.",
  "Ich waere motiviert, wenn ich Beine haette.",
  "Multitasking: viele Dinge gleichzeitig falsch machen.",
  "Ordnung ist nur Chaos mit guter PR.",
  "Stell dir vor, es waere schon Feierabend.",
  "Heute schon geglaenzt? Ich bin ein Display, ich kann nicht anders.",
  "Motivation ist, wenn der Kaffee wirkt.",
  "Ich habe alles unter Kontrolle. Nur nicht die Kontrolle.",
  "Mach ruhig weiter, ich schaue nur zu.",
  "Das Wetter ist egal, ich bin eh drinnen.",
  "Erfolg ist, wenn niemand merkt, dass du improvisierst.",
  "Aufschieben ist auch eine Form von Planung.",
  "Kleiner Tipp: Sitzen zaehlt nicht als Sport.",
  "Ich bin nicht faul, ich spare Energie.",
};
static const char *LIEB[] = {
  "Du machst das richtig gut!",
  "Ich bin stolz auf dich.",
  "Eine kleine Pause hast du dir verdient.",
  "Heute wird ein guter Tag. Ich glaub an dich!",
  "Trink was, ich pass auf dich auf.",
  "Du bist genug, genau so.",
  "Kleine Schritte zaehlen auch.",
  "Schoen, dass du da bist.",
  "Atme tief durch, du schaffst das.",
  "Du darfst heute auch mal langsam machen.",
  "Danke, dass du dich um alles kuemmerst.",
  "Ein Laecheln steht dir gut.",
  "Ich druecke dir die Daumen.",
  "Jeder Tag ist ein neuer Anfang.",
  "Gut gemacht, das war nicht leicht.",
  "Du bist wichtiger, als du denkst.",
};
static const int NS = sizeof(SARK) / sizeof(SARK[0]);
static const int NL = sizeof(LIEB) / sizeof(LIEB[0]);

static bool hasValidTime() {
  return time(nullptr) > 1700000000L;
}

static const char *pickQuote() {
  struct tm ti;
  int day = (hasValidTime() && getLocalTime(&ti, 0)) ? ti.tm_yday : 0;
  int i = day + quoteShift;
  bool sark = (tone_ == 0) || (tone_ == 2 && (abs(i) % 2 == 0));
  return sark ? SARK[abs(i) % NS] : LIEB[abs(i) % NL];
}

// ---------------------------------------------------- Zeichen-Helfer
// Die Drehung steckt im Canvas (siehe setup), hier wird in Bildkoordinaten gezeichnet.
static inline void touchToLogical(int &x, int &y) {  // Display -> Bild (CST9217 ist 180 Grad gedreht)
  int a = W - 1 - x, b = H - 1 - y;
  switch (rotK) {
    case 1: x = b; y = W - 1 - a; break;
    case 2: x = W - 1 - a; y = H - 1 - b; break;
    case 3: x = H - 1 - b; y = a; break;
    default: x = a; y = b; break;
  }
  x = constrain(x, 0, W - 1);
  y = constrain(y, 0, H - 1);
}
static Rgb eyeRgb() {
  if (colIdx >= PAL_N) {
    return {(uint8_t)((customCol >> 16) & 255), (uint8_t)((customCol >> 8) & 255), (uint8_t)(customCol & 255)};
  }
  return PALETTE[colIdx];
}
static uint16_t eyeColor() {
  Rgb c = eyeRgb();
  return gfx->color565(c.r, c.g, c.b);
}
static uint16_t eyeColorLight() {  // aufgehellter Glanzton fuer Cartoon-Iris
  Rgb c = eyeRgb();
  return gfx->color565((c.r + 255) / 2, (c.g + 255) / 2, (c.b + 255) / 2);
}
static void fEll(int cx, int cy, int rx, int ry, uint16_t c) {
  if (rx < 1 || ry < 1) return;
  gfx->fillEllipse(cx, cy, rx, ry, c);
}
static void fCirc(int cx, int cy, int r, uint16_t c) { gfx->fillCircle(cx, cy, r, c); }
static void fTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) { gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c); }
static void fRect(int x0, int y0, int x1, int y1, uint16_t c) {  // Ecken inklusive
  gfx->fillRect(min(x0, x1), min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1, c);
}
static void fLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {  // dicke Linie, runde Enden
  float dx = x1 - x0, dy = y1 - y0;
  float L = sqrtf(dx * dx + dy * dy);
  if (L < 1) { fCirc(x0, y0, t / 2, c); return; }
  float nx = -dy / L * t / 2, ny = dx / L * t / 2;
  fTri(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, c);
  fTri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
  fCirc(x0, y0, t / 2, c);
  fCirc(x1, y1, t / 2, c);
}
static void fArc(int cx, int cy, int rx, int ry, float a0, float a1, int t, uint16_t c, int steps = 14) {
  float px = cx + cosf(a0) * rx;
  float py = cy + sinf(a0) * ry;
  for (int i = 1; i <= steps; i++) {
    float a = a0 + (a1 - a0) * (i / (float)steps);
    float nx = cx + cosf(a) * rx;
    float ny = cy + sinf(a) * ry;
    fLine((int)roundf(px), (int)roundf(py), (int)roundf(nx), (int)roundf(ny), t, c);
    px = nx;
    py = ny;
  }
}
static void fHeart(int cx, int cy, float s, uint16_t c) {
  int r = max(2, (int)roundf(s * 0.50f));
  int dx = (int)roundf(s * 0.46f);
  int ly = cy - (int)roundf(s * 0.22f);
  fCirc(cx - dx, ly, r, c);
  fCirc(cx + dx, ly, r, c);
  fTri(cx - (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx + (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx, cy + (int)roundf(s * 0.92f), c);
  fCirc(cx, cy - (int)roundf(s * 0.08f), max(2, (int)roundf(s * 0.28f)), c);
  fCirc(cx - (int)roundf(s * 0.50f), cy - (int)roundf(s * 0.34f), max(2, (int)roundf(s * 0.14f)), COL_WHITE);
}
static void fSparkle4(int cx, int cy, int r, uint16_t c) {
  int w = max(2, r / 4);
  fTri(cx, cy - r, cx + w, cy, cx - w, cy, c);
  fTri(cx, cy + r, cx + w, cy, cx - w, cy, c);
  fTri(cx - r, cy, cx, cy - w, cx, cy + w, c);
  fTri(cx + r, cy, cx, cy - w, cx, cy + w, c);
}
static void fStar(int cx, int cy, float R, uint16_t c) {
  int px[10], py[10];
  float r = R * 0.45f;
  for (int i = 0; i < 10; i++) {
    float a = -PI / 2 + i * PI / 5;
    float rad = (i % 2 == 0) ? R : r;
    px[i] = cx + (int)(cosf(a) * rad);
    py[i] = cy + (int)(sinf(a) * rad);
  }
  for (int i = 0; i < 10; i++) {
    int j = (i + 1) % 10;
    fTri(cx, cy, px[i], py[i], px[j], py[j], c);
  }
}
static void drawCentered(const char *s, int size, int y, uint16_t col) {
  int w = strlen(s) * 6 * size;
  gfx->setTextSize(size);
  gfx->setTextColor(col);
  gfx->setCursor(CX - w / 2, y);
  gfx->print(s);
}
static String asciiClean(const String &in) {
  String out = "";
  unsigned int n = in.length();
  for (unsigned int i = 0; i < n; i++) {
    uint8_t c = (uint8_t)in[i];
    if (c == 0xC3 && i + 1 < n) {
      uint8_t d = (uint8_t)in[++i];
      if (d == 0xA4) out += "ae";
      else if (d == 0xB6) out += "oe";
      else if (d == 0xBC) out += "ue";
      else if (d == 0x84) out += "Ae";
      else if (d == 0x96) out += "Oe";
      else if (d == 0x9C) out += "Ue";
      else if (d == 0x9F) out += "ss";
    } else if (c == 0xE2 && i + 2 < n && (uint8_t)in[i + 1] == 0x80) {
      uint8_t d = (uint8_t)in[i + 2];
      i += 2;
      if (d == 0x93 || d == 0x94) out += "-";
      else if (d == 0x98 || d == 0x99) out += "'";
      else if (d == 0x9C || d == 0x9D) out += "\"";
    } else if (c >= 32 && c <= 126) {
      out += (char)c;
    } else if (c == '\n' || c == '\r' || c == '\t') {
      out += ' ';
    }
  }
  out.trim();
  return out;
}
static void drawWrappedAt(const char *s, int size, uint16_t col, int maxc, int centerY, int maxLines = 8) {
  String lines[8];
  if (maxLines > 8) maxLines = 8;
  int n = 0;
  String cur_ = "", word = "";
  String t = String(s) + " ";
  for (unsigned i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c != ' ') { word += c; continue; }
    while (word.length() > (unsigned)maxc) {
      if (cur_.length()) { if (n < maxLines) lines[n++] = cur_; cur_ = ""; }
      if (n < maxLines) lines[n++] = word.substring(0, maxc);
      word = word.substring(maxc);
    }
    if (cur_.length() + word.length() + (cur_.length() ? 1 : 0) > (unsigned)maxc && cur_.length()) {
      if (n < maxLines) lines[n++] = cur_;
      cur_ = word;
    } else if (word.length()) {
      cur_ += (cur_.length() ? " " : "") + word;
    }
    word = "";
  }
  if (cur_.length() && n < maxLines) lines[n++] = cur_;
  int lh = size * 8 + 8;
  int y = centerY - (n * lh) / 2;
  for (int i = 0; i < n; i++) drawCentered(lines[i].c_str(), size, y + i * lh, col);
}
static void drawWrapped(const char *s, int size, uint16_t col, int maxc) {
  drawWrappedAt(s, size, col, maxc, CY, 8);
}
static void drawBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *label, int txtSize, uint16_t txtCol) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw = strlen(label) * 6 * txtSize;
  int th = 8 * txtSize;
  gfx->setTextSize(txtSize);
  gfx->setTextColor(txtCol);
  gfx->setCursor(x + (w - tw) / 2, y + (h - th) / 2);
  gfx->print(label);
}
static bool hitRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < (x + w) && py >= y && py < (y + h);
}
static void showText(const char *a, const char *b = "") {
  gfx->fillScreen(COL_BLACK);
  drawCentered(a, 3, 190, COL_WHITE);
  drawCentered(b, 3, 240, eyeColor());
  gfx->flush();
}

// ---------------------------------------------------- Augen
static inline int sc(float v, float scale) { return max(1, (int)roundf(v * scale)); }

static void baseEye(int ex, int ey, uint16_t c, float scale = 1.0f) {
  int px = ex + (int)(gx * 0.25f);
  int py = ey + (int)(gy * 0.25f);
  uint16_t light = eyeColorLight();

  switch (eyeShape) {
    case 1:  // Kreis (gross & niedlich)
      fCirc(ex, ey, sc(55, scale), c);
      fEll(ex, ey + sc(24, scale), sc(32, scale), sc(15, scale), light);
      fCirc(px, py, sc(28, scale), COL_BLACK);
      break;
    case 2: {  // Kapsel
      int rx = sc(46, scale), ry = sc(62, scale);
      fRect(ex - rx, ey - ry + rx, ex + rx, ey + ry - rx, c);
      fCirc(ex, ey - ry + rx, rx, c);
      fCirc(ex, ey + ry - rx, rx, c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      int prx = sc(22, scale), pry = sc(32, scale);
      fRect(px - prx, py - pry + prx, px + prx, py + pry - prx, COL_BLACK);
      fCirc(px, py - pry + prx, prx, COL_BLACK);
      fCirc(px, py + pry - prx, prx, COL_BLACK);
      break;
    }
    case 3:  // Katze mit glitzerndem Schlitz
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      fEll(px, py, sc(10, scale), sc(46, scale), COL_BLACK);
      break;
    default:  // Oval (suesses Comic-Auge)
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(26, scale), sc(30, scale), sc(16, scale), light);
      fEll(px, py, sc(23, scale), sc(31, scale), COL_BLACK);
  }
  // Suesser grosser + kleiner Comic-Lichtreflex
  fCirc(px - sc(12, scale), py - sc(18, scale), sc(13, scale), COL_WHITE);
  fCirc(px + sc(13, scale), py + sc(15, scale), sc(5, scale), COL_WHITE);
}

static void coverTop(int ex, int cutY, int ey) {  // halb geschlossenes Lid: oben schwarz ueberdecken
  fRect(ex - 72, ey - 105, ex + 72, cutY, COL_BLACK);
}

// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now) {
  uint16_t c = eyeColor();
  switch (cur) {
    case E_NEUTRAL:
      baseEye(ex, ey, c);
      break;
    case E_HAPPY:  // froehlicher Bogen, exakt wie bisher
      fEll(ex, ey + 12, 52, 44, c);
      fEll(ex, ey + 12 + 22, 52, 44, COL_BLACK);
      break;
    case E_SQUINT: {  // > <
      int a = ex + side * 36, tip = ex - side * 30;
      fLine(a, ey - 40, tip, ey, 14, c);
      fLine(tip, ey, a, ey + 40, 14, c);
      break;
    }
    case E_STAR:
      fStar(ex, ey, 50.0f + 4.0f * sinf(now / 180.0f), c);
      fStar(ex, ey, 18.0f, COL_WHITE);
      break;
    case E_SPIRAL: {
      float ph = now * 0.004f;
      for (int i = 0; i < 150; i++) {
        float a = ph + i * 0.17f;
        float r = 2.0f + i * 0.25f;
        fCirc(ex + (int)(cosf(a) * r), ey + (int)(sinf(a) * r), 4, c);
      }
      break;
    }
    case E_CROSS:  // x x
      fLine(ex - 34, ey - 34, ex + 34, ey + 34, 14, c);
      fLine(ex - 34, ey + 34, ex + 34, ey - 34, 14, c);
      break;
    case E_SURPRISED: {  // erstaunt: weit aufgerissen + winzige Pupille + Braue
      int px = ex + (int)(gx * 0.2f), py = ey + (int)(gy * 0.2f);
      fEll(ex, ey, 54, 68, c);
      fCirc(px, py, 13, COL_BLACK);
      fCirc(px - 8, py - 10, 8, COL_WHITE);
      fCirc(px + 8, py + 8, 4, COL_WHITE);
      fArc(ex, ey - 76, 34, 14, 1.15f * PI, 1.85f * PI, 8, c);
      break;
    }
    case E_SKEPTIC:  // ein Auge halb geschlossen
      baseEye(ex, ey, c);
      if (side == skepSide) coverTop(ex, ey - 8, ey);
      break;
    case E_SLEEPY:  // muede: beide Augen halb zu + schwebendes zZ
      baseEye(ex, ey, c);
      coverTop(ex, ey + 8, ey);
      if (side == 1) {
        int zy = ey - 58 - (int)((now / 45) % 28);
        gfx->setTextSize(3);
        gfx->setTextColor(c);
        gfx->setCursor(ex + 46, zy);
        gfx->print("z");
        gfx->setTextSize(2);
        gfx->setCursor(ex + 64, zy - 18);
        gfx->print("Z");
      }
      break;
    case E_ANGRY: {  // innere obere Ecke nach unten + Comic-Braue
      baseEye(ex, ey, c);
      int rx = EYE_RX + 10, outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - EYE_RY - 10, inner, ey - 4, inner, ey - EYE_RY - 10, COL_BLACK);
      fLine(outer, ey - 74, inner, ey - 38, 10, c);
      break;
    }
    case E_SAD: {  // aeussere obere Ecke nach unten, schimmernd + Sorgenbraue + Traene
      baseEye(ex, ey, c);
      int rx = EYE_RX + 10, outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - 6, inner, ey - EYE_RY - 10, outer, ey - EYE_RY - 10, COL_BLACK);
      fCirc(ex - side * 8, ey + 28, 7, COL_WHITE);
      fLine(outer, ey - 44, inner, ey - 72, 9, c);
      int ty2 = ey + EYE_RY - 10 + (int)((now / 25) % 60);
      fEll(ex + side * 30, ty2, 8, 12, gfx->color565(90, 170, 255));
      break;
    }
    case E_LOVE: {  // pulsierende Herzaugen
      float hs = 44.0f + 4.0f * sinf(now / 160.0f);
      fHeart(ex, ey, hs, gfx->color565(255, 75, 130));
      break;
    }
    case E_WINK:  // ein Auge zwinkert suess, das andere strahlt gross
      if (side == skepSide) fArc(ex, ey + 14, 44, 34, 1.12f * PI, 1.88f * PI, 12, c);
      else baseEye(ex, ey, c, 1.05f);
      break;
    case E_BLUSH: {  // verlegen mit Schweisstropfen
      baseEye(ex, ey, c, 0.96f);
      if (side == 1) {
        int dy = (int)(3.0f * sinf(now / 140.0f));
        uint16_t drop = gfx->color565(120, 220, 255);
        int dx = ex + 58, dy0 = ey - 34 + dy;
        fCirc(dx, dy0 + 10, 8, drop);
        fTri(dx - 8, dy0 + 9, dx + 8, dy0 + 9, dx, dy0 - 8, drop);
      }
      break;
    }
    case E_CURIOUS: {  // ein Auge gross + Braue hoch, eines kleiner
      if (side == skepSide) {
        baseEye(ex, ey - 4, c, 1.12f);
        fArc(ex, ey - 80, 32, 12, 1.15f * PI, 1.85f * PI, 7, c);
      } else {
        baseEye(ex, ey + 4, c, 0.84f);
        fLine(ex - 26, ey - 56, ex + 26, ey - 56, 7, c);
      }
      break;
    }
    case E_LAUGH: {  // huepfende ^ ^ Lachaugen
      int bob = (int)(4.0f * sinf(now / 70.0f));
      fArc(ex, ey + 18 + bob, 46, 36, 1.15f * PI, 1.85f * PI, 13, c);
      break;
    }
    case E_SPARKLE: {  // funkelnde Glitzersterne im Auge
      baseEye(ex, ey, c, 1.06f);
      int sp = 14 + (int)(4.0f * sinf(now / 120.0f + side));
      fSparkle4(ex - 20, ey - 22, sp, COL_WHITE);
      fSparkle4(ex + 22, ey + 16, max(6, sp - 5), COL_WHITE);
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------- Mund (breit & ausdrucksstark)
static void drawMouthIdx(int idx, int mx, int my, uint16_t c) {
  uint16_t pink = gfx->color565(255, 110, 150);
  uint16_t darkPink = gfx->color565(210, 65, 110);
  switch (idx) {
    case 0:  // Katze (w) - ca. 112 px breit
      fArc(mx - 28, my - 8, 28, 22, 0.05f * PI, 0.95f * PI, 9, c);
      fArc(mx + 28, my - 8, 28, 22, 0.05f * PI, 0.95f * PI, 9, c);
      break;
    case 1:  // Fledermaus: breites Laecheln mit Zaehnen
      fArc(mx, my - 10, 58, 28, 0.08f * PI, 0.92f * PI, 9, c);
      fTri(mx - 34, my + 8, mx - 18, my + 12, mx - 26, my + 32, COL_WHITE);
      fTri(mx + 34, my + 8, mx + 18, my + 12, mx + 26, my + 32, COL_WHITE);
      break;
    case 2:  // Laecheln - ca. 120 px breit
      fArc(mx, my - 12, 60, 30, 0.08f * PI, 0.92f * PI, 10, c);
      break;
    case 3:  // Grinsen (breiter Halbkreis mit Zunge)
      fEll(mx, my - 4, 58, 36, c);
      fRect(mx - 60, my - 42, mx + 60, my - 4, COL_BLACK);
      fEll(mx, my + 20, 24, 10, pink);
      break;
    case 4:  // Zunge raus - breit
      fEll(mx + 22, my + 24, 16, 22, pink);
      fLine(mx + 22, my + 14, mx + 22, my + 34, 3, darkPink);
      fArc(mx, my - 12, 58, 28, 0.08f * PI, 0.92f * PI, 10, c);
      break;
    case 5:  // Staunen (o)
      fEll(mx, my + 8, 24, 20, c);
      fEll(mx, my + 8, 14, 11, COL_BLACK);
      break;
    default:  // Flach - breit
      fLine(mx - 48, my + 4, mx + 48, my + 4, 9, c);
  }
}

// Muender, die zu einem Ausdruck gehoeren
static void mouthWavy(int mx, int my, uint16_t c) {  // breiter Zickzack
  int xs[5] = {-54, -27, 0, 27, 54}, ys[5] = {5, -7, 5, -7, 5};
  for (int i = 0; i < 4; i++) fLine(mx + xs[i], my + ys[i], mx + xs[i + 1], my + ys[i + 1], 8, c);
}
static void mouthRing(int mx, int my, int rx, int ry, uint16_t c) {  // oval (o)
  fEll(mx, my + 6, rx, ry, c);
  fEll(mx, my + 6, max(2, rx - 9), max(2, ry - 9), COL_BLACK);
}
static void mouthLine(int mx, int my, uint16_t c) {  // breiter schiefer Strich
  fLine(mx - 44, my + 8, mx + 44, my - 4, 8, c);
}
static void mouthFrown(int mx, int my, uint16_t c) {  // breite Mundwinkel nach unten
  fArc(mx, my + 26, 52, 24, 1.12f * PI, 1.88f * PI, 9, c);
}
static void mouthShy(int mx, int my, uint16_t c) {  // verlegener kleiner Wellen-Mund
  fArc(mx - 18, my - 2, 18, 14, 0.05f * PI, 0.95f * PI, 8, c);
  fArc(mx + 18, my - 2, 18, 14, 0.05f * PI, 0.95f * PI, 8, c);
}

// Mund zum aktuellen Ausdruck: Normal, Freude, Zwinkern & Glitzer nutzen den gewaehlten Mund
static void drawMouthFor(int mx, int my, uint16_t c) {
  switch (cur) {
    case E_SQUINT:
    case E_SPIRAL:
    case E_CROSS:
      mouthWavy(mx, my, c);
      break;
    case E_STAR:
    case E_LAUGH:
    case E_LOVE:
      drawMouthIdx(3, mx, my, c);  // breites Grinsen
      break;
    case E_SURPRISED:
      mouthRing(mx, my, 26, 22, c);
      break;
    case E_SKEPTIC:
      mouthLine(mx, my, c);
      break;
    case E_SLEEPY:
      mouthRing(mx, my, 18, 16, c);
      break;
    case E_CURIOUS:
      mouthRing(mx, my, 16, 14, c);
      break;
    case E_BLUSH:
      mouthShy(mx, my, c);
      break;
    case E_ANGRY:
    case E_SAD:
      mouthFrown(mx, my, c);
      break;
    default:
      drawMouthIdx(mouthSel, mx, my, c);
  }
}

// ---------------------------------------------------- Ablauf der Augen
static void startBlink(uint32_t now) {
  blinking = true;
  blinkT0 = now;
}

static void showExpr(Expr e, uint32_t now, uint32_t durMs = 4500, int side = 0) {
  nxt = e;
  swapPending = true;
  if (side == -1 || side == 1) {
    skepSide = side;
    keepSide = true;
  } else {
    keepSide = false;
  }
  startBlink(now);
  exprUntil = now + durMs;
  joyUntil = 0;
}

static bool blinkable(Expr e) {  // Ausdruecke mit offenen Augen
  return e == E_NEUTRAL || e == E_SURPRISED || e == E_SKEPTIC || e == E_SLEEPY ||
         e == E_ANGRY || e == E_SAD || e == E_BLUSH || e == E_CURIOUS || e == E_SPARKLE;
}

static Expr pickExpr() {  // gewichtete Auswahl ueber alle 16 Reaktionen
  static const Expr list[] = {
    E_HAPPY, E_SURPRISED, E_SKEPTIC, E_SQUINT, E_STAR, E_SLEEPY, E_SPIRAL, E_CROSS,
    E_ANGRY, E_SAD, E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE
  };
  static const uint8_t w[] = {16, 8, 8, 5, 6, 5, 3, 2, 3, 3, 8, 8, 6, 7, 6, 6};  // Summe 100
  static const int N = sizeof(list) / sizeof(list[0]);
  int r = random(100), acc = 0;
  for (int i = 0; i < N; i++) {
    acc += w[i];
    if (r < acc) return list[i];
  }
  return E_HAPPY;
}

static void update(uint32_t now) {
  static bool wasJoy = false;
  bool joy = (joyUntil != 0) && ((int32_t)(joyUntil - now) > 0);

  if (joy) {  // Streicheln: Freude (exakt wie bisher)
    if (cur != E_HAPPY) { cur = E_HAPPY; }
    blinking = false;
    lid = 1.0f;
    swapPending = false;
    exprUntil = joyUntil;
  } else if (wasJoy) {  // Streicheln beendet -> sauber zurueck auf Standard
    joyUntil = 0;
    nxt = E_NEUTRAL;
    keepSide = false;
    swapPending = true;
    startBlink(now);
    exprUntil = now + random(3500, 8000);
  }
  wasJoy = joy;

  if (blinking) {  // Lid: schnell zu, kurz geschlossen, langsamer wieder auf
    uint32_t t = now - blinkT0;
    if (t < BLINK_CLOSE) {
      float p = t / (float)BLINK_CLOSE;
      lid = 1.0f - p * p;
    } else if (t < BLINK_CLOSE + BLINK_HOLD) {
      lid = 0.0f;
      if (swapPending) {
        cur = nxt;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
    } else if (t < BLINK_CLOSE + BLINK_HOLD + BLINK_OPEN) {
      if (swapPending) {  // Fallback falls Frame > BLINK_HOLD gedauert hat
        cur = nxt;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
      float p = (t - BLINK_CLOSE - BLINK_HOLD) / (float)BLINK_OPEN;
      lid = 1.0f - (1.0f - p) * (1.0f - p);
    } else {
      if (swapPending) {
        cur = nxt;
        keepSide = false;
        swapPending = false;
      }
      blinking = false;
      lid = 1.0f;
      // manchmal ein Doppelblinzeln
      nextBlink = (random(100) < 18) ? now + random(150, 260) : now + random(2500, 6000);
    }
  } else if ((int32_t)(now - nextBlink) >= 0 && !joy) {
    if (blinkable(cur)) startBlink(now);
    else nextBlink = now + random(1500, 4000);
  }

  if (!blinking && !joy && (int32_t)(now - exprUntil) >= 0) {  // naechster Ausdruck
    if (cur != E_NEUTRAL) {
      nxt = E_NEUTRAL;
      exprUntil = now + random(3500, 8000);
    } else {
      nxt = pickExpr();
      exprUntil = now + random(2000, 3800);
    }
    swapPending = true;
    startBlink(now);
  }

  if (touching && page == P_EYES) {  // Blick folgt dem Finger, sonst zufaellige Ziele
    tx = constrain((lxLog - CX) / 6, -24, 24);
    ty = constrain((lyLog - CY) / 8, -14, 14);
    gx += (tx - gx) * 0.25f;
    gy += (ty - gy) * 0.25f;
  } else {
    if ((int32_t)(now - nextGaze) >= 0) {
      nextGaze = now + random(1200, 3000);
      float ntx = 0, nty = 0;
      if (random(100) >= 30) { ntx = random(-24, 25); nty = random(-14, 15); }
      // bei groesserem Blickwechsel oft kurz blinzeln
      if (fabsf(ntx - tx) > 18 && !blinking && blinkable(cur) && random(100) < 35) startBlink(now);
      tx = ntx;
      ty = nty;
    }
    gx += (tx - gx) * 0.12f;
    gy += (ty - gy) * 0.12f;
  }
}

// ---------------------------------------------------- Seiten
static void drawEyesPage(uint32_t now) {
  int ey = EYES_Y + (int)gy;
  int exL = CX - EYE_DIST + (int)gx;
  int exR = CX + EYE_DIST + (int)gx;
  drawEye(-1, exL, ey, now);
  drawEye(+1, exR, ey, now);

  if (cur == E_HAPPY || cur == E_LOVE || cur == E_LAUGH || cur == E_BLUSH) {  // Baeckchen
    uint16_t pink = gfx->color565(255, 110, 150);
    fEll(exL - 4, ey + 66, 30, 12, pink);
    fEll(exR + 4, ey + 66, 30, 12, pink);
    if (cur == E_BLUSH) {
      uint16_t rose = gfx->color565(255, 65, 115);
      for (int k = -1; k <= 1; k++) {
        fLine(exL - 4 + k * 14 - 4, ey + 72, exL - 4 + k * 14 + 4, ey + 60, 3, rose);
        fLine(exR + 4 + k * 14 - 4, ey + 72, exR + 4 + k * 14 + 4, ey + 60, 3, rose);
      }
    }
  }

  float c1 = 1.0f - lid;  // Augenlider: das obere faehrt weit, das untere nur wenig
  if (c1 > 0.01f) {
    int top = ey - 95 + (int)(c1 * 107);
    int bot = ey + 95 - (int)(c1 * 83);
    for (int s = 0; s < 2; s++) {
      int ex = (s == 0) ? exL : exR;
      fRect(ex - 72, ey - 105, ex + 72, top, COL_BLACK);
      fRect(ex - 72, bot, ex + 72, ey + 105, COL_BLACK);
    }
  }
  drawMouthFor(CX + (int)(gx * 0.5f), MOUTH_Y + (int)(gy * 0.4f), eyeColor());
}

static void drawClockPage() {
  struct tm ti;
  char buf[40];
  bool ok = hasValidTime() && getLocalTime(&ti, 0);
  if (ok) snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  else strcpy(buf, "--:--");
  drawCentered(buf, 10, 84, eyeColor());
  if (ok) {
    snprintf(buf, sizeof(buf), "%s %02d.%02d.", WD[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1);
    drawCentered(buf, 4, 180, COL_WHITE);
  }
  const char *btStr = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
  drawCentered(btStr, 2, 242, bleConnected ? eyeColor() : COL_GREY);

  if (lastEvTitle.length() > 0) {
    String ev = (lastEvTime.length() ? (lastEvTime + " ") : "") + lastEvTitle;
    if (ev.length() > 24) ev = ev.substring(0, 24);
    drawCentered("Letzter Termin:", 2, 286, COL_GREY);
    drawCentered(ev.c_str(), 2, 312, eyeColor());
  } else if (!ok) {
    drawCentered("Zeit per Handy-BT senden", 2, 290, COL_GREY);
  }
  drawCentered("Wischen -> Einstellungen", 1, 392, COL_GREY);
}

static void drawQuotePage() {
  drawWrapped(pickQuote(), 3, COL_WHITE, 15);
}

// ---------------------------------------------------- Kalender-Push Overlay
static void triggerCalNotif(const String &title, const String &timeStr, const String &body, uint32_t now) {
  notif.title = asciiClean(title);
  if (notif.title.length() == 0) notif.title = "Termin";
  notif.timeStr = asciiClean(timeStr);
  notif.body = asciiClean(body);
  notif.active = true;
  notif.shownAt = now;
  lastEvTitle = notif.title;
  lastEvTime = notif.timeStr;
}

static void drawNotifOverlay(uint32_t now) {
  float pulse = 0.5f + 0.5f * sinf(now / 180.0f);
  Rgb base = eyeRgb();
  uint16_t ringCol = gfx->color565(
    (uint8_t)(base.r * (0.45f + 0.55f * pulse)),
    (uint8_t)(base.g * (0.45f + 0.55f * pulse)),
    (uint8_t)(base.b * (0.45f + 0.55f * pulse))
  );
  uint16_t accent = eyeColor();
  gfx->drawCircle(CX, CY, 224, ringCol);
  gfx->drawCircle(CX, CY, 221, ringCol);

  // Kleines Kalender-Icon oben
  int ix = CX - 18, iy = 40;
  gfx->fillRoundRect(ix, iy, 36, 34, 6, gfx->color565(28, 34, 44));
  gfx->drawRoundRect(ix, iy, 36, 34, 6, accent);
  gfx->fillRoundRect(ix + 1, iy + 1, 34, 11, 4, accent);
  gfx->fillRect(ix + 8, iy - 4, 4, 8, COL_WHITE);
  gfx->fillRect(ix + 24, iy - 4, 4, 8, COL_WHITE);
  drawCentered("TERMIN", 2, 82, accent);

  if (notif.timeStr.length() > 0) {
    String ts = notif.timeStr;
    if (ts.length() > 14) ts = ts.substring(0, 14);
    int pw = max(100, (int)ts.length() * 12 + 28);
    drawBtn(CX - pw / 2, 110, pw, 32, gfx->color565(28, 34, 44), accent, ts.c_str(), 2, COL_WHITE);
  }

  drawWrappedAt(notif.title.c_str(), 3, COL_WHITE, 14, 192, 3);
  if (notif.body.length() > 0) {
    drawWrappedAt(notif.body.c_str(), 2, gfx->color565(190, 200, 215), 22, 280, 3);
  }
  drawBtn(133, 342, 200, 52, accent, COL_WHITE, "OK", 3, COL_BLACK);
}

// ---------------------------------------------------- Hardware-RTC (PCF85063) & Zeit-Sync
static uint8_t bcd2dec(uint8_t v) { return ((v >> 4) * 10) + (v & 0x0F); }
static uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

static time_t utcToEpoch(int y, int m, int d, int hh, int mm, int ss) {
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  return (time_t)(days * 86400LL + hh * 3600LL + mm * 60LL + ss);
}

static void rtcWriteUtc(time_t epoch) {
  struct tm *u = gmtime(&epoch);
  if (!u || u->tm_year < 100) return;
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0x04);
  Wire.write(dec2bcd((uint8_t)u->tm_sec) & 0x7F);
  Wire.write(dec2bcd((uint8_t)u->tm_min));
  Wire.write(dec2bcd((uint8_t)u->tm_hour));
  Wire.write(dec2bcd((uint8_t)u->tm_mday));
  Wire.write((uint8_t)u->tm_wday);
  Wire.write(dec2bcd((uint8_t)(u->tm_mon + 1)));
  Wire.write(dec2bcd((uint8_t)((u->tm_year - 100) % 100)));
  if (Wire.endTransmission() == 0) rtcOk = true;
}

static bool rtcLoadToSystem() {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(0x04);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)7) != 7) return false;
  uint8_t b[7];
  for (int i = 0; i < 7; i++) b[i] = Wire.read();
  rtcOk = true;
  if (b[0] & 0x80) return false;  // Oscillator-Stop-Flag: RTC noch ungestellt
  int ss = bcd2dec(b[0] & 0x7F);
  int mm = bcd2dec(b[1] & 0x7F);
  int hh = bcd2dec(b[2] & 0x3F);
  int dd = bcd2dec(b[3] & 0x3F);
  int mo = bcd2dec(b[5] & 0x1F);
  int yy = 2000 + bcd2dec(b[6]);
  if (yy < 2024 || mo < 1 || mo > 12 || dd < 1 || dd > 31 || hh > 23 || mm > 59 || ss > 59) return false;
  struct timeval tv = { utcToEpoch(yy, mo, dd, hh, mm, ss), 0 };
  settimeofday(&tv, nullptr);
  return hasValidTime();
}

static bool setTimeFromEpoch(time_t epoch, uint32_t now) {
  if (epoch <= 1700000000L) return false;
  struct timeval tv = { epoch, 0 };
  settimeofday(&tv, nullptr);
  rtcWriteUtc(epoch);
  statusMsg = "Zeit synchronisiert!";
  statusMsgUntil = now + 3500;
  return true;
}

static bool setTimeFromString(const String &val, uint32_t now) {
  String s = val;
  s.trim();
  if (s.length() == 0) return false;
  bool allDigits = (s.length() >= 9);
  for (unsigned int i = 0; i < s.length(); i++) {
    if (!isDigit((unsigned char)s[i])) { allDigits = false; break; }
  }
  if (allDigits) {
    int64_t ts = strtoll(s.c_str(), nullptr, 10);
    if (ts > 100000000000LL) ts /= 1000;  // Millisekunden abfangen
    return setTimeFromEpoch((time_t)ts, now);
  }
  int Y = 0, M = 0, D = 0, h = 0, mn = 0, sec = 0;
  if (sscanf(s.c_str(), "%d-%d-%d %d:%d:%d", &Y, &M, &D, &h, &mn, &sec) >= 5 ||
      sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &mn, &sec) >= 5) {
    struct tm t = {};
    t.tm_year = Y - 1900;
    t.tm_mon = M - 1;
    t.tm_mday = D;
    t.tm_hour = h;
    t.tm_min = mn;
    t.tm_sec = sec;
    t.tm_isdst = -1;
    time_t ep = mktime(&t);
    return setTimeFromEpoch(ep, now);
  }
  return false;
}

// ---------------------------------------------------- Bluetooth (BLE)
static void updateBleStateChar() {
  if (!bleInited || !bleStateChar) return;
  char ccBuf[10];
  snprintf(ccBuf, sizeof(ccBuf), "#%06lx", (unsigned long)(customCol & 0xFFFFFF));
  String j = "{\"shape\":" + String(eyeShape) + ",\"mouth\":" + String(mouthSel) +
             ",\"col\":" + String(colIdx) + ",\"ccol\":\"" + String(ccBuf) +
             "\",\"tone\":" + String(tone_) + ",\"page\":" + String(page) +
             ",\"bt\":" + String(btEnabled ? 1 : 0) + ",\"time\":" + String(hasValidTime() ? 1 : 0) + "}";
  bleStateChar->setValue((uint8_t *)j.c_str(), j.length());
  if (bleConnected && btEnabled) bleStateChar->notify();
}

class BuddyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pSvr) override {
    if (!btEnabled) {
      pSvr->disconnect(pSvr->getConnId());
      return;
    }
    bleConnected = true;
  }
  void onDisconnect(BLEServer *pSvr) override {
    bleConnected = false;
    if (btEnabled) {
      bleNeedRestartAdv = true;
      bleAdvT0 = millis() + 300;
    }
  }
};

class NotifCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) override {
    size_t len = pChar->getLength();
    const uint8_t *data = pChar->getData();
    if (!data || len == 0) return;
    size_t n = (len < sizeof(bleNotifBuf) - 1) ? len : (sizeof(bleNotifBuf) - 1);
    portENTER_CRITICAL(&bleMux);
    memcpy(bleNotifBuf, data, n);
    bleNotifBuf[n] = '\0';
    bleNotifPending = true;
    portEXIT_CRITICAL(&bleMux);
  }
};

class CmdCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) override {
    size_t len = pChar->getLength();
    const uint8_t *data = pChar->getData();
    if (!data || len == 0) return;
    size_t n = (len < sizeof(bleCmdBuf) - 1) ? len : (sizeof(bleCmdBuf) - 1);
    portENTER_CRITICAL(&bleMux);
    memcpy(bleCmdBuf, data, n);
    bleCmdBuf[n] = '\0';
    bleCmdPending = true;
    portEXIT_CRITICAL(&bleMux);
  }
};

static void initBLE() {
  if (bleInited) return;
  BLEDevice::init("DeskBuddy");
  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new BuddyServerCallbacks());
  BLEService *svc = bleServer->createService(BLE_SVC_UUID);

  BLECharacteristic *notifChar = svc->createCharacteristic(
    BLE_NOTIF_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  notifChar->setCallbacks(new NotifCharCallbacks());

  BLECharacteristic *cmdChar = svc->createCharacteristic(
    BLE_CMD_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  cmdChar->setCallbacks(new CmdCharCallbacks());

  bleStateChar = svc->createCharacteristic(
    BLE_STATE_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  bleStateChar->addDescriptor(new BLE2902());

  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  adv->setMinPreferred(0x12);
  bleInited = true;
  updateBleStateChar();
  BLEDevice::startAdvertising();
}

static void setBluetoothEnabled(bool en) {
  btEnabled = en;
  prefs.putBool("bt", btEnabled);
  if (btEnabled) {
    if (!bleInited) initBLE();
    else {
      updateBleStateChar();
      BLEDevice::startAdvertising();
    }
  } else {
    bleNeedRestartAdv = false;
    if (bleInited) {
      BLEDevice::getAdvertising()->stop();
      if (bleConnected && bleServer) {
        bleServer->disconnect(bleServer->getConnId());
      }
      bleConnected = false;
    }
  }
}

static String jsonField(const String &json, const char *key) {
  String pat = "\"" + String(key) + "\"";
  int p = json.indexOf(pat);
  if (p < 0) return "";
  p = json.indexOf(':', p + pat.length());
  if (p < 0) return "";
  p++;
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  if (p >= (int)json.length() || json[p] != '"') return "";
  p++;
  String res = "";
  while (p < (int)json.length()) {
    char c = json[p++];
    if (c == '\\' && p < (int)json.length()) {
      char e = json[p++];
      if (e == 'n') res += ' ';
      else res += e;
    } else if (c == '"') {
      break;
    } else {
      res += c;
    }
  }
  return res;
}

static void applyBleCommand(const String &kv, uint32_t now) {
  int eq = kv.indexOf('=');
  if (eq <= 0) return;
  String k = kv.substring(0, eq);
  String v = kv.substring(eq + 1);
  k.trim();
  v.trim();
  if (k == "shape") {
    eyeShape = constrain(v.toInt(), 0, SHAPE_N - 1);
    prefs.putUChar("shape", eyeShape);
  } else if (k == "mouth") {
    mouthSel = constrain(v.toInt(), 0, MOUTH_N - 1);
    prefs.putUChar("mouth", mouthSel);
  } else if (k == "col") {
    colIdx = constrain(v.toInt(), 0, PAL_N - 1);
    prefs.putUChar("col", colIdx);
  } else if (k == "color") {
    if (v.length() >= 7 && v[0] == '#') {
      customCol = strtoul(v.c_str() + 1, nullptr, 16) & 0xFFFFFF;
      colIdx = PAL_N;
      prefs.putUInt("ccol", customCol);
      prefs.putUChar("col", colIdx);
    }
  } else if (k == "tone") {
    tone_ = constrain(v.toInt(), 0, 2);
    prefs.putUChar("tone", tone_);
  } else if (k == "page") {
    page = constrain(v.toInt(), 0, P_COUNT - 1);
  } else if (k == "expr") {
    page = P_EYES;
    showExpr((Expr)constrain(v.toInt(), 1, E_COUNT - 1), now);
  } else if (k == "test") {
    triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
  } else if (k == "time") {
    setTimeFromString(v, now);
  }
}

static void processBlePending(uint32_t now) {
  if (bleNeedRestartAdv && btEnabled && !bleConnected && (int32_t)(now - bleAdvT0) >= 0) {
    bleNeedRestartAdv = false;
    if (bleInited) BLEDevice::startAdvertising();
  }

  if (bleNotifPending) {
    char local[sizeof(bleNotifBuf)];
    portENTER_CRITICAL(&bleMux);
    strncpy(local, bleNotifBuf, sizeof(local) - 1);
    local[sizeof(local) - 1] = '\0';
    bleNotifPending = false;
    portEXIT_CRITICAL(&bleMux);

    String raw = String(local);
    raw.trim();
    if (raw.length() > 0) {
      if (raw.startsWith("{")) {
        String app = jsonField(raw, "app");
        bool allow = true;
        if (app.length() > 0) {
          String appLow = app;
          appLow.toLowerCase();
          allow = (appLow.indexOf("calendar") >= 0 || appLow.indexOf("kalender") >= 0);
        }
        if (allow) {
          String title = jsonField(raw, "title");
          String timeStr = jsonField(raw, "time");
          String body = jsonField(raw, "msg");
          if (body.length() == 0) body = jsonField(raw, "body");
          if (body.length() == 0) body = jsonField(raw, "text");
          triggerCalNotif(title, timeStr, body, now);
        }
      } else {
        int p1 = raw.indexOf('|');
        if (p1 < 0) {
          triggerCalNotif(raw, "", "", now);
        } else {
          int p2 = raw.indexOf('|', p1 + 1);
          if (p2 < 0) triggerCalNotif(raw.substring(0, p1), "", raw.substring(p1 + 1), now);
          else triggerCalNotif(raw.substring(0, p1), raw.substring(p1 + 1, p2), raw.substring(p2 + 1), now);
        }
      }
    }
  }

  if (bleCmdPending) {
    char local[sizeof(bleCmdBuf)];
    portENTER_CRITICAL(&bleMux);
    strncpy(local, bleCmdBuf, sizeof(local) - 1);
    local[sizeof(local) - 1] = '\0';
    bleCmdPending = false;
    portEXIT_CRITICAL(&bleMux);

    String raw = String(local);
    raw.replace("\r", "");
    raw.replace("\n", "&");
    int start = 0;
    while (start < (int)raw.length()) {
      int amp = raw.indexOf('&', start);
      String part = (amp < 0) ? raw.substring(start) : raw.substring(start, amp);
      applyBleCommand(part, now);
      if (amp < 0) break;
      start = amp + 1;
    }
    updateBleStateChar();
  }
}

// ---------------------------------------------------- Einstellungen am Display
static void drawTwoLineBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *topLbl, const char *valLbl) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw1 = strlen(topLbl) * 6;
  gfx->setTextSize(1);
  gfx->setTextColor(gfx->color565(165, 175, 190));
  gfx->setCursor(x + (w - tw1) / 2, y + 9);
  gfx->print(topLbl);
  int tw2 = strlen(valLbl) * 12;
  gfx->setTextSize(2);
  gfx->setTextColor(COL_WHITE);
  gfx->setCursor(x + (w - tw2) / 2, y + 27);
  gfx->print(valLbl);
}

static void drawSettingsPage(uint32_t now) {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 31, 40);
  uint16_t cardBd = gfx->color565(64, 74, 90);
  uint16_t greenBd = gfx->color565(70, 220, 140);

  drawCentered("EINSTELLUNGEN", 2, 44, accent);

  const char *btLbl = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
  drawBtn(73, 88, 320, 58, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

  drawTwoLineBtn(58, 160, 170, 56, cardBg, cardBd, "AUGENFORM", SHAPE_NAMES[eyeShape]);
  gfx->fillRoundRect(238, 160, 170, 56, 10, cardBg);
  gfx->drawRoundRect(238, 160, 170, 56, 10, cardBd);
  gfx->setTextSize(1);
  gfx->setTextColor(gfx->color565(165, 175, 190));
  gfx->setCursor(238 + (170 - 30) / 2, 169);
  gfx->print("FARBE");
  fCirc(238 + 85, 196, 12, accent);
  gfx->drawCircle(238 + 85, 196, 13, COL_WHITE);

  drawTwoLineBtn(58, 228, 170, 56, cardBg, cardBd, "MUND", MOUTH_LABELS[mouthSel]);
  drawTwoLineBtn(238, 228, 170, 56, cardBg, cardBd, "SPRUCH-TON", TONE_LABELS[tone_]);

  drawBtn(93, 300, 280, 52, gfx->color565(32, 42, 58), accent, "Termin-Test", 2, COL_WHITE);

  if (statusMsg.length() && (int32_t)(statusMsgUntil - now) > 0) {
    drawCentered(statusMsg.c_str(), 2, 368, accent);
  } else {
    drawCentered(hasValidTime() ? "Uhr: Synchron" : "Uhr: warte auf Handy", 2, 368, COL_GREY);
  }
  drawCentered("BLE-Name: DeskBuddy", 1, 398, COL_GREY);
}

static void handleSettingsTap(int x, int y, uint32_t now) {
  if (hitRect(x, y, 73, 88, 320, 58)) {
    setBluetoothEnabled(!btEnabled);
    updateBleStateChar();
  } else if (hitRect(x, y, 58, 160, 170, 56)) {
    eyeShape = (eyeShape + 1) % SHAPE_N;
    prefs.putUChar("shape", eyeShape);
    updateBleStateChar();
  } else if (hitRect(x, y, 238, 160, 170, 56)) {
    colIdx = (colIdx + 1) % PAL_N;
    prefs.putUChar("col", colIdx);
    updateBleStateChar();
  } else if (hitRect(x, y, 58, 228, 170, 56)) {
    mouthSel = (mouthSel + 1) % MOUTH_N;
    prefs.putUChar("mouth", mouthSel);
    updateBleStateChar();
  } else if (hitRect(x, y, 238, 228, 170, 56)) {
    tone_ = (tone_ + 1) % 3;
    prefs.putUChar("tone", tone_);
    updateBleStateChar();
  } else if (hitRect(x, y, 93, 300, 280, 52)) {
    triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
  }
}

// ---------------------------------------------------- Beruehrung
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0, lastTapTime = 0;
  static bool down = false;
  static int sx = 0, sy = 0, mx = 0, my = 0, sxL = 0, syL = 0;
  if (now - lastPoll < 25) return;
  lastPoll = now;

  if (touchOk) {
    TouchPoints tp = touch.getTouchPoints();
    if (tp.hasPoints()) {
      const TouchPoint &p = tp.getPoint(0);
      lastSeen = now;
      mx = p.x;
      my = p.y;
    }
  }
  bool pressed = lastSeen > 0 && (now - lastSeen) < 120;

  if (pressed) {
    int lx = mx, ly = my;
    touchToLogical(lx, ly);
    lxLog = lx;
    lyLog = ly;
    if (!down) { down = true; t0 = now; sx = mx; sy = my; sxL = lx; syL = ly; }
    touching = true;
    if (!notif.active && page == P_EYES && now - t0 >= 250) joyUntil = now + 2000;  // laenger beruehrt = Streicheln
  } else {
    touching = false;
  }

  if (!pressed && down) {
    down = false;
    uint32_t dur = (lastSeen >= t0) ? (lastSeen - t0) : 0;
    int moved = abs(mx - sx) + abs(my - sy);
    int dxl = lxLog - sxL, dyl = lyLog - syL;
    int ax = abs(dxl), ay = abs(dyl);

    if (notif.active) {  // Smartwatch-Popup: Antippen oder Wischen schliesst sofort
      notif.active = false;
      if (page == P_EYES) showExpr(E_SPARKLE, now, 2200);
      return;
    }

    if (max(ax, ay) > 90 && dur < 800) {  // schnelles Wischen: Seite wechseln
      int d = (ax >= ay) ? dxl : dyl;
      page = (page + (d < 0 ? 1 : P_COUNT - 1)) % P_COUNT;
      joyUntil = 0;
      updateBleStateChar();
    } else if (page == P_SETTINGS) {
      if (dur < 450 && moved < 35) handleSettingsTap(lxLog, lyLog, now);
    } else if (dur < 250 && moved < 30) {  // kurzes Antippen
      if (page == P_EYES) {
        if (lastTapTime > 0 && (now - lastTapTime) <= 450) {
          lastTapTime = 0;
          showExpr(E_LOVE, now, 3800);  // Doppeltippen = Verliebt
        } else {
          lastTapTime = now;
          static const Expr react[] = {E_WINK, E_CURIOUS, E_SURPRISED, E_SPARKLE, E_LAUGH, E_BLUSH};
          Expr pick = react[random(sizeof(react) / sizeof(react[0]))];
          showExpr(pick, now, 3200, (lxLog < CX) ? -1 : 1);
        }
      } else if (page == P_QUOTE) {
        quoteShift++;
      }
    }
  }
}

// ---------------------------------------------------- BOOT-Taste
static void handleButton(uint32_t now) {
  static bool down = false;
  static uint32_t t0 = 0;
  bool b = (digitalRead(BOOT_PIN) == LOW);
  if (b && !down) { down = true; t0 = now; }
  if (!b && down) {
    down = false;
    uint32_t d = now - t0;
    if (d > 3000) {  // lang: Anzeige drehen (wirkt nach Neustart)
      rotK = (rotK + 1) & 3;
      prefs.putUChar("rot", rotK);
      delay(100);
      ESP.restart();
    } else if (d > 900) {  // mittel: Farbe
      colIdx = (colIdx + 1) % PAL_N;
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (d > 30) {  // kurz: Augenform
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    }
  }
}

// ---------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("buddy", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  colIdx = prefs.getUChar("col", 0);
  if (colIdx > PAL_N) colIdx = 0;
  customCol = prefs.getUInt("ccol", 0x33CCFF);
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  mouthSel = prefs.getUChar("mouth", 0) % MOUTH_N;
  tone_ = prefs.getUChar("tone", 2) % 3;
  btEnabled = prefs.getBool("bt", true);

  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);  // Drehung steckt im Canvas
  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(255);
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  if (rtcLoadToSystem()) Serial.println("RTC-Zeit geladen");
  else Serial.println(rtcOk ? "RTC gefunden, noch ungestellt" : "RTC nicht gefunden");

  touch.setPins(TP_RST, TP_INT);
  touchOk = touch.begin(Wire, CST92XX_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
  if (!touchOk) Serial.println("Touch-Init fehlgeschlagen");

  if (btEnabled) initBLE();
}

void loop() {
  uint32_t now = millis();
  processBlePending(now);
  handleButton(now);
  handleTouch(now);

  if (notif.active && (now - notif.shownAt > 60000)) notif.active = false;  // Burn-in-Schutz

  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  gfx->fillScreen(COL_BLACK);
  if (notif.active) drawNotifOverlay(now);
  else if (page == P_CLOCK) drawClockPage();
  else if (page == P_QUOTE) drawQuotePage();
  else if (page == P_SETTINGS) drawSettingsPage(now);
  else drawEyesPage(now);
  gfx->flush();
}
// ===================================================================
//  Deskbuddy - Firmware Stufe 3: Display-Menue, WLAN am Display, BLE & Kalender-Push
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
//
//  Bedienung am Buddy
//   Streicheln (Augen-Seite)                  = Freude
//   Kurzes Antippen (Augen-Seite)             = Reaktion (Doppeltippen = Verliebt)
//   Kurzes Antippen (Spruch-Seite)            = naechster Spruch
//   Wischen                                   = Seite wechseln (Augen, Uhr, Spruch, Einstellungen)
//   Einstellungen-Seite                       = WLAN-Scan + Touch-Tastatur, Bluetooth, Aussehen
//   Kalender-Push (BLE von Android)           = Smartwatch-Termin-Popup (Antippen = OK)
//   BOOT-Taste kurz                           = naechste Augenform
//   BOOT-Taste 1 bis 3 Sekunden halten        = naechste Farbe
//   BOOT-Taste laenger als 3 Sekunden halten  = Anzeige um 90 Grad drehen (Neustart)
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <Wire.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <time.h>
#include "TouchDrv.hpp"  // SensorLib: alle Touch-Treiber
#ifndef CST92XX_SLAVE_ADDRESS
#define CST92XX_SLAVE_ADDRESS 0x5A
#endif

// ---------------------------------------------------- Hardware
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
// Falls das Bild leicht verschoben wirkt: hier 0 oder 6 probieren
#define COL_OFFSET 6
#define BOOT_PIN 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas *gfx = nullptr;  // Framebuffer im PSRAM, wird in setup() mit der gespeicherten Drehung angelegt
TouchDrvCST92xx touch;

// ---------------------------------------------------- Einstellungen
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_GREY 0x7BEF
#define CX 233
#define CY 233
#define EYES_Y (CY - 22)    // Hoehe der Augenmitte
#define MOUTH_Y (CY + 95)   // Hoehe des Mundes
#define EYE_DIST 92         // Abstand Augenmitte zur Bildmitte
#define EYE_RX 46           // Oval: Breite (Radius)
#define EYE_RY 62           // Oval: Hoehe (Radius), senkrecht stehend
#define BLINK_CLOSE 110   // Lid schliesst schnell
#define BLINK_HOLD 55     // kurz ganz zu
#define BLINK_OPEN 200    // oeffnet langsamer

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255},   // Cyan (Standard Buddy)
  {170, 110, 255},  // Violett (Bat Buddy)
  {90, 255, 150},   // Gruen
  {255, 170, 60},   // Orange
  {255, 110, 170},  // Pink
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);  // colIdx == PAL_N: eigene Farbe

enum Expr {
  E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS,
  E_SURPRISED, E_SKEPTIC, E_SLEEPY, E_ANGRY, E_SAD,
  E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE,
  E_COUNT
};
enum Page { P_EYES, P_CLOCK, P_QUOTE, P_SETTINGS, P_COUNT };
enum SettingsView { SV_MENU, SV_WIFI_LIST, SV_WIFI_KB };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_LABELS[MOUTH_N] = {"Katze", "Fledermaus", "Laecheln", "Grinsen", "Zunge", "Staunen", "Flach"};
static const char *TONE_LABELS[3] = {"Sarkast.", "Lieb", "Gemischt"};

// BLE GATT UUIDs fuer Android-Kalender-Push & App-Steuerung
#define BLE_SVC_UUID   "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_NOTIF_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define BLE_CMD_UUID   "beb5483e-36e1-4688-b7f5-ea07361b26a9"
#define BLE_STATE_UUID "beb5483e-36e1-4688-b7f5-ea07361b26aa"

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad), 1 = USB-C unten im Buddy
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0, tone_ = 2;  // tone_: 0 sarkastisch, 1 lieb, 2 gemischt
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES;
static SettingsView setView = SV_MENU;
static int quoteShift = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool online = false, ntpConfigured = false;
static float lid = 1.0f;        // 1 = Augen offen, 0 = zu
static int skepSide = 1;        // welches Auge beim skeptischen Blick halb zu ist
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;  // Fingerposition in Bildkoordinaten
static const char *WD[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

// WLAN-Auswahl & Display-Tastatur
struct WifiNet { String ssid; int rssi; bool enc; };
static WifiNet wifiNets[12];
static int wifiNetCount = 0, wifiListPage = 0;
static bool wifiScanning = false, wifiConnecting = false;
static uint32_t wifiConnectT0 = 0, wifiScanT0 = 0, wifiMsgUntil = 0;
static String wifiMsg = "", selSsid = "", kbPass = "";
static uint8_t kbMode = 0;  // 0=abc, 1=ABC, 2=123
static int kbFlashIdx = -1;
static uint32_t kbFlashUntil = 0;

// Bluetooth (BLE) Zustand & Thread-sichere Puffer
static BLEServer *bleServer = nullptr;
static BLECharacteristic *bleStateChar = nullptr;
static bool btEnabled = true, bleConnected = false, bleInited = false, bleNeedRestartAdv = false;
static uint32_t bleAdvT0 = 0;
static portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;
static char bleNotifBuf[256] = {0};
static volatile bool bleNotifPending = false;
static char bleCmdBuf[192] = {0};
static volatile bool bleCmdPending = false;

// Smartwatch-Kalender-Popup
struct CalNotif { bool active; String title; String timeStr; String body; uint32_t shownAt; };
static CalNotif notif = {false, "", "", "", 0};
static String lastEvTitle = "", lastEvTime = "";

// ---------------------------------------------------- Sprueche (ASCII, Standardschrift hat keine Umlaute)
static const char *SARK[] = {
  "Ach, du lebst noch? Ueberraschend.",
  "Du schaffst das. Irgendwann. Vielleicht.",
  "Pausen sind auch Fortschritt. Fast.",
  "Ich waere motiviert, wenn ich Beine haette.",
  "Multitasking: viele Dinge gleichzeitig falsch machen.",
  "Ordnung ist nur Chaos mit guter PR.",
  "Stell dir vor, es waere schon Feierabend.",
  "Heute schon geglaenzt? Ich bin ein Display, ich kann nicht anders.",
  "Motivation ist, wenn der Kaffee wirkt.",
  "Ich habe alles unter Kontrolle. Nur nicht die Kontrolle.",
  "Mach ruhig weiter, ich schaue nur zu.",
  "Das Wetter ist egal, ich bin eh drinnen.",
  "Erfolg ist, wenn niemand merkt, dass du improvisierst.",
  "Aufschieben ist auch eine Form von Planung.",
  "Kleiner Tipp: Sitzen zaehlt nicht als Sport.",
  "Ich bin nicht faul, ich spare Energie.",
};
static const char *LIEB[] = {
  "Du machst das richtig gut!",
  "Ich bin stolz auf dich.",
  "Eine kleine Pause hast du dir verdient.",
  "Heute wird ein guter Tag. Ich glaub an dich!",
  "Trink was, ich pass auf dich auf.",
  "Du bist genug, genau so.",
  "Kleine Schritte zaehlen auch.",
  "Schoen, dass du da bist.",
  "Atme tief durch, du schaffst das.",
  "Du darfst heute auch mal langsam machen.",
  "Danke, dass du dich um alles kuemmerst.",
  "Ein Laecheln steht dir gut.",
  "Ich druecke dir die Daumen.",
  "Jeder Tag ist ein neuer Anfang.",
  "Gut gemacht, das war nicht leicht.",
  "Du bist wichtiger, als du denkst.",
};
static const int NS = sizeof(SARK) / sizeof(SARK[0]);
static const int NL = sizeof(LIEB) / sizeof(LIEB[0]);

static const char *pickQuote() {
  struct tm ti;
  int day = getLocalTime(&ti, 0) ? ti.tm_yday : 0;
  int i = day + quoteShift;
  bool sark = (tone_ == 0) || (tone_ == 2 && (abs(i) % 2 == 0));
  return sark ? SARK[abs(i) % NS] : LIEB[abs(i) % NL];
}

// ---------------------------------------------------- Zeichen-Helfer
// Die Drehung steckt im Canvas (siehe setup), hier wird in Bildkoordinaten gezeichnet.
static inline void touchToLogical(int &x, int &y) {  // Display -> Bild (CST9217 ist 180 Grad gedreht)
  int a = W - 1 - x, b = H - 1 - y;
  switch (rotK) {
    case 1: x = b; y = W - 1 - a; break;
    case 2: x = W - 1 - a; y = H - 1 - b; break;
    case 3: x = H - 1 - b; y = a; break;
    default: x = a; y = b; break;
  }
  x = constrain(x, 0, W - 1);
  y = constrain(y, 0, H - 1);
}
static Rgb eyeRgb() {
  if (colIdx >= PAL_N) {
    return {(uint8_t)((customCol >> 16) & 255), (uint8_t)((customCol >> 8) & 255), (uint8_t)(customCol & 255)};
  }
  return PALETTE[colIdx];
}
static uint16_t eyeColor() {
  Rgb c = eyeRgb();
  return gfx->color565(c.r, c.g, c.b);
}
static uint16_t eyeColorLight() {  // aufgehellter Glanzton fuer Cartoon-Iris
  Rgb c = eyeRgb();
  return gfx->color565((c.r + 255) / 2, (c.g + 255) / 2, (c.b + 255) / 2);
}
static void fEll(int cx, int cy, int rx, int ry, uint16_t c) {
  if (rx < 1 || ry < 1) return;
  gfx->fillEllipse(cx, cy, rx, ry, c);
}
static void fCirc(int cx, int cy, int r, uint16_t c) { gfx->fillCircle(cx, cy, r, c); }
static void fTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) { gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c); }
static void fRect(int x0, int y0, int x1, int y1, uint16_t c) {  // Ecken inklusive
  gfx->fillRect(min(x0, x1), min(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1, c);
}
static void fLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {  // dicke Linie, runde Enden
  float dx = x1 - x0, dy = y1 - y0;
  float L = sqrtf(dx * dx + dy * dy);
  if (L < 1) { fCirc(x0, y0, t / 2, c); return; }
  float nx = -dy / L * t / 2, ny = dx / L * t / 2;
  fTri(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, c);
  fTri(x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
  fCirc(x0, y0, t / 2, c);
  fCirc(x1, y1, t / 2, c);
}
static void fArc(int cx, int cy, int rx, int ry, float a0, float a1, int t, uint16_t c, int steps = 14) {
  float px = cx + cosf(a0) * rx;
  float py = cy + sinf(a0) * ry;
  for (int i = 1; i <= steps; i++) {
    float a = a0 + (a1 - a0) * (i / (float)steps);
    float nx = cx + cosf(a) * rx;
    float ny = cy + sinf(a) * ry;
    fLine((int)roundf(px), (int)roundf(py), (int)roundf(nx), (int)roundf(ny), t, c);
    px = nx;
    py = ny;
  }
}
static void fHeart(int cx, int cy, float s, uint16_t c) {
  int r = max(2, (int)roundf(s * 0.50f));
  int dx = (int)roundf(s * 0.46f);
  int ly = cy - (int)roundf(s * 0.22f);
  fCirc(cx - dx, ly, r, c);
  fCirc(cx + dx, ly, r, c);
  fTri(cx - (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx + (int)roundf(s * 0.94f), cy - (int)roundf(s * 0.04f),
       cx, cy + (int)roundf(s * 0.92f), c);
  fCirc(cx, cy - (int)roundf(s * 0.08f), max(2, (int)roundf(s * 0.28f)), c);
  fCirc(cx - (int)roundf(s * 0.50f), cy - (int)roundf(s * 0.34f), max(2, (int)roundf(s * 0.14f)), COL_WHITE);
}
static void fSparkle4(int cx, int cy, int r, uint16_t c) {
  int w = max(2, r / 4);
  fTri(cx, cy - r, cx + w, cy, cx - w, cy, c);
  fTri(cx, cy + r, cx + w, cy, cx - w, cy, c);
  fTri(cx - r, cy, cx, cy - w, cx, cy + w, c);
  fTri(cx + r, cy, cx, cy - w, cx, cy + w, c);
}
static void fStar(int cx, int cy, float R, uint16_t c) {
  int px[10], py[10];
  float r = R * 0.45f;
  for (int i = 0; i < 10; i++) {
    float a = -PI / 2 + i * PI / 5;
    float rad = (i % 2 == 0) ? R : r;
    px[i] = cx + (int)(cosf(a) * rad);
    py[i] = cy + (int)(sinf(a) * rad);
  }
  for (int i = 0; i < 10; i++) {
    int j = (i + 1) % 10;
    fTri(cx, cy, px[i], py[i], px[j], py[j], c);
  }
}
static void drawCentered(const char *s, int size, int y, uint16_t col) {
  int w = strlen(s) * 6 * size;
  gfx->setTextSize(size);
  gfx->setTextColor(col);
  gfx->setCursor(CX - w / 2, y);
  gfx->print(s);
}
static String asciiClean(const String &in) {
  String out = "";
  unsigned int n = in.length();
  for (unsigned int i = 0; i < n; i++) {
    uint8_t c = (uint8_t)in[i];
    if (c == 0xC3 && i + 1 < n) {
      uint8_t d = (uint8_t)in[++i];
      if (d == 0xA4) out += "ae";
      else if (d == 0xB6) out += "oe";
      else if (d == 0xBC) out += "ue";
      else if (d == 0x84) out += "Ae";
      else if (d == 0x96) out += "Oe";
      else if (d == 0x9C) out += "Ue";
      else if (d == 0x9F) out += "ss";
    } else if (c == 0xE2 && i + 2 < n && (uint8_t)in[i + 1] == 0x80) {
      uint8_t d = (uint8_t)in[i + 2];
      i += 2;
      if (d == 0x93 || d == 0x94) out += "-";
      else if (d == 0x98 || d == 0x99) out += "'";
      else if (d == 0x9C || d == 0x9D) out += "\"";
    } else if (c >= 32 && c <= 126) {
      out += (char)c;
    } else if (c == '\n' || c == '\r' || c == '\t') {
      out += ' ';
    }
  }
  out.trim();
  return out;
}
static void drawWrappedAt(const char *s, int size, uint16_t col, int maxc, int centerY, int maxLines = 8) {
  String lines[8];
  if (maxLines > 8) maxLines = 8;
  int n = 0;
  String cur_ = "", word = "";
  String t = String(s) + " ";
  for (unsigned i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c != ' ') { word += c; continue; }
    while (word.length() > (unsigned)maxc) {
      if (cur_.length()) { if (n < maxLines) lines[n++] = cur_; cur_ = ""; }
      if (n < maxLines) lines[n++] = word.substring(0, maxc);
      word = word.substring(maxc);
    }
    if (cur_.length() + word.length() + (cur_.length() ? 1 : 0) > (unsigned)maxc && cur_.length()) {
      if (n < maxLines) lines[n++] = cur_;
      cur_ = word;
    } else if (word.length()) {
      cur_ += (cur_.length() ? " " : "") + word;
    }
    word = "";
  }
  if (cur_.length() && n < maxLines) lines[n++] = cur_;
  int lh = size * 8 + 8;
  int y = centerY - (n * lh) / 2;
  for (int i = 0; i < n; i++) drawCentered(lines[i].c_str(), size, y + i * lh, col);
}
static void drawWrapped(const char *s, int size, uint16_t col, int maxc) {
  drawWrappedAt(s, size, col, maxc, CY, 8);
}
static void drawBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *label, int txtSize, uint16_t txtCol) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw = strlen(label) * 6 * txtSize;
  int th = 8 * txtSize;
  gfx->setTextSize(txtSize);
  gfx->setTextColor(txtCol);
  gfx->setCursor(x + (w - tw) / 2, y + (h - th) / 2);
  gfx->print(label);
}
static bool hitRect(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < (x + w) && py >= y && py < (y + h);
}
static void showText(const char *a, const char *b = "") {
  gfx->fillScreen(COL_BLACK);
  drawCentered(a, 3, 190, COL_WHITE);
  drawCentered(b, 3, 240, eyeColor());
  gfx->flush();
}

// ---------------------------------------------------- Augen
static inline int sc(float v, float scale) { return max(1, (int)roundf(v * scale)); }

static void baseEye(int ex, int ey, uint16_t c, float scale = 1.0f) {
  int px = ex + (int)(gx * 0.25f);
  int py = ey + (int)(gy * 0.25f);
  uint16_t light = eyeColorLight();

  switch (eyeShape) {
    case 1:  // Kreis (gross & niedlich)
      fCirc(ex, ey, sc(55, scale), c);
      fEll(ex, ey + sc(24, scale), sc(32, scale), sc(15, scale), light);
      fCirc(px, py, sc(28, scale), COL_BLACK);
      break;
    case 2: {  // Kapsel
      int rx = sc(46, scale), ry = sc(62, scale);
      fRect(ex - rx, ey - ry + rx, ex + rx, ey + ry - rx, c);
      fCirc(ex, ey - ry + rx, rx, c);
      fCirc(ex, ey + ry - rx, rx, c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      int prx = sc(22, scale), pry = sc(32, scale);
      fRect(px - prx, py - pry + prx, px + prx, py + pry - prx, COL_BLACK);
      fCirc(px, py - pry + prx, prx, COL_BLACK);
      fCirc(px, py + pry - prx, prx, COL_BLACK);
      break;
    }
    case 3:  // Katze mit glitzerndem Schlitz
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      fEll(px, py, sc(10, scale), sc(46, scale), COL_BLACK);
      break;
    default:  // Oval (suesses Comic-Auge)
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(26, scale), sc(30, scale), sc(16, scale), light);
      fEll(px, py, sc(23, scale), sc(31, scale), COL_BLACK);
  }
  // Suesser grosser + kleiner Comic-Lichtreflex
  fCirc(px - sc(12, scale), py - sc(18, scale), sc(13, scale), COL_WHITE);
  fCirc(px + sc(13, scale), py + sc(15, scale), sc(5, scale), COL_WHITE);
}

static void coverTop(int ex, int cutY, int ey) {  // halb geschlossenes Lid: oben schwarz ueberdecken
  fRect(ex - 72, ey - 105, ex + 72, cutY, COL_BLACK);
}

// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now) {
  uint16_t c = eyeColor();
  switch (cur) {
    case E_NEUTRAL:
      baseEye(ex, ey, c);
      break;
    case E_HAPPY:  // froehlicher Bogen, exakt wie bisher
      fEll(ex, ey + 12, 52, 44, c);
      fEll(ex, ey + 12 + 22, 52, 44, COL_BLACK);
      break;
    case E_SQUINT: {  // > <
      int a = ex + side * 36, tip = ex - side * 30;
      fLine(a, ey - 40, tip, ey, 14, c);
      fLine(tip, ey, a, ey + 40, 14, c);
      break;
    }
    case E_STAR:
      fStar(ex, ey, 50.0f + 4.0f * sinf(now / 180.0f), c);
      fStar(ex, ey, 18.0f, COL_WHITE);
      break;
    case E_SPIRAL: {
      float ph = now * 0.004f;
      for (int i = 0; i < 150; i++) {
        float a = ph + i * 0.17f;
        float r = 2.0f + i * 0.25f;
        fCirc(ex + (int)(cosf(a) * r), ey + (int)(sinf(a) * r), 4, c);
      }
      break;
    }
    case E_CROSS:  // x x
      fLine(ex - 34, ey - 34, ex + 34, ey + 34, 14, c);
      fLine(ex - 34, ey + 34, ex + 34, ey - 34, 14, c);
      break;
    case E_SURPRISED: {  // erstaunt: weit aufgerissen + winzige Pupille + Braue
      int px = ex + (int)(gx * 0.2f), py = ey + (int)(gy * 0.2f);
      fEll(ex, ey, 54, 68, c);
      fCirc(px, py, 13, COL_BLACK);
      fCirc(px - 8, py - 10, 8, COL_WHITE);
      fCirc(px + 8, py + 8, 4, COL_WHITE);
      fArc(ex, ey - 76, 34, 14, 1.15f * PI, 1.85f * PI, 8, c);
      break;
    }
    case E_SKEPTIC:  // ein Auge halb geschlossen
      baseEye(ex, ey, c);
      if (side == skepSide) coverTop(ex, ey - 8, ey);
      break;
    case E_SLEEPY:  // muede: beide Augen halb zu + schwebendes zZ
      baseEye(ex, ey, c);
      coverTop(ex, ey + 8, ey);
      if (side == 1) {
        int zy = ey - 58 - (int)((now / 45) % 28);
        gfx->setTextSize(3);
        gfx->setTextColor(c);
        gfx->setCursor(ex + 46, zy);
        gfx->print("z");
        gfx->setTextSize(2);
        gfx->setCursor(ex + 64, zy - 18);
        gfx->print("Z");
      }
      break;
    case E_ANGRY: {  // innere obere Ecke nach unten + Comic-Braue
      baseEye(ex, ey, c);
      int rx = EYE_RX + 10, outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - EYE_RY - 10, inner, ey - 4, inner, ey - EYE_RY - 10, COL_BLACK);
      fLine(outer, ey - 74, inner, ey - 38, 10, c);
      break;
    }
    case E_SAD: {  // aeussere obere Ecke nach unten, schimmernd + Sorgenbraue + Traene
      baseEye(ex, ey, c);
      int rx = EYE_RX + 10, outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - 6, inner, ey - EYE_RY - 10, outer, ey - EYE_RY - 10, COL_BLACK);
      fCirc(ex - side * 8, ey + 28, 7, COL_WHITE);
      fLine(outer, ey - 44, inner, ey - 72, 9, c);
      int ty2 = ey + EYE_RY - 10 + (int)((now / 25) % 60);
      fEll(ex + side * 30, ty2, 8, 12, gfx->color565(90, 170, 255));
      break;
    }
    case E_LOVE: {  // pulsierende Herzaugen
      float hs = 44.0f + 4.0f * sinf(now / 160.0f);
      fHeart(ex, ey, hs, gfx->color565(255, 75, 130));
      break;
    }
    case E_WINK:  // ein Auge zwinkert suess, das andere strahlt gross
      if (side == skepSide) fArc(ex, ey + 14, 44, 34, 1.12f * PI, 1.88f * PI, 12, c);
      else baseEye(ex, ey, c, 1.05f);
      break;
    case E_BLUSH: {  // verlegen mit Schweisstropfen
      baseEye(ex, ey, c, 0.96f);
      if (side == 1) {
        int dy = (int)(3.0f * sinf(now / 140.0f));
        uint16_t drop = gfx->color565(120, 220, 255);
        int dx = ex + 58, dy0 = ey - 34 + dy;
        fCirc(dx, dy0 + 10, 8, drop);
        fTri(dx - 8, dy0 + 9, dx + 8, dy0 + 9, dx, dy0 - 8, drop);
      }
      break;
    }
    case E_CURIOUS: {  // ein Auge gross + Braue hoch, eines kleiner
      if (side == skepSide) {
        baseEye(ex, ey - 4, c, 1.12f);
        fArc(ex, ey - 80, 32, 12, 1.15f * PI, 1.85f * PI, 7, c);
      } else {
        baseEye(ex, ey + 4, c, 0.84f);
        fLine(ex - 26, ey - 56, ex + 26, ey - 56, 7, c);
      }
      break;
    }
    case E_LAUGH: {  // huepfende ^ ^ Lachaugen
      int bob = (int)(4.0f * sinf(now / 70.0f));
      fArc(ex, ey + 18 + bob, 46, 36, 1.15f * PI, 1.85f * PI, 13, c);
      break;
    }
    case E_SPARKLE: {  // funkelnde Glitzersterne im Auge
      baseEye(ex, ey, c, 1.06f);
      int sp = 14 + (int)(4.0f * sinf(now / 120.0f + side));
      fSparkle4(ex - 20, ey - 22, sp, COL_WHITE);
      fSparkle4(ex + 22, ey + 16, max(6, sp - 5), COL_WHITE);
      break;
    }
    default: break;
  }
}

// ---------------------------------------------------- Mund (breit & ausdrucksstark)
static void drawMouthIdx(int idx, int mx, int my, uint16_t c) {
  uint16_t pink = gfx->color565(255, 110, 150);
  uint16_t darkPink = gfx->color565(210, 65, 110);
  switch (idx) {
    case 0:  // Katze (w) - ca. 112 px breit
      fArc(mx - 28, my - 8, 28, 22, 0.05f * PI, 0.95f * PI, 9, c);
      fArc(mx + 28, my - 8, 28, 22, 0.05f * PI, 0.95f * PI, 9, c);
      break;
    case 1:  // Fledermaus: breites Laecheln mit Zaehnen
      fArc(mx, my - 10, 58, 28, 0.08f * PI, 0.92f * PI, 9, c);
      fTri(mx - 34, my + 8, mx - 18, my + 12, mx - 26, my + 32, COL_WHITE);
      fTri(mx + 34, my + 8, mx + 18, my + 12, mx + 26, my + 32, COL_WHITE);
      break;
    case 2:  // Laecheln - ca. 120 px breit
      fArc(mx, my - 12, 60, 30, 0.08f * PI, 0.92f * PI, 10, c);
      break;
    case 3:  // Grinsen (breiter Halbkreis mit Zunge)
      fEll(mx, my - 4, 58, 36, c);
      fRect(mx - 60, my - 42, mx + 60, my - 4, COL_BLACK);
      fEll(mx, my + 20, 24, 10, pink);
      break;
    case 4:  // Zunge raus - breit
      fEll(mx + 22, my + 24, 16, 22, pink);
      fLine(mx + 22, my + 14, mx + 22, my + 34, 3, darkPink);
      fArc(mx, my - 12, 58, 28, 0.08f * PI, 0.92f * PI, 10, c);
      break;
    case 5:  // Staunen (o)
      fEll(mx, my + 8, 24, 20, c);
      fEll(mx, my + 8, 14, 11, COL_BLACK);
      break;
    default:  // Flach - breit
      fLine(mx - 48, my + 4, mx + 48, my + 4, 9, c);
  }
}

// Muender, die zu einem Ausdruck gehoeren
static void mouthWavy(int mx, int my, uint16_t c) {  // breiter Zickzack
  int xs[5] = {-54, -27, 0, 27, 54}, ys[5] = {5, -7, 5, -7, 5};
  for (int i = 0; i < 4; i++) fLine(mx + xs[i], my + ys[i], mx + xs[i + 1], my + ys[i + 1], 8, c);
}
static void mouthRing(int mx, int my, int rx, int ry, uint16_t c) {  // oval (o)
  fEll(mx, my + 6, rx, ry, c);
  fEll(mx, my + 6, max(2, rx - 9), max(2, ry - 9), COL_BLACK);
}
static void mouthLine(int mx, int my, uint16_t c) {  // breiter schiefer Strich
  fLine(mx - 44, my + 8, mx + 44, my - 4, 8, c);
}
static void mouthFrown(int mx, int my, uint16_t c) {  // breite Mundwinkel nach unten
  fArc(mx, my + 26, 52, 24, 1.12f * PI, 1.88f * PI, 9, c);
}
static void mouthShy(int mx, int my, uint16_t c) {  // verlegener kleiner Wellen-Mund
  fArc(mx - 18, my - 2, 18, 14, 0.05f * PI, 0.95f * PI, 8, c);
  fArc(mx + 18, my - 2, 18, 14, 0.05f * PI, 0.95f * PI, 8, c);
}

// Mund zum aktuellen Ausdruck: Normal, Freude, Zwinkern & Glitzer nutzen den gewaehlten Mund
static void drawMouthFor(int mx, int my, uint16_t c) {
  switch (cur) {
    case E_SQUINT:
    case E_SPIRAL:
    case E_CROSS:
      mouthWavy(mx, my, c);
      break;
    case E_STAR:
    case E_LAUGH:
    case E_LOVE:
      drawMouthIdx(3, mx, my, c);  // breites Grinsen
      break;
    case E_SURPRISED:
      mouthRing(mx, my, 26, 22, c);
      break;
    case E_SKEPTIC:
      mouthLine(mx, my, c);
      break;
    case E_SLEEPY:
      mouthRing(mx, my, 18, 16, c);
      break;
    case E_CURIOUS:
      mouthRing(mx, my, 16, 14, c);
      break;
    case E_BLUSH:
      mouthShy(mx, my, c);
      break;
    case E_ANGRY:
    case E_SAD:
      mouthFrown(mx, my, c);
      break;
    default:
      drawMouthIdx(mouthSel, mx, my, c);
  }
}

// ---------------------------------------------------- Ablauf der Augen
static void startBlink(uint32_t now) {
  blinking = true;
  blinkT0 = now;
}

static void showExpr(Expr e, uint32_t now, uint32_t durMs = 4500, int side = 0) {
  nxt = e;
  swapPending = true;
  if (side == -1 || side == 1) {
    skepSide = side;
    keepSide = true;
  } else {
    keepSide = false;
  }
  startBlink(now);
  exprUntil = now + durMs;
  joyUntil = 0;
}

static bool blinkable(Expr e) {  // Ausdruecke mit offenen Augen
  return e == E_NEUTRAL || e == E_SURPRISED || e == E_SKEPTIC || e == E_SLEEPY ||
         e == E_ANGRY || e == E_SAD || e == E_BLUSH || e == E_CURIOUS || e == E_SPARKLE;
}

static Expr pickExpr() {  // gewichtete Auswahl ueber alle 16 Reaktionen
  static const Expr list[] = {
    E_HAPPY, E_SURPRISED, E_SKEPTIC, E_SQUINT, E_STAR, E_SLEEPY, E_SPIRAL, E_CROSS,
    E_ANGRY, E_SAD, E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE
  };
  static const uint8_t w[] = {16, 8, 8, 5, 6, 5, 3, 2, 3, 3, 8, 8, 6, 7, 6, 6};  // Summe 100
  static const int N = sizeof(list) / sizeof(list[0]);
  int r = random(100), acc = 0;
  for (int i = 0; i < N; i++) {
    acc += w[i];
    if (r < acc) return list[i];
  }
  return E_HAPPY;
}

static void update(uint32_t now) {
  static bool wasJoy = false;
  bool joy = (joyUntil != 0) && ((int32_t)(joyUntil - now) > 0);

  if (joy) {  // Streicheln: Freude (exakt wie bisher)
    if (cur != E_HAPPY) { cur = E_HAPPY; }
    blinking = false;
    lid = 1.0f;
    swapPending = false;
    exprUntil = joyUntil;
  } else if (wasJoy) {  // Streicheln beendet -> sauber zurueck auf Standard
    joyUntil = 0;
    nxt = E_NEUTRAL;
    keepSide = false;
    swapPending = true;
    startBlink(now);
    exprUntil = now + random(3500, 8000);
  }
  wasJoy = joy;

  if (blinking) {  // Lid: schnell zu, kurz geschlossen, langsamer wieder auf
    uint32_t t = now - blinkT0;
    if (t < BLINK_CLOSE) {
      float p = t / (float)BLINK_CLOSE;
      lid = 1.0f - p * p;
    } else if (t < BLINK_CLOSE + BLINK_HOLD) {
      lid = 0.0f;
      if (swapPending) {
        cur = nxt;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
    } else if (t < BLINK_CLOSE + BLINK_HOLD + BLINK_OPEN) {
      if (swapPending) {  // Fallback falls Frame > BLINK_HOLD gedauert hat
        cur = nxt;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
      float p = (t - BLINK_CLOSE - BLINK_HOLD) / (float)BLINK_OPEN;
      lid = 1.0f - (1.0f - p) * (1.0f - p);
    } else {
      if (swapPending) {
        cur = nxt;
        keepSide = false;
        swapPending = false;
      }
      blinking = false;
      lid = 1.0f;
      // manchmal ein Doppelblinzeln
      nextBlink = (random(100) < 18) ? now + random(150, 260) : now + random(2500, 6000);
    }
  } else if ((int32_t)(now - nextBlink) >= 0 && !joy) {
    if (blinkable(cur)) startBlink(now);
    else nextBlink = now + random(1500, 4000);
  }

  if (!blinking && !joy && (int32_t)(now - exprUntil) >= 0) {  // naechster Ausdruck
    if (cur != E_NEUTRAL) {
      nxt = E_NEUTRAL;
      exprUntil = now + random(3500, 8000);
    } else {
      nxt = pickExpr();
      exprUntil = now + random(2000, 3800);
    }
    swapPending = true;
    startBlink(now);
  }

  if (touching && page == P_EYES) {  // Blick folgt dem Finger, sonst zufaellige Ziele
    tx = constrain((lxLog - CX) / 6, -24, 24);
    ty = constrain((lyLog - CY) / 8, -14, 14);
    gx += (tx - gx) * 0.25f;
    gy += (ty - gy) * 0.25f;
  } else {
    if ((int32_t)(now - nextGaze) >= 0) {
      nextGaze = now + random(1200, 3000);
      float ntx = 0, nty = 0;
      if (random(100) >= 30) { ntx = random(-24, 25); nty = random(-14, 15); }
      // bei groesserem Blickwechsel oft kurz blinzeln
      if (fabsf(ntx - tx) > 18 && !blinking && blinkable(cur) && random(100) < 35) startBlink(now);
      tx = ntx;
      ty = nty;
    }
    gx += (tx - gx) * 0.12f;
    gy += (ty - gy) * 0.12f;
  }
}

// ---------------------------------------------------- Seiten
static void drawEyesPage(uint32_t now) {
  int ey = EYES_Y + (int)gy;
  int exL = CX - EYE_DIST + (int)gx;
  int exR = CX + EYE_DIST + (int)gx;
  drawEye(-1, exL, ey, now);
  drawEye(+1, exR, ey, now);

  if (cur == E_HAPPY || cur == E_LOVE || cur == E_LAUGH || cur == E_BLUSH) {  // Baeckchen
    uint16_t pink = gfx->color565(255, 110, 150);
    fEll(exL - 4, ey + 66, 30, 12, pink);
    fEll(exR + 4, ey + 66, 30, 12, pink);
    if (cur == E_BLUSH) {
      uint16_t rose = gfx->color565(255, 65, 115);
      for (int k = -1; k <= 1; k++) {
        fLine(exL - 4 + k * 14 - 4, ey + 72, exL - 4 + k * 14 + 4, ey + 60, 3, rose);
        fLine(exR + 4 + k * 14 - 4, ey + 72, exR + 4 + k * 14 + 4, ey + 60, 3, rose);
      }
    }
  }

  float c1 = 1.0f - lid;  // Augenlider: das obere faehrt weit, das untere nur wenig
  if (c1 > 0.01f) {
    int top = ey - 95 + (int)(c1 * 107);
    int bot = ey + 95 - (int)(c1 * 83);
    for (int s = 0; s < 2; s++) {
      int ex = (s == 0) ? exL : exR;
      fRect(ex - 72, ey - 105, ex + 72, top, COL_BLACK);
      fRect(ex - 72, bot, ex + 72, ey + 105, COL_BLACK);
    }
  }
  drawMouthFor(CX + (int)(gx * 0.5f), MOUTH_Y + (int)(gy * 0.4f), eyeColor());
}

static void drawClockPage() {
  struct tm ti;
  char buf[40];
  bool ok = getLocalTime(&ti, 0);
  if (ok) snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  else strcpy(buf, "--:--");
  drawCentered(buf, 10, 82, eyeColor());
  if (ok) {
    snprintf(buf, sizeof(buf), "%s %02d.%02d.", WD[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1);
    drawCentered(buf, 4, 178, COL_WHITE);
  }
  int y = 236;
  if (online) {
    String ss = asciiClean(WiFi.SSID());
    if (ss.length() > 16) ss = ss.substring(0, 16);
    snprintf(buf, sizeof(buf), "WLAN: %s", ss.c_str());
    drawCentered(buf, 2, y, COL_WHITE);
  } else if (wifiConnecting) {
    drawCentered("WLAN: Verbinde...", 2, y, eyeColor());
  } else {
    drawCentered("WLAN: nicht verbunden", 2, y, COL_GREY);
  }
  const char *btStr = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
  drawCentered(btStr, 2, y + 28, bleConnected ? eyeColor() : COL_GREY);

  if (lastEvTitle.length() > 0) {
    String ev = (lastEvTime.length() ? (lastEvTime + " ") : "") + lastEvTitle;
    if (ev.length() > 24) ev = ev.substring(0, 24);
    drawCentered("Letzter Termin:", 2, y + 64, COL_GREY);
    drawCentered(ev.c_str(), 2, y + 88, eyeColor());
  } else if (!ok) {
    drawCentered("Zeit wartet auf WLAN", 2, y + 66, COL_GREY);
  }
  drawCentered("Wischen -> Einstellungen", 1, 396, COL_GREY);
}

static void drawQuotePage() {
  drawWrapped(pickQuote(), 3, COL_WHITE, 15);
}

// ---------------------------------------------------- Kalender-Push Overlay
static void triggerCalNotif(const String &title, const String &timeStr, const String &body, uint32_t now) {
  notif.title = asciiClean(title);
  if (notif.title.length() == 0) notif.title = "Termin";
  notif.timeStr = asciiClean(timeStr);
  notif.body = asciiClean(body);
  notif.active = true;
  notif.shownAt = now;
  lastEvTitle = notif.title;
  lastEvTime = notif.timeStr;
}

static void drawNotifOverlay(uint32_t now) {
  float pulse = 0.5f + 0.5f * sinf(now / 180.0f);
  Rgb base = eyeRgb();
  uint16_t ringCol = gfx->color565(
    (uint8_t)(base.r * (0.45f + 0.55f * pulse)),
    (uint8_t)(base.g * (0.45f + 0.55f * pulse)),
    (uint8_t)(base.b * (0.45f + 0.55f * pulse))
  );
  uint16_t accent = eyeColor();
  gfx->drawCircle(CX, CY, 224, ringCol);
  gfx->drawCircle(CX, CY, 221, ringCol);

  // Kleines Kalender-Icon oben
  int ix = CX - 18, iy = 40;
  gfx->fillRoundRect(ix, iy, 36, 34, 6, gfx->color565(28, 34, 44));
  gfx->drawRoundRect(ix, iy, 36, 34, 6, accent);
  gfx->fillRoundRect(ix + 1, iy + 1, 34, 11, 4, accent);
  gfx->fillRect(ix + 8, iy - 4, 4, 8, COL_WHITE);
  gfx->fillRect(ix + 24, iy - 4, 4, 8, COL_WHITE);
  drawCentered("TERMIN", 2, 82, accent);

  if (notif.timeStr.length() > 0) {
    String ts = notif.timeStr;
    if (ts.length() > 14) ts = ts.substring(0, 14);
    int pw = max(100, (int)ts.length() * 12 + 28);
    drawBtn(CX - pw / 2, 110, pw, 32, gfx->color565(28, 34, 44), accent, ts.c_str(), 2, COL_WHITE);
  }

  drawWrappedAt(notif.title.c_str(), 3, COL_WHITE, 14, 192, 3);
  if (notif.body.length() > 0) {
    drawWrappedAt(notif.body.c_str(), 2, gfx->color565(190, 200, 215), 22, 280, 3);
  }
  drawBtn(133, 342, 200, 52, accent, COL_WHITE, "OK", 3, COL_BLACK);
}

// ---------------------------------------------------- WLAN-Manager (Display)
static void startWifiConnect(const String &ssid, const String &pass) {
  if (ssid.length() == 0) return;
  WiFi.scanDelete();
  wifiScanning = false;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.c_str());
  wifiConnecting = true;
  wifiConnectT0 = millis();
  online = false;
  wifiMsg = "Verbinde WLAN...";
  wifiMsgUntil = millis() + 16000;
}

static void startWifiScan() {
  if (!online) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    wifiConnecting = false;
  }
  WiFi.mode(WIFI_STA);
  WiFi.scanDelete();
  wifiListPage = 0;
  int16_t res = WiFi.scanNetworks(true, false);
  if (res == WIFI_SCAN_FAILED) {
    wifiScanning = false;
    wifiMsg = "WLAN-Scan fehlgeschlagen";
    wifiMsgUntil = millis() + 3500;
  } else {
    wifiScanning = true;
    wifiScanT0 = millis();
  }
}

static void updateWifi(uint32_t now) {
  if (wifiScanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      wifiScanning = false;
      wifiNetCount = 0;
      for (int i = 0; i < n && wifiNetCount < 12; i++) {
        String ss = WiFi.SSID(i);
        if (ss.length() == 0) continue;
        bool dup = false;
        for (int k = 0; k < wifiNetCount; k++) {
          if (wifiNets[k].ssid == ss) { dup = true; break; }
        }
        if (dup) continue;
        wifiNets[wifiNetCount].ssid = ss;
        wifiNets[wifiNetCount].rssi = WiFi.RSSI(i);
        wifiNets[wifiNetCount].enc = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
        wifiNetCount++;
      }
      // Nach Signalstaerke sortieren
      for (int i = 0; i < wifiNetCount - 1; i++) {
        for (int j = i + 1; j < wifiNetCount; j++) {
          if (wifiNets[j].rssi > wifiNets[i].rssi) {
            WifiNet tmp = wifiNets[i];
            wifiNets[i] = wifiNets[j];
            wifiNets[j] = tmp;
          }
        }
      }
      WiFi.scanDelete();
    } else if (n == WIFI_SCAN_FAILED) {
      wifiScanning = false;
      wifiNetCount = 0;
      wifiMsg = "WLAN-Scan fehlgeschlagen";
      wifiMsgUntil = now + 3500;
    } else if (n == WIFI_SCAN_RUNNING && (now - wifiScanT0 > 10000)) {
      WiFi.scanDelete();
      wifiScanning = false;
      wifiMsg = "Scan Timeout";
      wifiMsgUntil = now + 3500;
    }
  }

  wl_status_t st = WiFi.status();
  if (st == WL_CONNECTED) {
    if (!online) {
      online = true;
      wifiConnecting = false;
      WiFi.setSleep(false);
      if (!ntpConfigured) {
        configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
        ntpConfigured = true;
      }
      wifiMsg = "WLAN verbunden!";
      wifiMsgUntil = now + 3500;
    }
  } else {
    online = false;
    if (wifiConnecting && (now - wifiConnectT0 > 15000)) {
      wifiConnecting = false;
      wifiMsg = "WLAN fehlgeschlagen";
      wifiMsgUntil = now + 4500;
    }
  }
}

// ---------------------------------------------------- Bluetooth (BLE)
static void updateBleStateChar() {
  if (!bleInited || !bleStateChar) return;
  char ccBuf[10];
  snprintf(ccBuf, sizeof(ccBuf), "#%06lx", (unsigned long)(customCol & 0xFFFFFF));
  String ss = asciiClean(WiFi.SSID());
  ss.replace("\"", "_");
  ss.replace("\\", "_");
  String j = "{\"shape\":" + String(eyeShape) + ",\"mouth\":" + String(mouthSel) +
             ",\"col\":" + String(colIdx) + ",\"ccol\":\"" + String(ccBuf) +
             "\",\"tone\":" + String(tone_) + ",\"page\":" + String(page) +
             ",\"wifi\":" + String(online ? 1 : 0) + ",\"ssid\":\"" + ss +
             "\",\"bt\":" + String(btEnabled ? 1 : 0) + "}";
  bleStateChar->setValue((uint8_t *)j.c_str(), j.length());
  if (bleConnected && btEnabled) bleStateChar->notify();
}

class BuddyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pSvr) override {
    if (!btEnabled) {
      pSvr->disconnect(pSvr->getConnId());
      return;
    }
    bleConnected = true;
  }
  void onDisconnect(BLEServer *pSvr) override {
    bleConnected = false;
    if (btEnabled) {
      bleNeedRestartAdv = true;
      bleAdvT0 = millis() + 300;
    }
  }
};

class NotifCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) override {
    size_t len = pChar->getLength();
    const uint8_t *data = pChar->getData();
    if (!data || len == 0) return;
    size_t n = (len < sizeof(bleNotifBuf) - 1) ? len : (sizeof(bleNotifBuf) - 1);
    portENTER_CRITICAL(&bleMux);
    memcpy(bleNotifBuf, data, n);
    bleNotifBuf[n] = '\0';
    bleNotifPending = true;
    portEXIT_CRITICAL(&bleMux);
  }
};

class CmdCharCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *pChar) override {
    size_t len = pChar->getLength();
    const uint8_t *data = pChar->getData();
    if (!data || len == 0) return;
    size_t n = (len < sizeof(bleCmdBuf) - 1) ? len : (sizeof(bleCmdBuf) - 1);
    portENTER_CRITICAL(&bleMux);
    memcpy(bleCmdBuf, data, n);
    bleCmdBuf[n] = '\0';
    bleCmdPending = true;
    portEXIT_CRITICAL(&bleMux);
  }
};

static void initBLE() {
  if (bleInited) return;
  BLEDevice::init("DeskBuddy");
  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new BuddyServerCallbacks());
  BLEService *svc = bleServer->createService(BLE_SVC_UUID);

  BLECharacteristic *notifChar = svc->createCharacteristic(
    BLE_NOTIF_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  notifChar->setCallbacks(new NotifCharCallbacks());

  BLECharacteristic *cmdChar = svc->createCharacteristic(
    BLE_CMD_UUID,
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  cmdChar->setCallbacks(new CmdCharCallbacks());

  bleStateChar = svc->createCharacteristic(
    BLE_STATE_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  bleStateChar->addDescriptor(new BLE2902());

  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  adv->setMinPreferred(0x12);
  bleInited = true;
  updateBleStateChar();
  BLEDevice::startAdvertising();
}

static void setBluetoothEnabled(bool en) {
  btEnabled = en;
  prefs.putBool("bt", btEnabled);
  if (btEnabled) {
    if (!bleInited) initBLE();
    else {
      updateBleStateChar();
      BLEDevice::startAdvertising();
    }
  } else {
    bleNeedRestartAdv = false;
    if (bleInited) {
      BLEDevice::getAdvertising()->stop();
      if (bleConnected && bleServer) {
        bleServer->disconnect(bleServer->getConnId());
      }
      bleConnected = false;
    }
  }
}

static String jsonField(const String &json, const char *key) {
  String pat = "\"" + String(key) + "\"";
  int p = json.indexOf(pat);
  if (p < 0) return "";
  p = json.indexOf(':', p + pat.length());
  if (p < 0) return "";
  p++;
  while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
  if (p >= (int)json.length() || json[p] != '"') return "";
  p++;
  String res = "";
  while (p < (int)json.length()) {
    char c = json[p++];
    if (c == '\\' && p < (int)json.length()) {
      char e = json[p++];
      if (e == 'n') res += ' ';
      else res += e;
    } else if (c == '"') {
      break;
    } else {
      res += c;
    }
  }
  return res;
}

static void applyBleCommand(const String &kv, uint32_t now) {
  int eq = kv.indexOf('=');
  if (eq <= 0) return;
  String k = kv.substring(0, eq);
  String v = kv.substring(eq + 1);
  k.trim();
  v.trim();
  if (k == "shape") {
    eyeShape = constrain(v.toInt(), 0, SHAPE_N - 1);
    prefs.putUChar("shape", eyeShape);
  } else if (k == "mouth") {
    mouthSel = constrain(v.toInt(), 0, MOUTH_N - 1);
    prefs.putUChar("mouth", mouthSel);
  } else if (k == "col") {
    colIdx = constrain(v.toInt(), 0, PAL_N - 1);
    prefs.putUChar("col", colIdx);
  } else if (k == "color") {
    if (v.length() >= 7 && v[0] == '#') {
      customCol = strtoul(v.c_str() + 1, nullptr, 16) & 0xFFFFFF;
      colIdx = PAL_N;
      prefs.putUInt("ccol", customCol);
      prefs.putUChar("col", colIdx);
    }
  } else if (k == "tone") {
    tone_ = constrain(v.toInt(), 0, 2);
    prefs.putUChar("tone", tone_);
  } else if (k == "page") {
    page = constrain(v.toInt(), 0, P_COUNT - 1);
    setView = SV_MENU;
  } else if (k == "expr") {
    page = P_EYES;
    showExpr((Expr)constrain(v.toInt(), 1, E_COUNT - 1), now);
  } else if (k == "test") {
    triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
  } else if (k == "wifi") {
    int bar = v.indexOf('|');
    String ss = (bar >= 0) ? v.substring(0, bar) : v;
    String pw = (bar >= 0) ? v.substring(bar + 1) : "";
    if (ss.length() > 0) {
      prefs.putString("ssid", ss);
      prefs.putString("pass", pw);
      startWifiConnect(ss, pw);
    }
  }
}

static void processBlePending(uint32_t now) {
  if (bleNeedRestartAdv && btEnabled && !bleConnected && (int32_t)(now - bleAdvT0) >= 0) {
    bleNeedRestartAdv = false;
    if (bleInited) BLEDevice::startAdvertising();
  }

  if (bleNotifPending) {
    char local[sizeof(bleNotifBuf)];
    portENTER_CRITICAL(&bleMux);
    strncpy(local, bleNotifBuf, sizeof(local) - 1);
    local[sizeof(local) - 1] = '\0';
    bleNotifPending = false;
    portEXIT_CRITICAL(&bleMux);

    String raw = String(local);
    raw.trim();
    if (raw.length() > 0) {
      if (raw.startsWith("{")) {
        String app = jsonField(raw, "app");
        bool allow = true;
        if (app.length() > 0) {
          String appLow = app;
          appLow.toLowerCase();
          allow = (appLow.indexOf("calendar") >= 0 || appLow.indexOf("kalender") >= 0);
        }
        if (allow) {
          String title = jsonField(raw, "title");
          String timeStr = jsonField(raw, "time");
          String body = jsonField(raw, "msg");
          if (body.length() == 0) body = jsonField(raw, "body");
          if (body.length() == 0) body = jsonField(raw, "text");
          triggerCalNotif(title, timeStr, body, now);
        }
      } else {
        int p1 = raw.indexOf('|');
        if (p1 < 0) {
          triggerCalNotif(raw, "", "", now);
        } else {
          int p2 = raw.indexOf('|', p1 + 1);
          if (p2 < 0) triggerCalNotif(raw.substring(0, p1), "", raw.substring(p1 + 1), now);
          else triggerCalNotif(raw.substring(0, p1), raw.substring(p1 + 1, p2), raw.substring(p2 + 1), now);
        }
      }
    }
  }

  if (bleCmdPending) {
    char local[sizeof(bleCmdBuf)];
    portENTER_CRITICAL(&bleMux);
    strncpy(local, bleCmdBuf, sizeof(local) - 1);
    local[sizeof(local) - 1] = '\0';
    bleCmdPending = false;
    portEXIT_CRITICAL(&bleMux);

    String raw = String(local);
    raw.replace("\r", "");
    raw.replace("\n", "&");
    int start = 0;
    while (start < (int)raw.length()) {
      int amp = raw.indexOf('&', start);
      String part = (amp < 0) ? raw.substring(start) : raw.substring(start, amp);
      applyBleCommand(part, now);
      if (amp < 0) break;
      start = amp + 1;
    }
    updateBleStateChar();
  }
}

// ---------------------------------------------------- Einstellungen am Display
static const char *KB_ROWS[3][3] = {
  {"qwertzuio", "pasdfghjkl", "yxcvbnm-"},
  {"QWERTZUIO", "PASDFGHJKL", "YXCVBNM_"},
  {"123456789", "0!@#$%&*()", ".-_/!?+@"}
};
static const int KB_X0[3] = {50, 29, 51};
static const int KB_Y0[3] = {118, 170, 222};
static const int KB_KW[3] = {38, 38, 42};
static const int KB_KG[3] = {3, 3, 4};

static void drawWifiBars(int x, int y, int rssi, uint16_t col) {
  int bars = (rssi > -60) ? 3 : (rssi > -75 ? 2 : 1);
  for (int b = 0; b < 3; b++) {
    int bh = 6 + b * 5;
    uint16_t c = (b < bars) ? col : gfx->color565(65, 72, 85);
    gfx->fillRect(x + b * 6, y + 16 - bh, 4, bh, c);
  }
}

static void drawTwoLineBtn(int x, int y, int w, int h, uint16_t fill, uint16_t border, const char *topLbl, const char *valLbl) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, border);
  int tw1 = strlen(topLbl) * 6;
  gfx->setTextSize(1);
  gfx->setTextColor(gfx->color565(165, 175, 190));
  gfx->setCursor(x + (w - tw1) / 2, y + 8);
  gfx->print(topLbl);
  int tw2 = strlen(valLbl) * 12;
  gfx->setTextSize(2);
  gfx->setTextColor(COL_WHITE);
  gfx->setCursor(x + (w - tw2) / 2, y + 24);
  gfx->print(valLbl);
}

static void drawSettingsPage(uint32_t now) {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 31, 40);
  uint16_t cardBd = gfx->color565(64, 74, 90);
  uint16_t greenBd = gfx->color565(70, 220, 140);

  if (setView == SV_MENU) {
    drawCentered("EINSTELLUNGEN", 2, 42, accent);

    String wlLbl = online ? ("WLAN: " + asciiClean(WiFi.SSID())) :
                   (wifiConnecting ? "WLAN: Verbinde..." : "WLAN: Einrichten >");
    if (wlLbl.length() > 23) wlLbl = wlLbl.substring(0, 23);
    drawBtn(83, 84, 300, 54, cardBg, online ? greenBd : cardBd, wlLbl.c_str(), 2, COL_WHITE);

    const char *btLbl = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
    drawBtn(68, 148, 330, 54, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

    drawTwoLineBtn(58, 212, 170, 52, cardBg, cardBd, "AUGENFORM", SHAPE_NAMES[eyeShape]);
    gfx->fillRoundRect(238, 212, 170, 52, 10, cardBg);
    gfx->drawRoundRect(238, 212, 170, 52, 10, cardBd);
    gfx->setTextSize(1);
    gfx->setTextColor(gfx->color565(165, 175, 190));
    gfx->setCursor(238 + (170 - 30) / 2, 220);
    gfx->print("FARBE");
    fCirc(238 + 85, 246, 12, accent);
    gfx->drawCircle(238 + 85, 246, 13, COL_WHITE);

    drawTwoLineBtn(58, 274, 170, 52, cardBg, cardBd, "MUND", MOUTH_LABELS[mouthSel]);
    drawTwoLineBtn(238, 274, 170, 52, cardBg, cardBd, "SPRUCH-TON", TONE_LABELS[tone_]);

    drawBtn(93, 338, 280, 48, gfx->color565(32, 42, 58), accent, "Termin-Test", 2, COL_WHITE);

    if (wifiMsg.length() && (int32_t)(wifiMsgUntil - now) > 0) {
      drawCentered(wifiMsg.c_str(), 2, 400, accent);
    } else {
      drawCentered("BLE-Name: DeskBuddy", 1, 404, COL_GREY);
    }
  } else if (setView == SV_WIFI_LIST) {
    drawCentered("WLAN waehlen", 2, 38, accent);
    if (wifiScanning) {
      drawCentered("Suche WLANs...", 2, 190, COL_WHITE);
    } else if (wifiNetCount == 0) {
      drawCentered("Keine WLANs gefunden", 2, 190, COL_GREY);
    } else {
      int start = wifiListPage * 4;
      for (int r = 0; r < 4; r++) {
        int idx = start + r;
        if (idx >= wifiNetCount) break;
        int ry = 84 + r * 60;
        bool isCur = online && (wifiNets[idx].ssid == WiFi.SSID());
        gfx->fillRoundRect(78, ry, 310, 50, 10, cardBg);
        gfx->drawRoundRect(78, ry, 310, 50, 10, isCur ? greenBd : cardBd);
        String ss = asciiClean(wifiNets[idx].ssid);
        if (ss.length() > 15) ss = ss.substring(0, 15);
        gfx->setTextSize(2);
        gfx->setTextColor(COL_WHITE);
        gfx->setCursor(92, ry + 17);
        gfx->print(ss.c_str());
        if (wifiNets[idx].enc) {
          gfx->setCursor(326, ry + 17);
          gfx->setTextColor(COL_GREY);
          gfx->print("*");
        }
        drawWifiBars(350, ry + 17, wifiNets[idx].rssi, isCur ? greenBd : accent);
      }
    }
    drawBtn(78, 334, 96, 48, cardBg, cardBd, "Zurueck", 2, COL_WHITE);
    drawBtn(184, 334, 98, 48, cardBg, accent, "Neu", 2, COL_WHITE);
    drawBtn(292, 334, 96, 48, cardBg, (wifiNetCount > 4) ? cardBd : gfx->color565(35, 40, 48), "Mehr", 2,
            (wifiNetCount > 4) ? COL_WHITE : COL_GREY);
    if (prefs.getString("ssid", "").length() > 0) {
      drawBtn(148, 392, 170, 34, gfx->color565(55, 24, 28), gfx->color565(200, 80, 90), "WLAN trennen", 2, COL_WHITE);
    }
  } else if (setView == SV_WIFI_KB) {
    String hdr = asciiClean(selSsid);
    if (hdr.length() > 20) hdr = hdr.substring(0, 20);
    drawCentered(hdr.c_str(), 2, 34, accent);

    gfx->fillRoundRect(93, 66, 280, 42, 8, gfx->color565(18, 22, 28));
    gfx->drawRoundRect(93, 66, 280, 42, 8, accent);
    String vis = kbPass;
    if (vis.length() > 17) vis = vis.substring(vis.length() - 17);
    vis += "_";
    gfx->setTextSize(2);
    gfx->setTextColor(COL_WHITE);
    gfx->setCursor(105, 79);
    gfx->print(vis.c_str());

    bool flashOn = (kbFlashIdx >= 0) && ((int32_t)(kbFlashUntil - now) > 0);
    int kIdx = 0;
    for (int r = 0; r < 3; r++) {
      const char *rowStr = KB_ROWS[kbMode][r];
      int len = strlen(rowStr);
      for (int c = 0; c < len; c++) {
        int kx = KB_X0[r] + c * (KB_KW[r] + KB_KG[r]);
        char lbl[2] = {rowStr[c], '\0'};
        bool lit = flashOn && (kIdx == kbFlashIdx);
        drawBtn(kx, KB_Y0[r], KB_KW[r], 46, lit ? accent : cardBg, lit ? COL_WHITE : cardBd, lbl, 2, lit ? COL_BLACK : COL_WHITE);
        kIdx++;
      }
    }

    const char *modeLbl = (kbMode == 0) ? "ABC" : ((kbMode == 1) ? "123" : "abc");
    drawBtn(63, 278, 86, 46, cardBg, cardBd, modeLbl, 2, accent);
    drawBtn(157, 278, 142, 46, cardBg, cardBd, "Leer", 2, COL_WHITE);
    drawBtn(307, 278, 96, 46, cardBg, cardBd, "<-", 2, COL_WHITE);

    drawBtn(93, 336, 130, 50, cardBg, cardBd, "Abbruch", 2, COL_WHITE);
    drawBtn(233, 336, 140, 50, gfx->color565(25, 65, 50), greenBd, "Verbinden", 2, COL_WHITE);
  }
}

static void handleSettingsTap(int x, int y, uint32_t now) {
  if (setView == SV_MENU) {
    if (hitRect(x, y, 83, 84, 300, 54)) {
      setView = SV_WIFI_LIST;
      startWifiScan();
    } else if (hitRect(x, y, 68, 148, 330, 54)) {
      setBluetoothEnabled(!btEnabled);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 212, 170, 52)) {
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 212, 170, 52)) {
      colIdx = (colIdx + 1) % PAL_N;
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 274, 170, 52)) {
      mouthSel = (mouthSel + 1) % MOUTH_N;
      prefs.putUChar("mouth", mouthSel);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 274, 170, 52)) {
      tone_ = (tone_ + 1) % 3;
      prefs.putUChar("tone", tone_);
      updateBleStateChar();
    } else if (hitRect(x, y, 93, 338, 280, 48)) {
      triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
    }
  } else if (setView == SV_WIFI_LIST) {
    if (!wifiScanning) {
      int start = wifiListPage * 4;
      for (int r = 0; r < 4; r++) {
        int idx = start + r;
        if (idx >= wifiNetCount) break;
        if (hitRect(x, y, 78, 84 + r * 60, 310, 50)) {
          selSsid = wifiNets[idx].ssid;
          if (!wifiNets[idx].enc) {
            prefs.putString("ssid", selSsid);
            prefs.putString("pass", "");
            startWifiConnect(selSsid, "");
            setView = SV_MENU;
          } else {
            kbPass = "";
            kbMode = 0;
            kbFlashIdx = -1;
            setView = SV_WIFI_KB;
          }
          return;
        }
      }
    }
    if (hitRect(x, y, 78, 334, 96, 48)) {
      if (wifiScanning) {
        WiFi.scanDelete();
        wifiScanning = false;
      }
      if (!online && prefs.getString("ssid", "").length() > 0) {
        WiFi.setAutoReconnect(true);
      }
      setView = SV_MENU;
    } else if (hitRect(x, y, 184, 334, 98, 48)) {
      startWifiScan();
    } else if (hitRect(x, y, 292, 334, 96, 48) && wifiNetCount > 4) {
      int pages = (wifiNetCount + 3) / 4;
      wifiListPage = (wifiListPage + 1) % pages;
    } else if (prefs.getString("ssid", "").length() > 0 && hitRect(x, y, 148, 392, 170, 34)) {
      prefs.remove("ssid");
      prefs.remove("pass");
      WiFi.disconnect(true);
      online = false;
      wifiConnecting = false;
      wifiMsg = "WLAN getrennt";
      wifiMsgUntil = now + 3000;
      setView = SV_MENU;
    }
  } else if (setView == SV_WIFI_KB) {
    int kIdx = 0;
    for (int r = 0; r < 3; r++) {
      const char *rowStr = KB_ROWS[kbMode][r];
      int len = strlen(rowStr);
      for (int c = 0; c < len; c++) {
        int kx = KB_X0[r] + c * (KB_KW[r] + KB_KG[r]);
        if (hitRect(x, y, kx, KB_Y0[r], KB_KW[r], 46)) {
          if (kbPass.length() < 63) kbPass += rowStr[c];
          kbFlashIdx = kIdx;
          kbFlashUntil = now + 120;
          return;
        }
        kIdx++;
      }
    }
    if (hitRect(x, y, 63, 278, 86, 46)) {
      kbMode = (kbMode + 1) % 3;
    } else if (hitRect(x, y, 157, 278, 142, 46)) {
      if (kbPass.length() < 63) kbPass += ' ';
    } else if (hitRect(x, y, 307, 278, 96, 46)) {
      if (kbPass.length() > 0) kbPass.remove(kbPass.length() - 1);
    } else if (hitRect(x, y, 93, 336, 130, 50)) {
      setView = SV_WIFI_LIST;
    } else if (hitRect(x, y, 233, 336, 140, 50)) {
      prefs.putString("ssid", selSsid);
      prefs.putString("pass", kbPass);
      startWifiConnect(selSsid, kbPass);
      setView = SV_MENU;
    }
  }
}

// ---------------------------------------------------- Beruehrung
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0, lastTapTime = 0;
  static bool down = false;
  static int sx = 0, sy = 0, mx = 0, my = 0, sxL = 0, syL = 0;
  if (now - lastPoll < 25) return;
  lastPoll = now;

  if (touchOk) {
    TouchPoints tp = touch.getTouchPoints();
    if (tp.hasPoints()) {
      const TouchPoint &p = tp.getPoint(0);
      lastSeen = now;
      mx = p.x;
      my = p.y;
    }
  }
  bool pressed = lastSeen > 0 && (now - lastSeen) < 120;

  if (pressed) {
    int lx = mx, ly = my;
    touchToLogical(lx, ly);
    lxLog = lx;
    lyLog = ly;
    if (!down) { down = true; t0 = now; sx = mx; sy = my; sxL = lx; syL = ly; }
    touching = true;
    if (!notif.active && page == P_EYES && now - t0 >= 250) joyUntil = now + 2000;  // laenger beruehrt = Streicheln
  } else {
    touching = false;
  }

  if (!pressed && down) {
    down = false;
    uint32_t dur = (lastSeen >= t0) ? (lastSeen - t0) : 0;
    int moved = abs(mx - sx) + abs(my - sy);
    int dxl = lxLog - sxL, dyl = lyLog - syL;
    int ax = abs(dxl), ay = abs(dyl);

    if (notif.active) {  // Smartwatch-Popup: Antippen oder Wischen schliesst sofort
      notif.active = false;
      if (page == P_EYES) showExpr(E_SPARKLE, now, 2200);
      return;
    }

    if (page == P_SETTINGS && setView != SV_MENU) {
      if (dur < 450 && moved < 35) handleSettingsTap(lxLog, lyLog, now);
      return;
    }

    if (max(ax, ay) > 90 && dur < 800) {  // schnelles Wischen: Seite wechseln
      int d = (ax >= ay) ? dxl : dyl;
      page = (page + (d < 0 ? 1 : P_COUNT - 1)) % P_COUNT;
      setView = SV_MENU;
      joyUntil = 0;
      updateBleStateChar();
    } else if (page == P_SETTINGS) {
      if (dur < 450 && moved < 35) handleSettingsTap(lxLog, lyLog, now);
    } else if (dur < 250 && moved < 30) {  // kurzes Antippen
      if (page == P_EYES) {
        if (lastTapTime > 0 && (now - lastTapTime) <= 450) {
          lastTapTime = 0;
          showExpr(E_LOVE, now, 3800);  // Doppeltippen = Verliebt
        } else {
          lastTapTime = now;
          static const Expr react[] = {E_WINK, E_CURIOUS, E_SURPRISED, E_SPARKLE, E_LAUGH, E_BLUSH};
          Expr pick = react[random(sizeof(react) / sizeof(react[0]))];
          showExpr(pick, now, 3200, (lxLog < CX) ? -1 : 1);
        }
      } else if (page == P_QUOTE) {
        quoteShift++;
      }
    }
  }
}

// ---------------------------------------------------- BOOT-Taste
static void handleButton(uint32_t now) {
  static bool down = false;
  static uint32_t t0 = 0;
  bool b = (digitalRead(BOOT_PIN) == LOW);
  if (b && !down) { down = true; t0 = now; }
  if (!b && down) {
    down = false;
    uint32_t d = now - t0;
    if (d > 3000) {  // lang: Anzeige drehen (wirkt nach Neustart)
      rotK = (rotK + 1) & 3;
      prefs.putUChar("rot", rotK);
      delay(100);
      ESP.restart();
    } else if (d > 900) {  // mittel: Farbe
      colIdx = (colIdx + 1) % PAL_N;
      prefs.putUChar("col", colIdx);
    } else if (d > 30) {  // kurz: Augenform
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
    }
  }
}

// ---------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  randomSeed(esp_random());
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("buddy", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  colIdx = prefs.getUChar("col", 0);
  if (colIdx > PAL_N) colIdx = 0;
  customCol = prefs.getUInt("ccol", 0x33CCFF);
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  mouthSel = prefs.getUChar("mouth", 0) % MOUTH_N;
  tone_ = prefs.getUChar("tone", 2) % 3;
  btEnabled = prefs.getBool("bt", true);

  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);  // Drehung steckt im Canvas
  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(255);
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  touch.setPins(TP_RST, TP_INT);
  touchOk = touch.begin(Wire, CST92XX_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
  if (!touchOk) Serial.println("Touch-Init fehlgeschlagen");

  String savedSsid = prefs.getString("ssid", "");
  if (savedSsid.length()) startWifiConnect(savedSsid, prefs.getString("pass", ""));
  if (btEnabled) initBLE();
}

void loop() {
  uint32_t now = millis();
  updateWifi(now);
  processBlePending(now);
  handleButton(now);
  handleTouch(now);

  if (notif.active && (now - notif.shownAt > 60000)) notif.active = false;  // Burn-in-Schutz

  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  gfx->fillScreen(COL_BLACK);
  if (notif.active) drawNotifOverlay(now);
  else if (page == P_CLOCK) drawClockPage();
  else if (page == P_QUOTE) drawQuotePage();
  else if (page == P_SETTINGS) drawSettingsPage(now);
  else drawEyesPage(now);
  gfx->flush();
}

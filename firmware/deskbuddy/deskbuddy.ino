// ===================================================================
//  Deskbuddy - Firmware Stufe 4: Stabiles BLE, Emotionen/Mund/Pupille-Optionen,
//  Naechster Termin & Seitwaertsblick
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
//
//  Bedienung am Buddy
//   Streicheln (Augen-Seite)                  = Freude (wenn Emotionen An)
//   Kurzes Antippen (Augen-Seite)             = Reaktion (Doppeltippen = Verliebt)
//   Kurzes Antippen (Spruch-Seite)            = naechster Spruch
//   Wischen                                   = Seite wechseln (Augen, Uhr, Spruch, Einstellungen)
//   Einstellungen-Seite                       = Bluetooth, Emotionen, Mund, Pupille, Aussehen
//   Kalender-Push & Zeit-Sync (BLE Android)   = Smartwatch-Termin-Popup + Naechster Termin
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
static uint8_t page = P_EYES, setPage = 0;
static int quoteShift = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool rtcOk = false;
static bool emotionsOn = true, mouthOn = true, pupilOn = true;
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
static uint32_t bleAdvT0 = 0, lastBleKeepalive = 0;
static portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;
static char bleNotifBuf[256] = {0};
static volatile bool bleNotifPending = false;
static char bleCmdBuf[192] = {0};
static volatile bool bleCmdPending = false;

// Smartwatch-Kalender-Popup & Naechster Termin
struct CalNotif { bool active; String title; String timeStr; String body; uint32_t shownAt; };
static CalNotif notif = {false, "", "", "", 0};
static String nextEvTitle = "", nextEvTime = "";
static time_t nextEvEpoch = 0;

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

static bool getLocalTm(struct tm &ti) {
  time_t nowSec = time(nullptr);
  if (nowSec <= 1700000000L) return false;
  localtime_r(&nowSec, &ti);
  return true;
}

static const char *pickQuote() {
  struct tm ti;
  int day = getLocalTm(ti) ? ti.tm_yday : 0;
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
  int dxMax = sc(18, scale), dyMax = sc(12, scale);
  int px = ex + constrain((int)(gx * 0.36f), -dxMax, dxMax);
  int py = ey + constrain((int)(gy * 0.28f), -dyMax, dyMax);
  uint16_t light = eyeColorLight();

  switch (eyeShape) {
    case 1:  // Kreis (gross & niedlich)
      fCirc(ex, ey, sc(55, scale), c);
      fEll(ex, ey + sc(24, scale), sc(32, scale), sc(15, scale), light);
      if (pupilOn) fCirc(px, py, sc(28, scale), COL_BLACK);
      break;
    case 2: {  // Kapsel
      int rx = sc(46, scale), ry = sc(62, scale);
      fRect(ex - rx, ey - ry + rx, ex + rx, ey + ry - rx, c);
      fCirc(ex, ey - ry + rx, rx, c);
      fCirc(ex, ey + ry - rx, rx, c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      if (pupilOn) {
        int prx = sc(22, scale), pry = sc(32, scale);
        fRect(px - prx, py - pry + prx, px + prx, py + pry - prx, COL_BLACK);
        fCirc(px, py - pry + prx, prx, COL_BLACK);
        fCirc(px, py + pry - prx, prx, COL_BLACK);
      }
      break;
    }
    case 3:  // Katze mit glitzerndem Schlitz
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), light);
      if (pupilOn) fEll(px, py, sc(10, scale), sc(46, scale), COL_BLACK);
      break;
    default:  // Oval (suesses Comic-Auge)
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      fEll(ex, ey + sc(26, scale), sc(30, scale), sc(16, scale), light);
      if (pupilOn) fEll(px, py, sc(23, scale), sc(31, scale), COL_BLACK);
  }
  if (pupilOn) {
    fCirc(px - sc(12, scale), py - sc(18, scale), sc(13, scale), COL_WHITE);
    fCirc(px + sc(13, scale), py + sc(15, scale), sc(5, scale), COL_WHITE);
  } else {
    fCirc(ex - sc(16, scale), ey - sc(22, scale), sc(9, scale), COL_WHITE);
  }
}

static void coverTop(int ex, int cutY, int ey, float es = 1.0f) {  // halb geschlossenes Lid: oben schwarz ueberdecken
  fRect(ex - sc(74, es), ey - sc(108, es), ex + sc(74, es), cutY, COL_BLACK);
}

// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now, float es) {
  uint16_t c = eyeColor();
  float ps = (gx * side > 22.0f) ? (es * 0.92f) : es;  // leichte Seitenblick-Perspektive
  switch (cur) {
    case E_NEUTRAL:
      baseEye(ex, ey, c, ps);
      break;
    case E_HAPPY:  // froehlicher Bogen, bei normalem Mund exakt wie bisher
      if (fabsf(es - 1.0f) < 0.01f) {
        fEll(ex, ey + 12, 52, 44, c);
        fEll(ex, ey + 12 + 22, 52, 44, COL_BLACK);
      } else {
        fEll(ex, ey + sc(12, es), sc(52, es), sc(44, es), c);
        fEll(ex, ey + sc(34, es), sc(52, es), sc(44, es), COL_BLACK);
      }
      break;
    case E_SQUINT: {  // > <
      int a = ex + side * sc(36, es), tip = ex - side * sc(30, es);
      fLine(a, ey - sc(40, es), tip, ey, sc(14, es), c);
      fLine(tip, ey, a, ey + sc(40, es), sc(14, es), c);
      break;
    }
    case E_STAR:
      fStar(ex, ey, (50.0f + 4.0f * sinf(now / 180.0f)) * es, c);
      fStar(ex, ey, 18.0f * es, COL_WHITE);
      break;
    case E_SPIRAL: {
      float ph = now * 0.004f;
      for (int i = 0; i < 150; i++) {
        float a = ph + i * 0.17f;
        float r = (2.0f + i * 0.25f) * es;
        fCirc(ex + (int)(cosf(a) * r), ey + (int)(sinf(a) * r), sc(4, es), c);
      }
      break;
    }
    case E_CROSS:  // x x
      fLine(ex - sc(34, es), ey - sc(34, es), ex + sc(34, es), ey + sc(34, es), sc(14, es), c);
      fLine(ex - sc(34, es), ey + sc(34, es), ex + sc(34, es), ey - sc(34, es), sc(14, es), c);
      break;
    case E_SURPRISED: {  // erstaunt: weit aufgerissen + optionale Pupille + Braue
      int px = ex + (int)(gx * 0.25f), py = ey + (int)(gy * 0.2f);
      fEll(ex, ey, sc(54, es), sc(68, es), c);
      if (pupilOn) {
        fCirc(px, py, sc(13, es), COL_BLACK);
        fCirc(px - sc(8, es), py - sc(10, es), sc(8, es), COL_WHITE);
        fCirc(px + sc(8, es), py + sc(8, es), sc(4, es), COL_WHITE);
      } else {
        fCirc(ex - sc(16, es), ey - sc(24, es), sc(9, es), COL_WHITE);
      }
      fArc(ex, ey - sc(76, es), sc(34, es), sc(14, es), 1.15f * PI, 1.85f * PI, sc(8, es), c);
      break;
    }
    case E_SKEPTIC:  // ein Auge halb geschlossen
      baseEye(ex, ey, c, ps);
      if (side == skepSide) coverTop(ex, ey - sc(8, es), ey, es);
      break;
    case E_SLEEPY:  // muede: beide Augen halb zu + schwebendes zZ
      baseEye(ex, ey, c, ps);
      coverTop(ex, ey + sc(8, es), ey, es);
      if (side == 1) {
        int zy = ey - sc(58, es) - (int)((now / 45) % 28);
        gfx->setTextSize(3);
        gfx->setTextColor(c);
        gfx->setCursor(ex + sc(46, es), zy);
        gfx->print("z");
        gfx->setTextSize(2);
        gfx->setCursor(ex + sc(64, es), zy - 18);
        gfx->print("Z");
      }
      break;
    case E_ANGRY: {  // innere obere Ecke nach unten + Comic-Braue
      baseEye(ex, ey, c, ps);
      int rx = sc(EYE_RX + 10, es), ry = sc(EYE_RY + 10, es);
      int outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - ry, inner, ey - sc(4, es), inner, ey - ry, COL_BLACK);
      fLine(outer, ey - sc(74, es), inner, ey - sc(38, es), sc(10, es), c);
      break;
    }
    case E_SAD: {  // aeussere obere Ecke nach unten, schimmernd + Sorgenbraue + Traene
      baseEye(ex, ey, c, ps);
      int rx = sc(EYE_RX + 10, es), ry = sc(EYE_RY + 10, es);
      int outer = ex + side * rx, inner = ex - side * rx;
      fTri(outer, ey - sc(6, es), inner, ey - ry, outer, ey - ry, COL_BLACK);
      fCirc(ex - side * sc(8, es), ey + sc(28, es), sc(7, es), COL_WHITE);
      fLine(outer, ey - sc(44, es), inner, ey - sc(72, es), sc(9, es), c);
      int ty2 = ey + sc(EYE_RY - 10, es) + (int)((now / 25) % 60);
      fEll(ex + side * sc(30, es), ty2, sc(8, es), sc(12, es), gfx->color565(90, 170, 255));
      break;
    }
    case E_LOVE: {  // pulsierende Herzaugen
      float hs = (44.0f + 4.0f * sinf(now / 160.0f)) * es;
      fHeart(ex, ey, hs, gfx->color565(255, 75, 130));
      break;
    }
    case E_WINK:  // ein Auge zwinkert suess, das andere strahlt gross
      if (side == skepSide) fArc(ex, ey + sc(14, es), sc(44, es), sc(34, es), 1.12f * PI, 1.88f * PI, sc(12, es), c);
      else baseEye(ex, ey, c, ps * 1.05f);
      break;
    case E_BLUSH: {  // verlegen mit Schweisstropfen
      baseEye(ex, ey, c, ps * 0.96f);
      if (side == 1) {
        int dy = (int)(3.0f * sinf(now / 140.0f));
        uint16_t drop = gfx->color565(120, 220, 255);
        int dx = ex + sc(58, es), dy0 = ey - sc(34, es) + dy;
        fCirc(dx, dy0 + sc(10, es), sc(8, es), drop);
        fTri(dx - sc(8, es), dy0 + sc(9, es), dx + sc(8, es), dy0 + sc(9, es), dx, dy0 - sc(8, es), drop);
      }
      break;
    }
    case E_CURIOUS: {  // ein Auge gross + Braue hoch, eines kleiner
      if (side == skepSide) {
        baseEye(ex, ey - sc(4, es), c, ps * 1.12f);
        fArc(ex, ey - sc(80, es), sc(32, es), sc(12, es), 1.15f * PI, 1.85f * PI, sc(7, es), c);
      } else {
        baseEye(ex, ey + sc(4, es), c, ps * 0.84f);
        fLine(ex - sc(26, es), ey - sc(56, es), ex + sc(26, es), ey - sc(56, es), sc(7, es), c);
      }
      break;
    }
    case E_LAUGH: {  // huepfende ^ ^ Lachaugen
      int bob = (int)(4.0f * sinf(now / 70.0f));
      fArc(ex, ey + sc(18, es) + bob, sc(46, es), sc(36, es), 1.15f * PI, 1.85f * PI, sc(13, es), c);
      break;
    }
    case E_SPARKLE: {  // funkelnde Glitzersterne im Auge
      baseEye(ex, ey, c, ps * 1.06f);
      int sp = sc(14, es) + (int)(4.0f * sinf(now / 120.0f + side));
      fSparkle4(ex - sc(20, es), ey - sc(22, es), sp, COL_WHITE);
      fSparkle4(ex + sc(22, es), ey + sc(16, es), max(6, sp - sc(5, es)), COL_WHITE);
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
  bool joy = emotionsOn && (joyUntil != 0) && ((int32_t)(joyUntil - now) > 0);

  if (!emotionsOn) {
    joyUntil = 0;
    wasJoy = false;
    if (cur != E_NEUTRAL) {
      cur = nxt = E_NEUTRAL;
      swapPending = false;
    }
  } else if (joy) {  // Streicheln: Freude (exakt wie bisher)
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
  if (emotionsOn) wasJoy = joy;

  if (blinking) {  // Lid: schnell zu, kurz geschlossen, langsamer wieder auf
    uint32_t t = now - blinkT0;
    if (t < BLINK_CLOSE) {
      float p = t / (float)BLINK_CLOSE;
      lid = 1.0f - p * p;
    } else if (t < BLINK_CLOSE + BLINK_HOLD) {
      lid = 0.0f;
      if (swapPending) {
        cur = emotionsOn ? nxt : E_NEUTRAL;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
    } else if (t < BLINK_CLOSE + BLINK_HOLD + BLINK_OPEN) {
      if (swapPending) {  // Fallback falls Frame > BLINK_HOLD gedauert hat
        cur = emotionsOn ? nxt : E_NEUTRAL;
        if (!keepSide && (cur == E_SKEPTIC || cur == E_WINK || cur == E_CURIOUS)) skepSide = random(2) ? -1 : 1;
        keepSide = false;
        swapPending = false;
      }
      float p = (t - BLINK_CLOSE - BLINK_HOLD) / (float)BLINK_OPEN;
      lid = 1.0f - (1.0f - p) * (1.0f - p);
    } else {
      if (swapPending) {
        cur = emotionsOn ? nxt : E_NEUTRAL;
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

  if (emotionsOn && !blinking && !joy && (int32_t)(now - exprUntil) >= 0) {  // naechster Ausdruck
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

  float maxGx = mouthOn ? 46.0f : 40.0f;
  if (touching && page == P_EYES) {  // Blick folgt dem Finger, sonst zufaellige Ziele inkl. Seitwaertsblick
    tx = constrain((lxLog - CX) / 4, -(int)maxGx, (int)maxGx);
    ty = constrain((lyLog - CY) / 7, -18, 18);
    gx += (tx - gx) * 0.25f;
    gy += (ty - gy) * 0.25f;
  } else {
    if ((int32_t)(now - nextGaze) >= 0) {
      nextGaze = now + random(1200, 3000);
      float ntx = 0, nty = 0;
      int mode = random(100);
      if (mode < 28) {
        ntx = 0; nty = 0;  // Mitte
      } else if (mode < 54) {
        ntx = -(float)random(30, (int)maxGx + 1);  // deutlich nach links schauen
        nty = (float)random(-12, 13);
      } else if (mode < 80) {
        ntx = (float)random(30, (int)maxGx + 1);   // deutlich nach rechts schauen
        nty = (float)random(-12, 13);
      } else {
        ntx = (float)random(-26, 27);
        nty = (float)random(-20, 21);
      }
      // bei groesserem Blickwechsel oft kurz blinzeln
      if (fabsf(ntx - tx) > 20 && !blinking && blinkable(cur) && random(100) < 35) startBlink(now);
      tx = ntx;
      ty = nty;
    }
    gx += (tx - gx) * 0.14f;
    gy += (ty - gy) * 0.14f;
  }
}

// ---------------------------------------------------- Seiten
static void drawEyesPage(uint32_t now) {
  float es = mouthOn ? 1.0f : 1.25f;  // groessere Augen wenn Mund ausgeschaltet ist
  int baseY = mouthOn ? EYES_Y : CY;
  int dist = mouthOn ? EYE_DIST : 102;
  int ey = baseY + (int)gy;
  int exL = CX - dist + (int)gx;
  int exR = CX + dist + (int)gx;
  drawEye(-1, exL, ey, now, es);
  drawEye(+1, exR, ey, now, es);

  if (cur == E_HAPPY || cur == E_LOVE || cur == E_LAUGH || cur == E_BLUSH) {  // Baeckchen
    uint16_t pink = gfx->color565(255, 110, 150);
    if (fabsf(es - 1.0f) < 0.01f) {
      fEll(exL - 4, ey + 66, 30, 12, pink);
      fEll(exR + 4, ey + 66, 30, 12, pink);
    } else {
      fEll(exL - sc(4, es), ey + sc(66, es), sc(30, es), sc(12, es), pink);
      fEll(exR + sc(4, es), ey + sc(66, es), sc(30, es), sc(12, es), pink);
    }
    if (cur == E_BLUSH) {
      uint16_t rose = gfx->color565(255, 65, 115);
      for (int k = -1; k <= 1; k++) {
        fLine(exL - sc(4, es) + k * sc(14, es) - 4, ey + sc(72, es), exL - sc(4, es) + k * sc(14, es) + 4, ey + sc(60, es), 3, rose);
        fLine(exR + sc(4, es) + k * sc(14, es) - 4, ey + sc(72, es), exR + sc(4, es) + k * sc(14, es) + 4, ey + sc(60, es), 3, rose);
      }
    }
  }

  float c1 = 1.0f - lid;  // Augenlider: das obere faehrt weit, das untere nur wenig
  if (c1 > 0.01f) {
    int top = ey - sc(95, es) + (int)(c1 * sc(107, es));
    int bot = ey + sc(95, es) - (int)(c1 * sc(83, es));
    int hw = sc(74, es), hh = sc(108, es);
    for (int s = 0; s < 2; s++) {
      int ex = (s == 0) ? exL : exR;
      fRect(ex - hw, ey - hh, ex + hw, top, COL_BLACK);
      fRect(ex - hw, bot, ex + hw, ey + hh, COL_BLACK);
    }
  }
  if (mouthOn) drawMouthFor(CX + (int)(gx * 0.60f), MOUTH_Y + (int)(gy * 0.40f), eyeColor());
}

static bool hasUpcomingEvent() {
  if (nextEvTitle.length() == 0) return false;
  if (nextEvEpoch > 0 && hasValidTime() && time(nullptr) > nextEvEpoch + 900) return false;
  return true;
}

static void drawClockPage() {
  struct tm ti;
  char buf[40];
  bool ok = getLocalTm(ti);
  if (ok) snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  else strcpy(buf, "--:--");
  drawCentered(buf, 10, 84, eyeColor());
  if (ok) {
    snprintf(buf, sizeof(buf), "%s %02d.%02d.", WD[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1);
    drawCentered(buf, 4, 180, COL_WHITE);
  }
  const char *btStr = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
  drawCentered(btStr, 2, 242, bleConnected ? eyeColor() : COL_GREY);

  if (hasUpcomingEvent()) {
    String ev = (nextEvTime.length() ? (nextEvTime + " ") : "") + nextEvTitle;
    if (ev.length() > 24) ev = ev.substring(0, 24);
    drawCentered("Naechster Termin:", 2, 286, COL_GREY);
    drawCentered(ev.c_str(), 2, 312, eyeColor());
  } else if (!ok) {
    drawCentered("Zeit per Handy-BT senden", 2, 290, COL_GREY);
  } else {
    drawCentered("Kein Termin anstehend", 2, 290, COL_GREY);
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
  if (nextEvTitle.length() == 0 || nextEvEpoch == 0) {
    nextEvTitle = notif.title;
    nextEvTime = notif.timeStr;
    prefs.putString("nevt", nextEvTitle);
    prefs.putString("nevtm", nextEvTime);
  }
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
  struct tm u;
  gmtime_r(&epoch, &u);
  if (u.tm_year < 100) return;
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0x04);
  Wire.write(dec2bcd((uint8_t)u.tm_sec) & 0x7F);
  Wire.write(dec2bcd((uint8_t)u.tm_min));
  Wire.write(dec2bcd((uint8_t)u.tm_hour));
  Wire.write(dec2bcd((uint8_t)u.tm_mday));
  Wire.write((uint8_t)u.tm_wday);
  Wire.write(dec2bcd((uint8_t)(u.tm_mon + 1)));
  Wire.write(dec2bcd((uint8_t)((u.tm_year - 100) % 100)));
  if (Wire.endTransmission() == 0) rtcOk = true;
}

static bool rtcLoadToSystem() {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0x04);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (size_t)7) != 7) return false;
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
  struct timeval tv;
  tv.tv_sec = utcToEpoch(yy, mo, dd, hh, mm, ss);
  tv.tv_usec = 0;
  settimeofday(&tv, nullptr);
  return hasValidTime();
}

static bool setTimeFromEpoch(time_t epoch, uint32_t now) {
  if (epoch <= 1700000000L) return false;
  struct timeval tv;
  tv.tv_sec = epoch;
  tv.tv_usec = 0;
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
    if (s[i] < '0' || s[i] > '9') { allDigits = false; break; }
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
             ",\"bt\":" + String(btEnabled ? 1 : 0) + ",\"time\":" + String(hasValidTime() ? 1 : 0) +
             ",\"emo\":" + String(emotionsOn ? 1 : 0) + ",\"mon\":" + String(mouthOn ? 1 : 0) +
             ",\"pup\":" + String(pupilOn ? 1 : 0) + "}";
  bleStateChar->setValue((uint8_t *)j.c_str(), j.length());
  if (bleConnected && btEnabled) bleStateChar->notify();
}

class BuddyServerCallbacks : public BLEServerCallbacks {
#if defined(CONFIG_BLUEDROID_ENABLED)
  void onConnect(BLEServer *pSvr, esp_ble_gatts_cb_param_t *param) override {
    if (!btEnabled) {
      pSvr->disconnect(pSvr->getConnId());
      return;
    }
    bleConnected = true;
    lastBleKeepalive = millis();
    if (param) {
      // 20-60 ms Intervall, 0 Latenz, 6 s Timeout fuer stabile Android-Verbindung
      pSvr->updateConnParams(param->connect.remote_bda, 0x10, 0x30, 0, 600);
    }
  }
#else
  void onConnect(BLEServer *pSvr) override {
    if (!btEnabled) {
      pSvr->disconnect(pSvr->getConnId());
      return;
    }
    bleConnected = true;
    lastBleKeepalive = millis();
  }
#endif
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
#if defined(CONFIG_BLUEDROID_ENABLED)
  BLESecurity *sec = new BLESecurity();
  sec->setAuthenticationMode(ESP_LE_AUTH_BOND);
  sec->setCapability(ESP_IO_CAP_NONE);
  sec->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
#endif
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
    setPage = 0;
  } else if (k == "expr") {
    if (emotionsOn) {
      page = P_EYES;
      showExpr((Expr)constrain(v.toInt(), 1, E_COUNT - 1), now);
    }
  } else if (k == "emo") {
    emotionsOn = (v.toInt() != 0);
    prefs.putBool("emo", emotionsOn);
    if (!emotionsOn) {
      cur = nxt = E_NEUTRAL;
      joyUntil = 0;
      swapPending = false;
    }
  } else if (k == "mon") {
    mouthOn = (v.toInt() != 0);
    prefs.putBool("mon", mouthOn);
  } else if (k == "pup") {
    pupilOn = (v.toInt() != 0);
    prefs.putBool("pup", pupilOn);
  } else if (k == "gaze") {
    int dir = v.toInt();
    tx = (dir < 0) ? -42.0f : (dir > 0 ? 42.0f : 0.0f);
    ty = 0.0f;
    nextGaze = now + 2600;
  } else if (k == "next") {
    if (v.length() == 0) {
      nextEvTitle = "";
      nextEvTime = "";
      nextEvEpoch = 0;
      prefs.remove("nevt");
      prefs.remove("nevtm");
    } else {
      int p1 = v.indexOf('|');
      int p2 = (p1 >= 0) ? v.indexOf('|', p1 + 1) : -1;
      nextEvTitle = asciiClean((p1 < 0) ? v : v.substring(0, p1));
      nextEvTime = (p1 >= 0) ? asciiClean((p2 < 0) ? v.substring(p1 + 1) : v.substring(p1 + 1, p2)) : "";
      nextEvEpoch = 0;
      if (p2 >= 0) {
        String epStr = v.substring(p2 + 1);
        epStr.trim();
        if (epStr.length() >= 9) {
          int64_t ts = strtoll(epStr.c_str(), nullptr, 10);
          if (ts > 100000000000LL) ts /= 1000;
          if (ts > 1700000000LL) nextEvEpoch = (time_t)ts;
        }
      }
      prefs.putString("nevt", nextEvTitle);
      prefs.putString("nevtm", nextEvTime);
    }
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
  if (bleConnected && btEnabled && (now - lastBleKeepalive >= 15000)) {
    lastBleKeepalive = now;
    updateBleStateChar();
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

  if (setPage == 0) {
    drawCentered("EINSTELLUNGEN 1/2", 2, 42, accent);

    const char *btLbl = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (DeskBuddy)");
    drawBtn(73, 82, 320, 54, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

    drawTwoLineBtn(58, 148, 170, 54, cardBg, emotionsOn ? greenBd : cardBd, "EMOTIONEN", emotionsOn ? "An" : "Aus");
    drawTwoLineBtn(238, 148, 170, 54, cardBg, mouthOn ? greenBd : cardBd, "MUND", mouthOn ? "An" : "Aus");

    drawTwoLineBtn(58, 214, 170, 54, cardBg, pupilOn ? greenBd : cardBd, "PUPILLE", pupilOn ? "An" : "Aus");
    drawTwoLineBtn(238, 214, 170, 54, cardBg, cardBd, "SPRUCH-TON", TONE_LABELS[tone_]);

    drawBtn(68, 282, 160, 50, gfx->color565(32, 42, 58), accent, "Termin-Test", 2, COL_WHITE);
    drawBtn(238, 282, 160, 50, cardBg, cardBd, "Aussehen >", 2, COL_WHITE);

    if (statusMsg.length() && (int32_t)(statusMsgUntil - now) > 0) {
      drawCentered(statusMsg.c_str(), 2, 350, accent);
    } else {
      drawCentered(hasValidTime() ? "Uhr: Synchron" : "Uhr: warte auf Handy", 2, 350, COL_GREY);
    }
    drawCentered("BLE-Name: DeskBuddy", 1, 384, COL_GREY);
  } else {
    drawCentered("AUSSEHEN 2/2", 2, 42, accent);

    drawTwoLineBtn(63, 96, 164, 60, cardBg, cardBd, "AUGENFORM", SHAPE_NAMES[eyeShape]);
    gfx->fillRoundRect(239, 96, 164, 60, 10, cardBg);
    gfx->drawRoundRect(239, 96, 164, 60, 10, cardBd);
    gfx->setTextSize(1);
    gfx->setTextColor(gfx->color565(165, 175, 190));
    gfx->setCursor(239 + (164 - 30) / 2, 105);
    gfx->print("FARBE");
    fCirc(239 + 82, 134, 12, accent);
    gfx->drawCircle(239 + 82, 134, 13, COL_WHITE);

    drawTwoLineBtn(63, 170, 164, 60, cardBg, cardBd, "MUND-FORM", MOUTH_LABELS[mouthSel]);
    drawTwoLineBtn(239, 170, 164, 60, cardBg, mouthOn ? greenBd : cardBd, "MUND", mouthOn ? "An" : "Aus");

    drawTwoLineBtn(63, 244, 164, 60, cardBg, pupilOn ? greenBd : cardBd, "PUPILLE", pupilOn ? "An" : "Aus");
    drawTwoLineBtn(239, 244, 164, 60, cardBg, emotionsOn ? greenBd : cardBd, "EMOTIONEN", emotionsOn ? "An" : "Aus");

    drawBtn(123, 322, 220, 50, cardBg, accent, "< Zurueck (1/2)", 2, COL_WHITE);
  }
}

static void handleSettingsTap(int x, int y, uint32_t now) {
  if (setPage == 0) {
    if (hitRect(x, y, 73, 82, 320, 54)) {
      setBluetoothEnabled(!btEnabled);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 148, 170, 54)) {
      emotionsOn = !emotionsOn;
      prefs.putBool("emo", emotionsOn);
      if (!emotionsOn) { cur = nxt = E_NEUTRAL; joyUntil = 0; swapPending = false; }
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 148, 170, 54)) {
      mouthOn = !mouthOn;
      prefs.putBool("mon", mouthOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 58, 214, 170, 54)) {
      pupilOn = !pupilOn;
      prefs.putBool("pup", pupilOn);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 214, 170, 54)) {
      tone_ = (tone_ + 1) % 3;
      prefs.putUChar("tone", tone_);
      updateBleStateChar();
    } else if (hitRect(x, y, 68, 282, 160, 50)) {
      triggerCalNotif("Zahnarzt", "14:30", "In 15 Min - Praxis Dr. Weber", now);
    } else if (hitRect(x, y, 238, 282, 160, 50)) {
      setPage = 1;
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
    } else if (hitRect(x, y, 239, 244, 164, 60)) {
      emotionsOn = !emotionsOn;
      prefs.putBool("emo", emotionsOn);
      if (!emotionsOn) { cur = nxt = E_NEUTRAL; joyUntil = 0; swapPending = false; }
      updateBleStateChar();
    } else if (hitRect(x, y, 123, 322, 220, 50)) {
      setPage = 0;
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
    if (!notif.active && emotionsOn && page == P_EYES && now - t0 >= 250) joyUntil = now + 2000;  // laenger beruehrt = Streicheln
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
      if (emotionsOn && page == P_EYES) showExpr(E_SPARKLE, now, 2200);
      return;
    }

    if (max(ax, ay) > 90 && dur < 800) {  // schnelles Wischen: Seite wechseln
      int d = (ax >= ay) ? dxl : dyl;
      page = (page + (d < 0 ? 1 : P_COUNT - 1)) % P_COUNT;
      setPage = 0;
      joyUntil = 0;
      updateBleStateChar();
    } else if (page == P_SETTINGS) {
      if (dur < 450 && moved < 35) handleSettingsTap(lxLog, lyLog, now);
    } else if (dur < 250 && moved < 30) {  // kurzes Antippen
      if (page == P_EYES) {
        if (emotionsOn) {
          if (lastTapTime > 0 && (now - lastTapTime) <= 450) {
            lastTapTime = 0;
            showExpr(E_LOVE, now, 3800);  // Doppeltippen = Verliebt
          } else {
            lastTapTime = now;
            static const Expr react[] = {E_WINK, E_CURIOUS, E_SURPRISED, E_SPARKLE, E_LAUGH, E_BLUSH};
            Expr pick = react[random(sizeof(react) / sizeof(react[0]))];
            showExpr(pick, now, 3200, (lxLog < CX) ? -1 : 1);
          }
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
  randomSeed((uint32_t)micros() ^ (uint32_t)ESP.getEfuseMac());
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
  emotionsOn = prefs.getBool("emo", true);
  mouthOn = prefs.getBool("mon", true);
  pupilOn = prefs.getBool("pup", true);
  nextEvTitle = prefs.getString("nevt", "");
  nextEvTime = prefs.getString("nevtm", "");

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

// ===================================================================
//  Deskbuddy - Firmware Stufe 1c: Augenformen, Muender, Farben, Beruehrung
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference. Nicht am echten Geraet getestet.
//
//  Bedienung
//   Streicheln (Finger halten oder ueber den Bildschirm fahren) = Freude
//   Kurzes Antippen                                             = naechster Mund
//   BOOT-Taste kurz                                             = naechste Augenform
//   BOOT-Taste 1 bis 3 Sekunden halten                          = naechste Farbe
//   BOOT-Taste laenger als 3 Sekunden halten                    = Anzeige um 90 Grad drehen
//  Alles wird gespeichert.
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <Wire.h>
#if __has_include("TouchDrvCST92xx.h")
#include "TouchDrvCST92xx.h"          // SensorLib 0.3.x
#else
#include "touch/TouchDrvCST92xx.hpp"  // SensorLib 0.4.x
#endif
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
Arduino_Canvas *gfx = new Arduino_Canvas(W, H, panel);  // Framebuffer im PSRAM -> flimmerfrei
TouchDrvCST92xx touch;

// ---------------------------------------------------- Einstellungen
#define COL_BLACK 0x0000
#define CX 233
#define CY 233
#define EYES_Y (CY - 22)    // Hoehe der Augenmitte
#define MOUTH_Y (CY + 92)   // Hoehe des Mundes
#define EYE_DIST 92         // Abstand Augenmitte zur Bildmitte
#define EYE_RX 46           // Oval: Breite (Radius)
#define EYE_RY 62           // Oval: Hoehe (Radius), senkrecht stehend
#define BLINK_MS 240

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255},   // Cyan (Standard Buddy)
  {170, 110, 255},  // Violett (Bat Buddy)
  {90, 255, 150},   // Gruen
  {255, 170, 60},   // Orange
  {255, 110, 170},  // Pink
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);

enum Expr { E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS, E_COUNT };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad), 1 = USB-C unten im Buddy
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, touchOk = false, touching = false;
static float lid = 1.0f;        // 1 = Augen offen, 0 = zu
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;  // Fingerposition in Bildkoordinaten

// ---------------------------------------------------- Zeichen-Helfer (mit Drehung)
static inline void tf(int &x, int &y) {  // Bild -> Display
  int a = x, b = y;
  switch (rotK) {
    case 1: x = W - 1 - b; y = a; break;
    case 2: x = W - 1 - a; y = H - 1 - b; break;
    case 3: x = b; y = H - 1 - a; break;
    default: break;
  }
}
static inline void touchToLogical(int &x, int &y) {  // Display -> Bild
  int a = x, b = y;
  switch (rotK) {
    case 1: x = b; y = W - 1 - a; break;
    case 2: x = W - 1 - a; y = H - 1 - b; break;
    case 3: x = H - 1 - b; y = a; break;
    default: break;
  }
}
static uint16_t eyeColor() {
  const Rgb &c = PALETTE[colIdx];
  return gfx->color565(c.r, c.g, c.b);
}
static void fEll(int cx, int cy, int rx, int ry, uint16_t c) {
  if (rx < 1 || ry < 1) return;
  tf(cx, cy);
  if (rotK & 1) { int t = rx; rx = ry; ry = t; }
  gfx->fillEllipse(cx, cy, rx, ry, c);
}
static void fCirc(int cx, int cy, int r, uint16_t c) {
  tf(cx, cy);
  gfx->fillCircle(cx, cy, r, c);
}
static void fTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  tf(x0, y0); tf(x1, y1); tf(x2, y2);
  gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c);
}
static void fRect(int x0, int y0, int x1, int y1, uint16_t c) {  // Ecken inklusive
  tf(x0, y0); tf(x1, y1);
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

// ---------------------------------------------------- Augen
// Grundform der Augen (auswaehlbar mit BOOT-Taste). Neue Formen: hier einen case ergaenzen
// und SHAPE_N erhoehen.
static void baseEye(int ex, int ey, uint16_t c) {
  switch (eyeShape) {
    case 1:  // Kreis
      fCirc(ex, ey, 54, c);
      break;
    case 2: {  // Kapsel
      int rx = 44, ry = 64;
      fRect(ex - rx, ey - ry + rx, ex + rx, ey + ry - rx, c);
      fCirc(ex, ey - ry + rx, rx, c);
      fCirc(ex, ey + ry - rx, rx, c);
      break;
    }
    case 3:  // Katze mit Schlitz
      fEll(ex, ey, EYE_RX, EYE_RY, c);
      fEll(ex, ey, 9, 52, COL_BLACK);
      break;
    default:  // Oval
      fEll(ex, ey, EYE_RX, EYE_RY, c);
  }
}

// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now) {
  uint16_t c = eyeColor();
  switch (cur) {
    case E_NEUTRAL:
      baseEye(ex, ey, c);
      break;
    case E_HAPPY:  // froehlicher Bogen, nach oben gewoelbt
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
      fStar(ex, ey, 48.0f + 4.0f * sinf(now / 180.0f), c);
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
    default: break;
  }
}

// ---------------------------------------------------- Mund
// Neue Muender: hier einen case ergaenzen und MOUTH_N erhoehen.
static void drawMouth(int mx, int my, uint16_t c) {
  uint16_t pink = gfx->color565(255, 110, 150);
  switch (mouthSel) {
    case 0:  // Katze (w)
      fCirc(mx - 13, my, 14, c);
      fCirc(mx + 13, my, 14, c);
      fCirc(mx - 13, my - 6, 14, COL_BLACK);
      fCirc(mx + 13, my - 6, 14, COL_BLACK);
      break;
    case 1:  // Fledermaus: Laecheln mit Zaehnen
      fCirc(mx, my - 6, 30, c);
      fCirc(mx, my - 18, 30, COL_BLACK);
      fTri(mx - 21, my + 9, mx - 9, my + 13, mx - 15, my + 31, 0xFFFF);
      fTri(mx + 21, my + 9, mx + 9, my + 13, mx + 15, my + 31, 0xFFFF);
      break;
    case 2:  // Laecheln
      fCirc(mx, my - 6, 30, c);
      fCirc(mx, my - 18, 30, COL_BLACK);
      break;
    case 3:  // Grinsen (Halbkreis)
      fCirc(mx, my - 10, 34, c);
      fRect(mx - 36, my - 46, mx + 36, my - 11, COL_BLACK);
      break;
    case 4:  // Zunge raus
      fEll(mx + 12, my + 20, 11, 18, pink);
      fCirc(mx, my - 6, 30, c);
      fCirc(mx, my - 18, 30, COL_BLACK);
      break;
    case 5:  // Staunen (o)
      fCirc(mx, my + 6, 14, c);
      fCirc(mx, my + 6, 7, COL_BLACK);
      break;
    default:  // Flach
      fRect(mx - 18, my, mx + 18, my + 5, c);
  }
}

// ---------------------------------------------------- Ablauf
static void startBlink(uint32_t now) {
  blinking = true;
  blinkT0 = now;
}

static void update(uint32_t now) {
  bool joy = now < joyUntil;

  // Streicheln: Freude
  if (joy) {
    if (cur != E_HAPPY) { cur = E_HAPPY; swapPending = false; }
    exprUntil = joyUntil;
  }

  // Blinzeln (Lider), dabei bei Bedarf den Ausdruck wechseln
  if (blinking) {
    float p = (now - blinkT0) / (float)BLINK_MS;
    if (p >= 1.0f) {
      blinking = false;
      lid = 1.0f;
      nextBlink = now + random(2500, 5500);
    } else {
      lid = fabsf(1.0f - 2.0f * p);
      if (p >= 0.5f && swapPending) { cur = nxt; swapPending = false; }
    }
  } else if (now >= nextBlink && !joy) {
    startBlink(now);
  }

  // Ausdruck planen: meist runde Augen, oefter der froehliche Bogen
  if (!blinking && !joy && now >= exprUntil) {
    if (cur != E_NEUTRAL) {
      nxt = E_NEUTRAL;
      exprUntil = now + random(3500, 8000);
    } else {
      int r = random(100);
      nxt = (r < 45) ? E_HAPPY : (Expr)random(E_SQUINT, E_COUNT);
      exprUntil = now + random(1800, 3200);
    }
    swapPending = true;
    startBlink(now);
  }

  // Blickrichtung: dem Finger folgen, sonst sanft zu zufaelligen Zielen
  if (touching) {
    tx = constrain((lxLog - CX) / 6, -24, 24);
    ty = constrain((lyLog - CY) / 8, -14, 14);
    gx += (tx - gx) * 0.25f;
    gy += (ty - gy) * 0.25f;
  } else {
    if (now >= nextGaze) {
      nextGaze = now + random(1200, 3000);
      if (random(100) < 30) { tx = 0; ty = 0; }
      else { tx = random(-24, 25); ty = random(-14, 15); }
    }
    gx += (tx - gx) * 0.12f;
    gy += (ty - gy) * 0.12f;
  }
}

static void drawFrame(uint32_t now) {
  gfx->fillScreen(COL_BLACK);
  int ey = EYES_Y + (int)gy;
  int exL = CX - EYE_DIST + (int)gx;
  int exR = CX + EYE_DIST + (int)gx;
  drawEye(-1, exL, ey, now);
  drawEye(+1, exR, ey, now);

  if (cur == E_HAPPY) {  // Baeckchen
    uint16_t pink = gfx->color565(255, 110, 150);
    fEll(exL - 4, ey + 66, 30, 12, pink);
    fEll(exR + 4, ey + 66, 30, 12, pink);
  }

  // Augenlider (schwarze Balken von oben und unten)
  float c1 = 1.0f - lid;
  if (c1 > 0.01f) {
    int top = ey - 95 + (int)(c1 * 95);
    int bot = ey + 95 - (int)(c1 * 95);
    for (int s = 0; s < 2; s++) {
      int ex = (s == 0) ? exL : exR;
      fRect(ex - 70, ey - 100, ex + 70, top, COL_BLACK);
      fRect(ex - 70, bot, ex + 70, ey + 100, COL_BLACK);
    }
  }

  drawMouth(CX + (int)(gx * 0.5f), MOUTH_Y + (int)(gy * 0.4f), eyeColor());
  gfx->flush();
}

// ---------------------------------------------------- Beruehrung
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0;
  static bool down = false;
  static int sx = 0, sy = 0, mx = 0, my = 0;
  static int16_t px[2], py[2];
  if (now - lastPoll < 25) return;
  lastPoll = now;

  uint8_t n = touchOk ? touch.getPoint(px, py, 1) : 0;
  if (n > 0) { lastSeen = now; mx = px[0]; my = py[0]; }
  bool pressed = lastSeen > 0 && (now - lastSeen) < 120;

  if (pressed && !down) { down = true; t0 = now; sx = mx; sy = my; }
  if (pressed) {
    int lx = mx, ly = my;
    touchToLogical(lx, ly);
    lxLog = lx; lyLog = ly;
    touching = true;
    if (now - t0 >= 250) joyUntil = now + 2000;  // laenger beruehrt = Streicheln
  } else {
    touching = false;
  }
  if (!pressed && down) {
    down = false;
    uint32_t dur = lastSeen - t0;
    int moved = abs(mx - sx) + abs(my - sy);
    if (dur < 250 && moved < 30) {  // kurzes Antippen = naechster Mund
      mouthSel = (mouthSel + 1) % MOUTH_N;
      prefs.putUChar("mouth", mouthSel);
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
    if (d > 3000) {  // lang: Anzeige drehen
      rotK = (rotK + 1) & 3;
      prefs.putUChar("rot", rotK);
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
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("buddy", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  colIdx = prefs.getUChar("col", 0) % PAL_N;
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  mouthSel = prefs.getUChar("mouth", 0) % MOUTH_N;

  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(255);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  touch.setPins(TP_RST, TP_INT);
  touchOk = touch.begin(Wire, CST92XX_SLAVE_ADDRESS, I2C_SDA, I2C_SCL);
  if (!touchOk) Serial.println("Touch-Init fehlgeschlagen");
}

void loop() {
  uint32_t now = millis();
  handleButton(now);
  handleTouch(now);
  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  drawFrame(now);
}

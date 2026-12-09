// ===================================================================
//  Deskbuddy - Firmware Stufe 1b: Augen (bewegen, blinzeln, Ausdruecke)
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference. Nicht am echten Geraet getestet.
//
//  BOOT-Taste:  kurz druecken = Anzeige um 90 Grad drehen (wird gespeichert)
//               lang halten   = naechste Augenfarbe (wird gespeichert)
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>

// ---------------------------------------------------- Hardware
#define LCD_CS    12
#define LCD_SCLK  38
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define LCD_RST   39
static const int16_t W = 466, H = 466;
// Falls das Bild leicht verschoben wirkt: hier 0 oder 6 probieren
#define COL_OFFSET 6
#define BOOT_PIN 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas *gfx = new Arduino_Canvas(W, H, panel);  // Framebuffer im PSRAM -> flimmerfrei

// ---------------------------------------------------- Einstellungen
#define COL_BLACK 0x0000
#define CX 233
#define CY 233
#define EYE_DIST 92   // Abstand Augenmitte zur Bildmitte
#define EYE_RX 46     // runde Augen: Breite (Radius)
#define EYE_RY 62     // runde Augen: Hoehe (Radius), senkrecht stehend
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

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 0;     // Drehung 0..3 (je 90 Grad)
static uint8_t colIdx = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false;
static float lid = 1.0f;     // 1 = Augen offen, 0 = zu
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;

// ---------------------------------------------------- Zeichen-Helfer (mit Drehung)
static inline void tf(int &x, int &y) {
  int a = x, b = y;
  switch (rotK) {
    case 1: x = W - 1 - b; y = a; break;
    case 2: x = W - 1 - a; y = H - 1 - b; break;
    case 3: x = b; y = H - 1 - a; break;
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
static void fLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {  // dicke Linie mit runden Enden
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
// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now) {
  uint16_t c = eyeColor();
  switch (cur) {
    case E_NEUTRAL:  // rundes Auge, kein Glanzpunkt
      fEll(ex, ey, EYE_RX, EYE_RY, c);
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

static void startBlink(uint32_t now) {
  blinking = true;
  blinkT0 = now;
}

static void update(uint32_t now) {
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
  } else if (now >= nextBlink) {
    startBlink(now);
  }

  // Ausdruck planen: meist runde Augen, oefter der froehliche Bogen
  if (!blinking && now >= exprUntil) {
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

  // Blickrichtung: sanft zu zufaelligen Zielen
  if (now >= nextGaze) {
    nextGaze = now + random(1200, 3000);
    if (random(100) < 30) { tx = 0; ty = 0; }
    else { tx = random(-24, 25); ty = random(-14, 15); }
  }
  gx += (tx - gx) * 0.12f;
  gy += (ty - gy) * 0.12f;
}

static void drawFrame(uint32_t now) {
  gfx->fillScreen(COL_BLACK);
  int ey = CY + (int)gy;
  int exL = CX - EYE_DIST + (int)gx;
  int exR = CX + EYE_DIST + (int)gx;
  drawEye(-1, exL, ey, now);
  drawEye(+1, exR, ey, now);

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
  gfx->flush();
}

// ---------------------------------------------------- BOOT-Taste
static void handleButton(uint32_t now) {
  static bool down = false, longDone = false;
  static uint32_t t0 = 0;
  bool b = (digitalRead(BOOT_PIN) == LOW);
  if (b && !down) { down = true; longDone = false; t0 = now; }
  if (b && down && !longDone && now - t0 > 900) {
    longDone = true;
    colIdx = (colIdx + 1) % PAL_N;
    prefs.putUChar("col", colIdx);
  }
  if (!b && down) {
    down = false;
    if (!longDone && now - t0 > 30) {
      rotK = (rotK + 1) & 3;
      prefs.putUChar("rot", rotK);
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
  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(255);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();
}

void loop() {
  uint32_t now = millis();
  handleButton(now);
  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  drawFrame(now);
}

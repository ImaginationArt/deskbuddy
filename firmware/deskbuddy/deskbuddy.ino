// ============================================================================
//  Deskbuddy  -  Firmware Stufe 1: Augen (bewegen + blinzeln)
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
// ============================================================================
#include <Arduino_GFX_Library.h>
#define BLACK 0x0000
#define WHITE 0xFFFF

// ---------------------------------------------------------------- Hardware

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

Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300  *panel = new Arduino_CO5300(bus, LCD_RST, 0, W, H, COL_OFFSET, 0, 0, 0);
Arduino_Canvas  *gfx = new Arduino_Canvas(W, H, panel);   // Framebuffer im PSRAM -> flimmerfrei

// ---------------------------------------------------------------- Einstellungen
enum EyeStyle { STYLE_OVAL = 0, STYLE_HAPPY = 1 };
static EyeStyle eyeStyle = STYLE_OVAL;       // aktuell gezeigter Stil (Standard: runde Augen)
static EyeStyle pendingStyle = STYLE_OVAL;   // Stil, der beim naechsten Blinzeln uebernommen wird
static uint32_t joyUntilMs = 0, nextJoyMs = 0;

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255},   // Cyan (Standard Buddy)
  {170, 110, 255},  // Lila (Bat Buddy)
  {90, 255, 140},   // Gruen
  {255, 170, 60},   // Orange
  {255, 110, 190},  // Pink
};
static const int PALETTE_N = sizeof(PALETTE) / sizeof(PALETTE[0]);
static int colorIdx = 0;

static const int EYE_DX = 80;        // Abstand Augenmitte zur Bildmitte
static const int EYE_W = 96;         // Breite (Oval)
static const int EYE_H = 132;        // Hoehe (Oval, offen)
static const float LOOK_X = 26.0f;   // max. Blickverschiebung
static const float LOOK_Y = 16.0f;

// ---------------------------------------------------------------- Zustand
static float lookX = 0, lookY = 0, tgtX = 0, tgtY = 0;
static uint32_t nextLookMs = 0, nextBlinkMs = 0;
static bool blinking = false;
static uint32_t blinkStartMs = 0;
static bool doubleBlinkPending = false;

static uint16_t col565(Rgb c, float k = 1.0f) {
  return gfx->color565((uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k));
}

static void setBrightness(uint8_t v) {
  bus->beginWrite();
  bus->writeC8D8(0x51, v);   // CO5300: Display-Helligkeit
  bus->endWrite();
}

static float easeInOut(float t) { return t < 0.5f ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t); }

// 1.0 = offen, 0.0 = zu. Schliessen 70 ms, kurz zu 40 ms, Oeffnen 110 ms.
static float blinkOpenness(uint32_t now) {
  if (!blinking) return 1.0f;
  uint32_t t = now - blinkStartMs;
  if (t < 70) return 1.0f - easeInOut(t / 70.0f);
  if (t < 110) { eyeStyle = pendingStyle; return 0.0f; }   // Stilwechsel im geschlossenen Moment
  if (t < 220) return easeInOut((t - 110) / 110.0f);
  blinking = false;
  if (doubleBlinkPending) { doubleBlinkPending = false; nextBlinkMs = now + 120; }
  return 1.0f;
}

static void startBlink(uint32_t now) {
  blinking = true; blinkStartMs = now;
  doubleBlinkPending = (random(100) < 18);
  nextBlinkMs = now + random(2200, 5800);
}

// Freude: kurz die fliessenden Boegen zeigen, danach wieder runde Augen
static void startJoy(uint32_t now, uint32_t durationMs) {
  pendingStyle = STYLE_HAPPY;
  joyUntilMs = now + durationMs;
}

static void pickNewLook(uint32_t now) {
  int r = random(100);
  if (r < 35) { tgtX = 0; tgtY = 0; }                                 // geradeaus
  else {
    tgtX = (random(-100, 101) / 100.0f) * LOOK_X;
    tgtY = (random(-100, 101) / 100.0f) * LOOK_Y;
  }
  nextLookMs = now + random(1100, 3600);
}

// ---------------------------------------------------------------- Zeichnen
static void drawEyeOval(int cx, int cy, float open, uint16_t col, uint16_t glow) {
  int h = max(8, (int)(EYE_H * open));
  int w = EYE_W + (int)((1.0f - open) * 10);          // beim Blinzeln minimal breiter
  int x = cx - w / 2, y = cy - h / 2;
  int rr = min(w, h) / 2;
  gfx->fillRoundRect(x - 7, y - 7, w + 14, h + 14, rr + 7, glow);
  gfx->fillRoundRect(x, y, w, h, rr, col);
  if (h > 46) gfx->fillCircle(x + (int)(w * 0.68f), y + (int)(h * 0.27f), 9, WHITE);   // Glanzpunkt
}

static void drawEyeHappy(int cx, int cy, float open, uint16_t col, uint16_t glow) {
  int rx = 52, ry = max(4, (int)(48 * open));
  int th = max(3, (int)(20 * open));                   // Strichstaerke
  gfx->fillEllipse(cx, cy + 4, rx + 6, ry + 6, glow);
  gfx->fillEllipse(cx, cy, rx, ry, col);
  gfx->fillEllipse(cx, cy + th, rx - th, max(1, ry - th + 2), BLACK);
  gfx->fillRect(cx - rx - 10, cy + 2, 2 * rx + 20, ry + 30, BLACK);
}

static void drawFrame(uint32_t now) {
  float breathe = 1.0f + 0.015f * sinf(now / 900.0f);
  float open = blinkOpenness(now) * breathe;
  if (open > 1.0f) open = 1.0f;
  Rgb c = PALETTE[colorIdx];
  uint16_t col = col565(c), glow = col565(c, 0.22f);

  gfx->fillScreen(BLACK);
  int cy = H / 2 + (int)lookY, cxl = W / 2 - EYE_DX + (int)lookX, cxr = W / 2 + EYE_DX + (int)lookX;
  if (eyeStyle == STYLE_OVAL) { drawEyeOval(cxl, cy, open, col, glow); drawEyeOval(cxr, cy, open, col, glow); }
  else                        { drawEyeHappy(cxl, cy, open, col, glow); drawEyeHappy(cxr, cy, open, col, glow); }
  gfx->flush();
}

// ---------------------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("Deskbuddy Stufe 1: Augen");
  if (!gfx->begin()) Serial.println("FEHLER: Display/Framebuffer konnte nicht gestartet werden (PSRAM aktiv?)");
  setBrightness(255);
  gfx->fillScreen(BLACK);
  gfx->flush();
  randomSeed(esp_random());
  uint32_t now = millis();
  nextBlinkMs = now + 1500;
  nextJoyMs = now + random(15000, 35000);
  pickNewLook(now);
  Serial.println("Befehle ueber Serial: b = blinzeln, c = Farbe, h = Freude zeigen");
}

void loop() {
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  if (now - lastFrame < 33) return;                    // ca. 30 FPS
  float dt = (now - lastFrame) / 1000.0f;
  lastFrame = now;

  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == 'b') startBlink(now);
    else if (ch == 'c') colorIdx = (colorIdx + 1) % PALETTE_N;
    else if (ch == 'h') startJoy(now, 3500);
  }

  // Freude kommt von selbst immer mal wieder (spaeter auch durch Streicheln)
  if (pendingStyle == STYLE_OVAL && eyeStyle == STYLE_OVAL && now >= nextJoyMs) startJoy(now, random(2500, 4500));
  if (pendingStyle == STYLE_HAPPY && now >= joyUntilMs) {
    pendingStyle = STYLE_OVAL;
    nextJoyMs = now + random(20000, 50000);
  }
  if (!blinking && pendingStyle != eyeStyle) { startBlink(now); doubleBlinkPending = false; }

  if (now >= nextLookMs) pickNewLook(now);
  if (!blinking && now >= nextBlinkMs) startBlink(now);

  float k = 1.0f - expf(-dt * 11.0f);                  // weiches Nachziehen
  lookX += (tgtX - lookX) * k;
  lookY += (tgtY - lookY) * k;

  drawFrame(now);
}

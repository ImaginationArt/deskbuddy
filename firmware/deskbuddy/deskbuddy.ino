// ===================================================================
//  Deskbuddy - Firmware Stufe 2a: WLAN, Uhr, Sprueche, Handy-Oberflaeche
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference. Nicht am echten Geraet getestet.
//
//  Bedienung am Buddy
//   Streicheln (Augen-Seite)                  = Freude
//   Kurzes Antippen (Augen-Seite)             = naechster Mund
//   Kurzes Antippen (Spruch-Seite)            = naechster Spruch
//   Wischen                                   = Seite wechseln (Augen, Uhr, Spruch)
//   BOOT-Taste kurz                           = naechste Augenform
//   BOOT-Taste 1 bis 3 Sekunden halten        = naechste Farbe
//   BOOT-Taste laenger als 3 Sekunden halten  = Anzeige um 90 Grad drehen (Neustart)
//  Alles wird gespeichert. Einstellungen auch am Handy: Adresse steht auf der Uhr-Seite.
// ===================================================================
#include <Arduino_GFX_Library.h>
#include <Preferences.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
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
WebServer server(80);

// ---------------------------------------------------- Einstellungen
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_GREY 0x7BEF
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
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);  // colIdx == PAL_N: eigene Farbe

enum Expr { E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS, E_COUNT };
enum Page { P_EYES, P_CLOCK, P_QUOTE, P_COUNT };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach
// Namen fuer die Handy-Oberflaeche (Reihenfolge wie oben)
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_NAMES[MOUTH_N] = {"Katze", "Fledermaus", "Lächeln", "Grinsen", "Zunge", "Staunen", "Flach"};
static const char *EXPR_NAMES[E_COUNT - 1] = {"Freude", "Zusammengekniffen", "Sterne", "Spirale", "x x"};  // Expr 1..5

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad), 1 = USB-C unten im Buddy
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0, tone_ = 2;  // tone_: 0 sarkastisch, 1 lieb, 2 gemischt
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES;
static int quoteShift = 0;
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, touchOk = false, touching = false;
static bool online = false, apMode = false;
static float lid = 1.0f;        // 1 = Augen offen, 0 = zu
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;  // Fingerposition in Bildkoordinaten
static const char *WD[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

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
  if (colIdx >= PAL_N) return gfx->color565((customCol >> 16) & 255, (customCol >> 8) & 255, customCol & 255);
  const Rgb &c = PALETTE[colIdx];
  return gfx->color565(c.r, c.g, c.b);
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
static void drawWrapped(const char *s, int size, uint16_t col, int maxc) {
  String lines[8];
  int n = 0;
  String cur_ = "", word = "";
  String t = String(s) + " ";
  for (unsigned i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c != ' ') { word += c; continue; }
    if (cur_.length() + word.length() + (cur_.length() ? 1 : 0) > (unsigned)maxc && cur_.length()) {
      if (n < 8) lines[n++] = cur_;
      cur_ = word;
    } else {
      cur_ += (cur_.length() ? " " : "") + word;
    }
    word = "";
  }
  if (cur_.length() && n < 8) lines[n++] = cur_;
  int lh = size * 8 + 8;
  int y = CY - (n * lh) / 2;
  for (int i = 0; i < n; i++) drawCentered(lines[i].c_str(), size, y + i * lh, col);
}
static void showText(const char *a, const char *b = "") {
  gfx->fillScreen(COL_BLACK);
  drawCentered(a, 3, 190, COL_WHITE);
  drawCentered(b, 3, 240, eyeColor());
  gfx->flush();
}

// ---------------------------------------------------- Augen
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
      fTri(mx - 21, my + 9, mx - 9, my + 13, mx - 15, my + 31, COL_WHITE);
      fTri(mx + 21, my + 9, mx + 9, my + 13, mx + 15, my + 31, COL_WHITE);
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

// ---------------------------------------------------- Ablauf der Augen
static void startBlink(uint32_t now) {
  blinking = true;
  blinkT0 = now;
}

static void showExpr(Expr e, uint32_t now) {  // Ausdruck per Handy ausloesen
  nxt = e;
  swapPending = true;
  startBlink(now);
  exprUntil = now + 4500;
  joyUntil = 0;
}

static void update(uint32_t now) {
  bool joy = now < joyUntil;

  if (joy) {  // Streicheln: Freude
    if (cur != E_HAPPY) { cur = E_HAPPY; swapPending = false; }
    exprUntil = joyUntil;
  }

  if (blinking) {  // Blinzeln, dabei bei Bedarf den Ausdruck wechseln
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

  if (!blinking && !joy && now >= exprUntil) {  // meist runde Augen, oefter der Bogen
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

  if (touching && page == P_EYES) {  // Blick folgt dem Finger, sonst zufaellige Ziele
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

// ---------------------------------------------------- Seiten
static void drawEyesPage(uint32_t now) {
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

  float c1 = 1.0f - lid;  // Augenlider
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
}

static void drawClockPage() {
  struct tm ti;
  char buf[24];
  bool ok = getLocalTime(&ti, 0);
  if (ok) snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
  else strcpy(buf, "--:--");
  drawCentered(buf, 10, 140, eyeColor());
  if (ok) {
    snprintf(buf, sizeof(buf), "%s %02d.%02d.", WD[ti.tm_wday], ti.tm_mday, ti.tm_mon + 1);
    drawCentered(buf, 4, 245, COL_WHITE);
  } else {
    drawCentered(online ? "Zeit wird geholt" : "keine Zeit", 3, 245, COL_GREY);
  }
  if (online) {
    drawCentered("Handy-Adresse:", 2, 330, COL_GREY);
    drawCentered(WiFi.localIP().toString().c_str(), 2, 356, COL_GREY);
  } else if (apMode) {
    drawCentered("WLAN: DeskBuddy-Setup", 2, 330, COL_GREY);
    drawCentered("Adresse 192.168.4.1", 2, 356, COL_GREY);
  }
}

static void drawQuotePage() {
  drawWrapped(pickQuote(), 3, COL_WHITE, 15);
}

// ---------------------------------------------------- Handy-Oberflaeche
static const char CTRL_HTML[] PROGMEM = R"HTML(<!doctype html><html lang=de><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>DeskBuddy</title>
<style>body{font-family:system-ui,sans-serif;background:#14161a;color:#eee;max-width:460px;margin:auto;padding:18px}
h2{margin:.2em 0}h3{margin:1.4em 0 .4em;color:#9ab}
button,select,input{font-size:17px;margin:4px 3px;padding:10px 12px;border-radius:10px;border:0;max-width:100%}
button{background:#2f7df6;color:#fff}button.g{background:#2b2f38}button.sw{width:48px;height:48px;border:3px solid #14161a}
button.sel{outline:3px solid #fff}input[type=color]{height:52px;width:100%;padding:2px}select{background:#242831;color:#eee}</style></head><body>
<h2>DeskBuddy</h2>
<h3>Augenfarbe</h3><div id=pal></div>
<input type=color id=cc value="#33ccff" onchange="s('color='+encodeURIComponent(this.value))">
<h3>Augenform</h3><div id=shapes></div>
<h3>Mund</h3><div id=mouths></div>
<h3>Ausdruck zeigen</h3><div id=exprs></div>
<h3>Sprüche</h3>
<select id=tone onchange="s('tone='+this.value)"><option value=2>Gemischt</option><option value=0>Sarkastisch</option><option value=1>Lieb</option></select>
<h3>Anzeige</h3>
<button class=g onclick="s('page=0')">Augen</button><button class=g onclick="s('page=1')">Uhr</button><button class=g onclick="s('page=2')">Spruch</button>
<p><a href=/wifi style="color:#888">WLAN zurücksetzen</a></p>
<script>
const $=id=>document.getElementById(id);
async function s(q){await fetch('/set?'+q);load();}
async function load(){
 const d=await(await fetch('/api/state')).json();
 $('pal').innerHTML=d.pal.map((c,i)=>`<button class="sw ${i==d.col?'sel':''}" style="background:${c}" onclick="s('col=${i}')"></button>`).join('');
 const L=(arr,cur,k)=>arr.map((n,i)=>`<button class="${i==cur?'':'g'}" onclick="s('${k}=${i}')">${n}</button>`).join('');
 $('shapes').innerHTML=L(d.shapes,d.shape,'shape');
 $('mouths').innerHTML=L(d.mouths,d.mouth,'mouth');
 $('exprs').innerHTML=d.exprs.map((n,i)=>`<button class=g onclick="s('expr=${i+1}')">${n}</button>`).join('');
 $('tone').value=d.tone;
}
load();
</script></body></html>)HTML";

static const char SETUP_HTML[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>DeskBuddy Setup</title>
<style>body{font-family:system-ui,sans-serif;background:#14161a;color:#eee;max-width:420px;margin:auto;padding:18px}
input,button{font-size:18px;width:100%;margin:8px 0;padding:12px;border-radius:10px;border:0;box-sizing:border-box}
button{background:#2f7df6;color:#fff}</style></head><body><h2>DeskBuddy: WLAN</h2>
<form action=/save method=get><input name=ssid placeholder="WLAN-Name" required>
<input name=pass type=password placeholder="Passwort"><button>Speichern</button></form></body></html>)HTML";

static void handleState() {
  String j = "{\"shape\":" + String(eyeShape) + ",\"mouth\":" + String(mouthSel) + ",\"col\":" + String(colIdx) +
             ",\"tone\":" + String(tone_) + ",\"page\":" + String(page) + ",\"pal\":[";
  for (int i = 0; i < PAL_N; i++) {
    char b[12];
    snprintf(b, sizeof(b), "\"#%02x%02x%02x\"", PALETTE[i].r, PALETTE[i].g, PALETTE[i].b);
    if (i) j += ",";
    j += b;
  }
  j += "],\"shapes\":[";
  for (int i = 0; i < SHAPE_N; i++) { if (i) j += ","; j += "\""; j += SHAPE_NAMES[i]; j += "\""; }
  j += "],\"mouths\":[";
  for (int i = 0; i < MOUTH_N; i++) { if (i) j += ","; j += "\""; j += MOUTH_NAMES[i]; j += "\""; }
  j += "],\"exprs\":[";
  for (int i = 0; i < E_COUNT - 1; i++) { if (i) j += ","; j += "\""; j += EXPR_NAMES[i]; j += "\""; }
  j += "]}";
  server.send(200, "application/json", j);
}

static void handleSet() {
  if (server.hasArg("shape")) {
    eyeShape = constrain(server.arg("shape").toInt(), 0, SHAPE_N - 1);
    prefs.putUChar("shape", eyeShape);
  }
  if (server.hasArg("mouth")) {
    mouthSel = constrain(server.arg("mouth").toInt(), 0, MOUTH_N - 1);
    prefs.putUChar("mouth", mouthSel);
  }
  if (server.hasArg("col")) {
    colIdx = constrain(server.arg("col").toInt(), 0, PAL_N - 1);
    prefs.putUChar("col", colIdx);
  }
  if (server.hasArg("color")) {  // eigene Farbe als #rrggbb
    customCol = strtoul(server.arg("color").c_str() + 1, nullptr, 16) & 0xFFFFFF;
    colIdx = PAL_N;
    prefs.putUInt("ccol", customCol);
    prefs.putUChar("col", colIdx);
  }
  if (server.hasArg("tone")) {
    tone_ = constrain(server.arg("tone").toInt(), 0, 2);
    prefs.putUChar("tone", tone_);
  }
  if (server.hasArg("page")) page = constrain(server.arg("page").toInt(), 0, P_COUNT - 1);
  if (server.hasArg("expr")) {
    page = P_EYES;
    showExpr((Expr)constrain(server.arg("expr").toInt(), 1, E_COUNT - 1), millis());
  }
  server.send(200, "text/plain", "ok");
}

static void setupRoutes() {
  server.on("/", []() { server.send_P(200, "text/html", CTRL_HTML); });
  server.on("/set", handleSet);
  server.on("/api/state", handleState);
  server.on("/wifi", []() {
    prefs.remove("ssid");
    prefs.remove("pass");
    server.send(200, "text/plain", "WLAN geloescht, starte neu...");
    delay(500);
    ESP.restart();
  });
}

static void startNetwork() {
  String ssid = prefs.getString("ssid", ""), pass = prefs.getString("pass", "");
  if (ssid.length()) {
    showText("Verbinde WLAN...");
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t t = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) delay(250);
    if (WiFi.status() == WL_CONNECTED) {
      configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");  // Deutschland
      MDNS.begin("deskbuddy");
      setupRoutes();
      server.begin();
      online = true;
      showText("Handy-Adresse:", WiFi.localIP().toString().c_str());
      delay(5000);
      return;
    }
  }
  apMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP("DeskBuddy-Setup");
  server.on("/", []() { server.send_P(200, "text/html", SETUP_HTML); });
  server.on("/save", []() {
    prefs.putString("ssid", server.arg("ssid"));
    prefs.putString("pass", server.arg("pass"));
    server.send(200, "text/plain", "Gespeichert, starte neu...");
    delay(500);
    ESP.restart();
  });
  server.begin();
  showText("WLAN: DeskBuddy-Setup", "192.168.4.1");
  delay(6000);
}

// ---------------------------------------------------- Beruehrung
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0;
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
    if (page == P_EYES && now - t0 >= 250) joyUntil = now + 2000;  // laenger beruehrt = Streicheln
  } else {
    touching = false;
  }

  if (!pressed && down) {
    down = false;
    uint32_t dur = lastSeen - t0;
    int moved = abs(mx - sx) + abs(my - sy);
    int dxl = lxLog - sxL, dyl = lyLog - syL;
    int ax = abs(dxl), ay = abs(dyl);
    if (max(ax, ay) > 90) {  // Wischen: Seite wechseln
      int d = (ax >= ay) ? dxl : dyl;
      page = (page + (d < 0 ? 1 : P_COUNT - 1)) % P_COUNT;
      joyUntil = 0;
    } else if (dur < 250 && moved < 30) {  // kurzes Antippen
      if (page == P_EYES) {
        mouthSel = (mouthSel + 1) % MOUTH_N;
        prefs.putUChar("mouth", mouthSel);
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
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("buddy", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  colIdx = prefs.getUChar("col", 0);
  if (colIdx > PAL_N) colIdx = 0;
  customCol = prefs.getUInt("ccol", 0x33CCFF);
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  mouthSel = prefs.getUChar("mouth", 0) % MOUTH_N;
  tone_ = prefs.getUChar("tone", 2) % 3;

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

  startNetwork();
}

void loop() {
  uint32_t now = millis();
  server.handleClient();
  handleButton(now);
  handleTouch(now);
  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  gfx->fillScreen(COL_BLACK);
  if (page == P_CLOCK) drawClockPage();
  else if (page == P_QUOTE) drawQuotePage();
  else drawEyesPage(now);
  gfx->flush();
}

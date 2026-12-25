// ===================================================================
//  QuestBuddy (BuddyGo) - Firmware 2.2: Deutsch/Englisch, Bunter Quest-Mix & Erfolge
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
//
//  Bedienung am QuestBuddy
//   Streicheln (Augen-Seite)                  = Freude (wenn Emotionen An & Akku > 20%)
//   Kurzes Antippen (Augen-Seite)             = Reaktion
//   Antippen einer Aufgabe                    = Bestaetigungs-Ansicht (ERLEDIGT / Tauschen)
//   Doppeltippen (egal wo)                    = Aktueller Tag (Kalenderblatt-Overlay)
//   Wischen links/rechts (oder < / >)         = Augen <-> Tag (3) <-> Woche <-> Monat <-> Erfolge
//   Hoch-/Runter-Wischen                      = Einstellungen (1/2 <-> 2/2, nochmal = Zurueck)
//   BOOT-Taste kurz / mittel / lang           = Augenform / Farbe / Drehung (90 Grad)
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
#define AXP2101_ADDR 0x34 // X-Powers AXP2101 PMIC auf dem gemeinsamen I2C-Bus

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
#define BLINK_CLOSE 90    // Lid schliesst knackig
#define BLINK_HOLD 45     // kurz ganz zu
#define BLINK_OPEN 150    // oeffnet weich

struct Rgb { uint8_t r, g, b; };
static const Rgb PALETTE[] = {
  {60, 220, 255},   // Cyan (Standard Buddy)
  {170, 110, 255},  // Violett (Bat Buddy)
  {90, 255, 150},   // Gruen
  {255, 170, 60},   // Orange
  {255, 110, 170},  // Pink
  {255, 225, 45},   // Gelb
  {255, 55, 65},    // Rot
  {255, 255, 255},  // Weiss
};
static const int PAL_N = sizeof(PALETTE) / sizeof(PALETTE[0]);  // colIdx == PAL_N: eigene Farbe

static uint8_t lang = 0;             // 0 = Deutsch, 1 = English
static bool langSetupActive = false; // Erststart-Sprachauswahl nach dem Flashen

enum Expr {
  E_NEUTRAL, E_HAPPY, E_SQUINT, E_STAR, E_SPIRAL, E_CROSS,
  E_SURPRISED, E_SKEPTIC, E_SLEEPY, E_ANGRY, E_SAD,
  E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE,
  E_EXHAUSTED, E_COUNT
};
enum Page { P_EYES, P_DAILY, P_WEEKLY, P_MONTHLY, P_ACHIEV, P_SETTINGS, P_COUNT };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_LABELS[MOUTH_N] = {"Katze", "Fledermaus", "L\303\244cheln", "Grinsen", "Zunge", "Staunen", "Flach"};

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad)
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0;
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES, setPage = 0, prevMainPage = P_EYES;
static uint8_t briLevel = 2;    // 0=Eco(90), 1=Mittel(165), 2=Hell(255)
static const uint8_t BRI_VALS[3] = {90, 165, 255};
static const char *BRI_LABELS[3] = {"Eco", "Mittel", "Hell"};
static const char *SHAPE_NAMES_EN[SHAPE_N] = {"Oval", "Circle", "Capsule", "Cat"};
static const char *MOUTH_LABELS_EN[MOUTH_N] = {"Cat", "Bat", "Smile", "Grin", "Tongue", "Wow", "Flat"};
static const char *BRI_LABELS_EN[3] = {"Eco", "Medium", "Bright"};
static const char *LVL_TITLES_EN[10] = {"Curious Spark", "Daily Explorer", "Sun Collector", "Heart Wanderer", "Joy Giver", "Luck Finder", "Light Bringer", "Soul Friend", "World Smiler", "Quest Legend"};
static const char *ACC_NAMES_EN[5] = {"None", "Crown", "Hearts", "Flower", "Halo"};
static const char *SPEC_COL_NAMES_EN[3] = {"Gold", "Aurora", "Rainbow"};
static const char *MON_EN[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
static const char *MON_FULL_EN[12] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
static const char *WD_EN[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
static const char *WD_FULL_EN[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
static const int MAIN_PAGE_N = 5;  // Augen, Tag (3), Woche, Monat, Erfolge (Einstellungen ueber Hoch/Runter)
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool rtcOk = false;
static bool pmuOk = false, battPresent = false, battCharging = false, lowBattMode = false;
static uint8_t battPct = 100, lowBattHits = 0;
static uint16_t battMv = 0;
static bool dayOverlayActive = false;
static uint32_t dayOverlayAt = 0, lastGlobalTap = 0;
static uint8_t lastTapPage = P_EYES;
static const char *MON_FULL[12] = {"JANUAR", "FEBRUAR", "M\303\204RZ", "APRIL", "MAI", "JUNI", "JULI", "AUGUST", "SEPTEMBER", "OKTOBER", "NOVEMBER", "DEZEMBER"};
static const char *WD_FULL[7] = {"SONNTAG", "MONTAG", "DIENSTAG", "MITTWOCH", "DONNERSTAG", "FREITAG", "SAMSTAG"};
static bool emotionsOn = true, mouthOn = false;
static float lid = 1.0f;
static int skepSide = 1;
static uint32_t blinkT0 = 0, nextBlink = 2500, exprUntil = 3000, nextGaze = 1000, lastFrame = 0, joyUntil = 0;
static float gx = 0, gy = 0, tx = 0, ty = 0;
static int lxLog = CX, lyLog = CY;
static String statusMsg = "";
static uint32_t statusMsgUntil = 0;

// Bluetooth (BLE) Zustand & Puffer
static BLEServer *bleServer = nullptr;
static BLECharacteristic *bleStateChar = nullptr;
static bool btEnabled = true, bleConnected = false, bleInited = false, bleNeedRestartAdv = false;
static uint32_t bleAdvT0 = 0, lastBleKeepalive = 0;
static portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;
static char bleCmdBuf[192] = {0};
static volatile bool bleCmdPending = false;

// ---------------------------------------------------- Cozy-RPG Quest-Zustand & Belohnungen
static const int SPEC_COL_BASE = PAL_N + 1;  // 9=Gold, 10=Polarlicht, 11=Regenbogen
static const int SPEC_COL_N = 3;
static const int ACC_N = 5;                  // 0=Keins, 1=Krone, 2=Herzen, 3=Blume, 4=Halo
static const int LVL_N = 10;
static const int ACH_N = 12;
static const uint32_t LVL_XP[LVL_N] = {0, 100, 300, 600, 1000, 1500, 2100, 2800, 3600, 4500};
static const char *LVL_TITLES[LVL_N] = {
  "Neugieriger Funken", "Alltags-Entdecker", "Sonnen-Sammler", "Herzens-Wanderer", "Freude-Schenker",
  "Gl\303\274cks-Finder", "Licht-Bringer", "Seelen-Freund", "Welten-L\303\244chler", "Quest-Legende"
};
static const char *ACC_NAMES[ACC_N] = {"Keins", "Krone", "Herzen", "Blume", "Halo"};
static const uint8_t ACC_REQ_LVL[ACC_N] = {1, 2, 3, 5, 7};
static const char *SPEC_COL_NAMES[SPEC_COL_N] = {"Gold", "Polarlicht", "Regenbogen"};
static const uint8_t SPEC_COL_REQ[SPEC_COL_N] = {2, 4, 6};

struct AchDef {
  const char *title;
  const char *desc;
  uint16_t target;
  uint8_t r, g, b;
};
static const AchDef ACH_DEFS[ACH_N] = {
  {"Erster Schritt",   "1. Aufgabe erledigt",      1,  60, 220, 255},
  {"Tages-Triple",     "3 Tages-Quests an 1 Tag",  1, 255, 208,  28},
  {"Wochen-Held",      "1. Wochen-Quest fertig",   1,  75, 230, 145},
  {"Monats-Meister",   "1. Monats-Quest fertig",   1, 255, 165,  55},
  {"Alltags-Starter",  "5 Aufgaben erledigt",      5, 100, 200, 255},
  {"Flei\303\237ig dabei",   "15 Aufgaben erledigt",    15, 165, 120, 255},
  {"Quest-Sammler",    "30 Aufgaben erledigt",    30, 255, 125, 175},
  {"3 aktive Tage",    "An 3 Tagen gequestet",     3,  90, 240, 185},
  {"7 aktive Tage",    "An 7 Tagen gequestet",     7, 255, 215,  70},
  {"Triple-Serie",     "3x alle 3 Tages-Quests",   3, 255, 140,  70},
  {"Buddy-Freund",     "Level 5 erreicht",         5, 255, 105, 160},
  {"Quest-Legende",    "Lvl 10 oder 50 Quests",   10, 255, 225,  65},
};

struct AchDefEn { const char *title; const char *desc; };
static const AchDefEn ACH_DEFS_EN[ACH_N] = {
  {"First Step", "1st quest completed"},
  {"Daily Triple", "3 daily quests in 1 day"},
  {"Weekly Hero", "1st weekly quest done"},
  {"Monthly Master", "1st monthly quest done"},
  {"Daily Starter", "5 quests completed"},
  {"Busy Explorer", "15 quests completed"},
  {"Quest Collector", "30 quests completed"},
  {"3 Active Days", "Quested on 3 days"},
  {"7 Active Days", "Quested on 7 days"},
  {"Triple Streak", "3x all 3 daily quests"},
  {"Buddy Friend", "Reached level 5"},
  {"Quest Legend", "Lvl 10 or 50 quests"},
};

static uint32_t qXp = 0;
static uint16_t qDoneD = 0, qDoneW = 0, qDoneM = 0, qStreak = 0, qPerfDays = 0;
static uint16_t qOffD = 0, qOffW = 0, qOffM = 0;
static uint16_t qSkipD[3] = {0, 0, 0};
static uint16_t qSkipW = 0, qSkipM = 0;
static uint16_t qAchMask = 0;
static uint8_t qDoneMaskD = 0;  // Bits 0..2 fuer die 3 Tages-Quests des aktuellen Tages
static uint8_t qBadges = 0, accIdx = 0, achPage = 0;
static int32_t qLastD = 0, qLastW = 0, qLastM = 0;
static bool questConfirmActive = false;
static uint8_t confirmKind = 0, confirmSlot = 0;
static uint32_t questCelebUntil = 0;
static int questCelebXp = 0;
static bool questCelebLvlUp = false;
static char questCelebNote[44] = "";
static char questCelebAch[44] = "";
static void updateBleStateChar();

#define BLE_SVC_UUID   "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define BLE_NOTIF_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"
#define BLE_CMD_UUID   "beb5483e-36e1-4688-b7f5-ea07361b26a9"
#define BLE_STATE_UUID "beb5483e-36e1-4688-b7f5-ea07361b26aa"

// ---------------------------------------------------- Versteckte 429 Cozy-RPG Quests (365 Tag + 52 Woche + 12 Monat)
static const char *Q_DAILY[] PROGMEM = {
  "Geh heute 10 Minuten an der frischen Luft spazieren.",
  "Mach 5 Minuten lang ganz entspannt Schultern und Nacken locker.",
  "Nimm heute einmal bewusst die Treppe statt dem Aufzug.",
  "Stell dich f\303\274r 3 Minuten ans offene Fenster und atme tief durch.",
  "Lauf eine kleine Extrarunde um den Block ohne Ziel.",
  "Mach einen kurzen Spaziergang und achte nur auf Ger\303\244usche.",
  "Streck dich direkt nach dem Aufstehen einmal bis in die Zehen.",
  "Geh heute in der Pause kurz vor die T\303\274r und tanke Tageslicht.",
  "Spaziere 15 Minuten lang in deinem liebsten Tempo ohne Handy.",
  "Mach 10 Kniebeugen oder leichte Dehn\303\274bungen zwischendurch.",
  "Such dir drau\303\237en eine Bank und sitz einfach kurz in der Sonne.",
  "Geh heute zu Fu\303\237 einkaufen oder erledige einen Weg zu Fu\303\237.",
  "Sch\303\274ttel nach der Arbeit Arme und Beine 30 Sekunden aus.",
  "Mach einen kurzen Abendspaziergang und schau in den Himmel.",
  "Steh heute jede Stunde einmal auf und geh ein paar Schritte.",
  "Kreise deine Hand- und Fu\303\237gelenke ganz in Ruhe f\303\274r 2 Minuten.",
  "Lauf heute eine Stra\303\237e entlang, in der du selten bist.",
  "Bleib drau\303\237en stehen und sp\303\274re Wind oder Sonne auf der Haut.",
  "Tanze zu genau einem Lieblingssong durch dein Zimmer.",
  "Mach einen 10-Minuten-Walk w\303\244hrend du einen Podcast h\303\266rst.",
  "Geh heute eine Station fr\303\274her raus und lauf den Rest.",
  "Lehn dich an eine Wand oder ein Gel\303\244nder und dehn den R\303\274cken.",
  "Mach drau\303\237en 5 ganz bewusste tiefe Atemz\303\274ge in den Bauch.",
  "Geh heute barfu\303\237 \303\274ber Teppich, Gras oder k\303\274hlen Boden.",
  "Mach eine Mini-Wanderung im n\303\244chsten Gr\303\274n oder Park.",
  "Schau heute beim Gehen nach oben statt aufs Display.",
  "Geh ein St\303\274ck schneller f\303\274r 3 Minuten und werde wieder langsam.",
  "Mach eine kurze Yoga- oder Katzenbuckel-Dehnung auf dem Boden.",
  "Trink ein Glas Wasser und geh dazu einmal durch alle R\303\244ume.",
  "Mach einen kleinen Spaziergang kurz vor Sonnenuntergang.",
  "Lauf heute ohne Kopfh\303\266rer durch die Stadt oder Natur.",
  "Leg die H\303\244nde in den Nacken und \303\266ffne kurz deinen Brustkorb.",
  "Such drau\303\237en nach dem n\303\244chsten Baum und schau ihm kurz zu.",
  "Geh heute mittag einmal um ein Geb\303\244ude oder einen Teich herum.",
  "Mach 2 Minuten Wadenheben w\303\244hrend der Kaffee oder Tee zieht.",
  "Steig aufs Rad oder mach einen flotten 15-Minuten-Spaziergang.",
  "Geh heute bewusst langsam, als h\303\244ttest du alle Zeit der Welt.",
  "Streck die Arme hoch zum Himmel und g\303\244hn einmal herzhaft.",
  "Mach eine kurze Atem-Pause auf dem Balkon oder vor der Haust\303\274r.",
  "Lauf heute einmal ans Wasser: Fluss, Bach, See oder Brunnen.",
  "Leg dich f\303\274r 3 Minuten flach auf den R\303\274cken und entspann alles.",
  "Mach beim Z\303\244hneputzen kurz Balance auf einem Bein.",
  "Spaziere heute an einem Feld, Park oder einer Allee vorbei.",
  "Geh nach dem Essen 10 Minuten locker umher f\303\274r gute Laune.",
  "Such heute drau\303\237en eine sonnige Ecke und bleib 5 Minuten.",
  "Lockere deine Kiefern und lass die Schultern bewusst sinken.",
  "Geh heute einmal fr\303\274h morgens oder sp\303\244t abends kurz raus.",
  "Mach 5 tiefe Ausfallschritte links und rechts ganz ohne Eile.",
  "Schau heute mindestens einmal weit in die Ferne f\303\274r die Augen.",
  "Lauf eine ungewohnte Abk\303\274rzung oder Nebenstra\303\237e auf dem Heimweg.",
  "Steh auf, dreh dich zum Licht und l\303\244chle in die Luft.",
  "Mach einen Mini-Spaziergang nur bis zur n\303\244chsten Kreuzung.",
  "Lass dir heute f\303\274r 5 Minuten frischen Wind um die Nase wehen.",
  "Beweg dich heute f\303\274r 10 Minuten genau so, wie es Spa\303\237 macht.",
  "Schlendere heute gem\303\274tlich durch ein ruhiges Wohnviertel.",
  "Mach eine 3-Minuten-Pause mit Kreisen beider Schultern nach hinten.",
  "Geh heute ein St\303\274ck durchs Gr\303\274ne und z\303\244hle 5 B\303\244ume.",
  "Steh beim Telefonieren auf und lauf entspannt hin und her.",
  "Mach heute eine kurze Stretch-Session vor dem Schlafengehen.",
  "Geh raus, auch wenn das Wetter grau ist, f\303\274r nur 5 Minuten.",
  "Such drau\303\237en einen Punkt am Horizont und schau 1 Minute hin.",
  "Mach heute einen langsamen Verdauungsspaziergang nach dem Lunch.",
  "Streck jede Seite deines K\303\266rpers sanft wie eine Katze.",
  "Lauf heute eine Runde um einen Spielplatz, Park oder Sportplatz.",
  "Atme 4 Sekunden ein, halte kurz, atme 6 Sekunden ruhig aus.",
  "Geh heute einmal \303\274ber Kopfsteinpflaster, Waldweg oder Schotter.",
  "Setz dich heute f\303\274r 5 Minuten drau\303\237en hin und schau einfach.",
  "Mach heute 20 lockere Hampelm\303\244nner oder marschiere auf der Stelle.",
  "Spaziere heute einmal ohne Einkaufsliste an Schaufenstern vorbei.",
  "Mach einen kurzen Fr\303\274h- oder Abendrundgang um das eigene Haus.",
  "\303\226ffne zwei Fenster weit f\303\274r frische Durchzug-Energie.",
  "Schlie\303\237e die Augen beim Strecken und sp\303\274re jeden Muskel.",
  "Lass heute die Beine baumeln oder leg sie 5 Minuten hoch.",
  "Mach ein Foto von etwas, das dich heute spontan zum L\303\244cheln bringt.",
  "Fotografiere ein sch\303\266nes Lichtspiel oder einen Schatten an der Wand.",
  "Mach ein Bild von deinem Kaffee, Tee oder Lieblingsgetr\303\244nk.",
  "Fotografiere eine Pflanze, Blume oder ein Blatt ganz aus der N\303\244he.",
  "Mach ein Foto vom heutigen Himmel - egal ob blau, wolkig oder bunt.",
  "Finde drau\303\237en deine heutige Lieblingsfarbe und fotografiere sie.",
  "Mach ein lustiges oder niedliches Foto mit deinem Buddy auf dem Tisch.",
  "Fotografiere ein interessantes altes Geb\303\244ude, Tor oder Fenster.",
  "Mach ein Foto von einem Tier: Hund, Katze, Vogel oder K\303\244fer.",
  "Knipse heute ein Detail, an dem du sonst immer vorbeigehst.",
  "Mach ein Foto von einer Spiegelung in einer Pf\303\274tze oder Scheibe.",
  "Fotografiere ein Schild mit einem witzigen oder sch\303\266nen Wort.",
  "Mach ein Bild von deinem aktuellen Ausblick aus dem Fenster.",
  "Suche eine T\303\274r in einer besonderen Farbe und mach ein Foto.",
  "Fotografiere heute etwas Rundes, etwas Gelbes oder etwas Kleines.",
  "Mach ein Abendlicht- oder Lampen-Foto f\303\274r eine warme Stimmung.",
  "Knipse eine Wolke, die aussieht wie ein Tier oder eine Figur.",
  "Mach ein Foto von deinen Schuhen auf einem sch\303\266nen Untergrund.",
  "Fotografiere ein Kunstwerk, Graffiti oder Stra\303\237enschild unterwegs.",
  "Mach ein Bild von einem gem\303\274tlichen Platz, den du heute siehst.",
  "Fotografiere Regentropfen, Tau oder Glitzer auf einer Oberfl\303\244che.",
  "Mach ein Foto von deinem heutigen Lieblingssnack oder Essen.",
  "Finde drei gleiche Dinge nebeneinander und fotografiere sie.",
  "Mach ein Foto aus einer tiefen Perspektive, fast vom Boden aus.",
  "Fotografiere einen Baum oder Zweig gegen den hellen Himmel.",
  "Mach ein Schwarz-Wei\303\237-Foto von etwas ganz Allt\303\244glichem.",
  "Knipse etwas Herzf\303\266rmiges, das dir heute zuf\303\244llig begegnet.",
  "Mach ein Foto von deinem Arbeitsplatz mit kleiner Wohlf\303\274hl-Deko.",
  "Fotografiere eine Treppe, Gasse oder Br\303\274cke mit sch\303\266nen Linien.",
  "Mach ein Bild von einem Buch, Notizheft oder Stift, das du magst.",
  "Fotografiere heute ein sch\303\266nes Muster in Holz, Stein oder Stoff.",
  "Mach ein Foto von etwas, wof\303\274r du heute dankbar sein kannst.",
  "Knipse eine lustige Grimasse oder ein ehrliches L\303\244cheln als Selfie.",
  "Fotografiere ein Fahrrad, eine Bank oder eine alte Stra\303\237enlaterne.",
  "Mach ein Bild von warmem Licht durch Vorh\303\244nge oder Bl\303\244tter.",
  "Finde die kleinste Blume in deiner N\303\244he und fotografiere sie.",
  "Mach ein Foto von deiner Lieblings-Tasse in Szene gesetzt.",
  "Fotografiere etwas Blaues und schicke es jemandem ohne Kommentar.",
  "Mach ein Foto von einem Weg, der dich neugierig macht.",
  "Knipse eine sch\303\266ne Schrift oder ein Plakat auf der Stra\303\237e.",
  "Mach ein Foto von deinem Schatten in lustiger Pose.",
  "Fotografiere heute ein St\303\274ck Natur mitten in der Stadt.",
  "Mach ein Bild von deinen H\303\244nden mit einer warmen Tasse.",
  "Fotografiere etwas Altes neben etwas ganz Modernem.",
  "Mach ein Foto von einem ruhigen Moment nur f\303\274r dein Album.",
  "Finde drau\303\237en eine Zahl (Hausnummer, Uhr) und knipse sie kreativ.",
  "Mach ein Foto von etwas Rotem, das dir heute Kraft gibt.",
  "Fotografiere den Sonnenstrahl, der irgendwo reinf\303\244llt.",
  "Mach heute genau ein Foto, das deinen Tag perfekt beschreibt.",
  "Knipse eine Katze am Fenster oder einen Vogel auf dem Dach.",
  "Fotografiere einen Briefkasten, eine Klinke oder ein altes Schloss.",
  "Mach ein Foto von einem Getr\303\244nk mit sch\303\266nem Schaum oder Eis.",
  "Fotografiere drau\303\237en ein Moos-Polster, Stein oder Rinde ganz nah.",
  "Mach ein Bild von deinem Buddy mit Blick ins Gr\303\274ne oder Zimmer.",
  "Fotografiere ein witziges Detail in einem Schaufenster.",
  "Mach ein Foto in der D\303\244mmerung, wenn die ersten Lichter angehen.",
  "Knipse einen gem\303\274tlichen Sessel, Kissen oder eine Decke daheim.",
  "Fotografiere heute eine Br\303\274cke, einen Steg oder ein Gel\303\244nder.",
  "Mach ein Foto von etwas Gr\303\274nem, das frisch gewachsen ist.",
  "Fotografiere eine sch\303\266ne T\303\274rglocke oder ein Namensschild.",
  "Mach heute drei schnelle Fotos in 1 Minute und w\303\244hl das beste.",
  "Knipse eine Kurve, einen Bogen oder eine Spirale im Alltag.",
  "Mach ein Foto vom Mond, einem Stern oder Abendrot am Himmel.",
  "Fotografiere dein aktuelles Lieblingsteil oder Accessoire.",
  "Mach ein Bild von einer sauberen, aufger\303\244umten kleinen Ecke.",
  "Fotografiere ein Blatt im Wind oder am Boden mit sch\303\266nen Details.",
  "Mach ein Foto von einer sch\303\266nen Verpackung, Karte oder Briefmarke.",
  "Knipse eine T\303\274r, durch die du gern einmal schauen w\303\274rdest.",
  "Mach ein Foto von warmen Farben am Abend f\303\274r sp\303\244ter.",
  "Fotografiere heute ein kleines Detail, das fast niemand sieht.",
  "Mach ein Bild von deinem liebsten Ruheort heute.",
  "Knipse heute ein Souvenir des Tages f\303\274r deine eigene Galerie.",
  "Fotografiere ein L\303\244cheln - deins oder etwas, das so aussieht.",
  "Besuche heute eine Stra\303\237e oder Ecke im Viertel, die du nicht kennst.",
  "Hol dir heute deinen Kaffee oder ein Wasser in einem kleinen Laden.",
  "Setz dich auf eine Parkbank in deiner N\303\244he, auf der du nie sitzt.",
  "Schau heute kurz in eine B\303\274cherei, Buchhandlung oder Leseecke.",
  "Besuche einen kleinen Wochenmarkt, B\303\244cker oder Tante-Emma-Laden.",
  "Geh heute zu einem Aussichtspunkt, H\303\274gel oder einer Br\303\274cke nahebei.",
  "Entdecke einen kleinen Innenhof, Durchgang oder Pfad in der N\303\244he.",
  "Geh an einem Brunnen oder Denkmal vorbei und lies die Inschrift.",
  "Besuche heute f\303\274r 5 Minuten einen ruhigen Garten, Park oder Wald.",
  "Probier heute einen Tee, Snack oder ein Geb\303\244ck aus einer neuen Ecke.",
  "Schau in einen offenen B\303\274cherschrank und st\303\266ber zwei Minuten.",
  "Geh heute bewusst zu einem anderen B\303\244cker oder Supermarkt als sonst.",
  "Lauf an einem Spielplatz oder Sportfeld vorbei und sp\303\274r die Energie.",
  "Besuche einen Blumenladen oder schau einfach alle Farben an.",
  "Entdecke heute ein kleines Cafe oder einen Kiosk nur durch Vorbeigehen.",
  "Such dir einen ruhigen Ort drau\303\237en und bleib dort 5 Minuten offline.",
  "Schau dir heute ein altes Rathaus, Kirche oder Fachwerkhaus an.",
  "Geh heute an einem Bahnhof, Hafen oder Kanal vorbei und schau kurz.",
  "Besuche heute einen Schreibwarenladen oder schau sch\303\266ne Karten an.",
  "Nimm auf dem R\303\274ckweg heute mal eine andere Stra\303\237enseite.",
  "Geh heute bis zum Ende einer Sackgasse oder kleinen Gasse.",
  "Entdecke einen besonderen Baum in deiner Umgebung und merk ihn dir.",
  "Besuche ein kleines Museum, eine Galerie oder schau ins Schaufenster.",
  "Geh heute an einem Ort vorbei, an dem du fr\303\274her oft warst.",
  "Finde in deiner N\303\244he den ruhigsten Sitzplatz unter freiem Himmel.",
  "Lauf heute durch eine Passage oder Arkade, auch ohne zu kaufen.",
  "Besuche heute einen Hofladen, Gem\303\274sestand oder Teeladen.",
  "Geh zu einer Haltestelle weiter und entdecke, was dort herum steht.",
  "Schau heute abend in ein beleuchtetes Viertel oder eine Fu\303\237g\303\244ngerzone.",
  "Besuche einen Ort mit Wasser ganz in deiner erreichbaren N\303\244he.",
  "Steig auf eine h\303\266here Treppe oder Terrasse mit Blick \303\274ber D\303\244cher.",
  "Entdecke heute ein kleines Schild oder Stolperstein auf dem Gehweg.",
  "Schau kurz in ein Antiquariat, Second-Hand-Laden oder Flohmarkt.",
  "Geh heute einmal um einen ganzen Park oder Teich herum.",
  "Finde ein neues Lieblingspl\303\244tzchen in maximal 10 Minuten Entfernung.",
  "Besuche heute eine ruhige Bank, Holzh\303\274tte oder einen Pavillon.",
  "Geh bewusst an einem Ort vorbei, wo viel Vogelgezwitscher ist.",
  "Such heute einen Platz mit Abendsonne in deiner unmittelbaren N\303\244he.",
  "Entdecke eine neue Abzweigung bei deinem gewohnten Spazierweg.",
  "Schau heute bei einem B\303\244cker nach einer Leckerei, die du selten isst.",
  "Besuche eine ruhige Ecke auf dem Campus, Hof oder Gemeindegarten.",
  "Geh heute an einer Mauer mit sch\303\266nem Efeu oder Blumen vorbei.",
  "Finde heute einen Briefkasten auf einem anderen Weg als gewohnt.",
  "Schau in ein kleines Kunsthandwerk- oder Keramik-Schaufenster.",
  "Besuche heute kurz einen Ort, der nach frischem Holz oder Brot riecht.",
  "Lauf heute \303\274ber eine Fu\303\237g\303\244ngerbr\303\274cke und schau kurz hinunter.",
  "Entdecke heute ein Geb\303\244ude-Jahr in einer alten Fassade.",
  "Geh heute zu einem Platz mit sch\303\266nen alten B\303\244umen.",
  "Nimm heute den etwas l\303\244ngeren, aber viel gr\303\274neren Weg nach Hause.",
  "Finde eine Ecke, in der man heute fast keinen Autoverkehr h\303\266rt.",
  "Schau dir heute einen kleinen Stadtteilplan oder Wanderweg-Tafel an.",
  "Besuche heute einen Musik- oder Plattenladen oder h\303\266r Stra\303\237enmusik.",
  "Geh heute an einem Ort vorbei, der dich an Urlaub erinnert.",
  "Such in deiner Umgebung nach einer sch\303\266nen alten Haus-T\303\274r.",
  "Geh heute kurz ans Ufer, einen Steg oder ein Gel\303\244nder am Wasser.",
  "Entdecke heute eine kleine Gr\303\274nanlage zwischen den H\303\244usern.",
  "Besuche einen Ort mit viel Platz f\303\274r weiten Blick in den Himmel.",
  "Schau heute an einer Pinnwand im Supermarkt oder Viertel vorbei.",
  "Geh heute an einem Gew\303\244chshaus, Balkon-Dschungel oder Beet vorbei.",
  "Finde einen ruhigen Ort f\303\274r deinen Nachmittagstee oder Wasser.",
  "Geh heute einmal bewusst \303\274ber einen Marktplatz oder Kirchplatz.",
  "Entdecke heute auf deinem Weg mindestens drei neue Details.",
  "Besuche eine kleine Backstube oder ein Eiscafe im Nachbarblock.",
  "Geh heute zu einem Ort, den du dir schon lange ansehen wolltest.",
  "Schau dir heute abend die Lichter eines belebten Platzes kurz an.",
  "Finde heute einen schattigen Pfad oder eine sonnige Mauer.",
  "Besuche heute eine Ecke, die auch bei Regen gem\303\274tlich aussieht.",
  "Geh an einem Kindergarten oder Park vorbei und h\303\266r kurz fr\303\266hliche Stimmen.",
  "Entdecke ein kleines Denkmal, Brunnenfigur oder Sonnenuhr.",
  "Such heute bewusst nach Sch\303\266nem in deinem eigenen Wohngebiet.",
  "Geh heute durch eine ruhige Allee und sp\303\274re die Weite.",
  "Besuche heute einen Platz, an dem du tief durchatmen kannst.",
  "Nimm dir vor, morgen noch einmal an einem sch\303\266nen Ort vorbeizugehen.",
  "Schreib jemandem eine kurze Nachricht, warum du ihn oder sie sch\303\244tzt.",
  "Mach heute einer fremden oder bekannten Person ein ehrliches Kompliment.",
  "Bedanke dich heute besonders herzlich beim Kassierer, Fahrer oder B\303\244cker.",
  "Schenke heute drei Menschen unterwegs ein echtes, warmes L\303\244cheln.",
  "Ruf jemanden an, der sich \303\274ber deine Stimme garantiert freut.",
  "Schicke einem lieben Menschen ein lustiges Foto oder eine Erinnerung.",
  "Halt heute jemandem freundlich die T\303\274r auf und w\303\274nsch einen sch\303\266nen Tag.",
  "Leg jemandem zu Hause oder im B\303\274ro eine nette Mini-Notiz hin.",
  "Frage heute jemanden wirklich aufmerksam: Wie geht es dir eigentlich?",
  "Bring jemandem ohne Anlass einen Kaffee, Tee oder kleinen Snack mit.",
  "Lass heute beim Einkaufen oder im Verkehr jemanden freundlich vor.",
  "Schreib einer Person aus fr\303\274heren Tagen ein kurzes: Hab an dich gedacht!",
  "Lobe heute die Arbeit oder M\303\274he von jemandem in deiner N\303\244he.",
  "H\303\266r heute einem Menschen ganz ohne Unterbrechung 5 Minuten zu.",
  "Teile ein Lied, Video oder Buch, das jemandem heute Kraft geben k\303\266nnte.",
  "Hilf heute jemandem bei einer kleinen Sache, bevor er danach fragt.",
  "Schicke deinen Eltern, Geschwistern oder Freunden eine liebe Sprachnachricht.",
  "Hinterlasse in einem \303\266ffentlichen Buch oder Cafe einen kleinen Gru\303\237zettel.",
  "W\303\274nsche heute dem Nachbarn oder Postboten einen wunderbaren Tag.",
  "Sag einem Menschen ganz direkt danke f\303\274r etwas, das sonst untergeht.",
  "Stell jemandem ein Glas Wasser, Tee oder Obst einfach liebevoll hin.",
  "Schick jemandem heute drei ehrliche Dinge, die du an ihm magst.",
  "Gib heute an einem guten Ort ein kleines freundliches Trinkgeld.",
  "Erinnere jemanden daran, dass er heute schon genug geleistet hat.",
  "Umarme heute jemanden aus deiner Familie oder Freundeskreis etwas l\303\244nger.",
  "Schreib eine nette Bewertung f\303\274r ein kleines Lieblingsgesch\303\244ft.",
  "Nimm heute jemanden gedanklich in Schutz und verbreite keinen Tratsch.",
  "Lass jemandem den besseren Platz, Sitz oder Schattenplatz.",
  "Frag einen Kollegen oder Freund, ob du ihm heute etwas abnehmen kannst.",
  "Schenke einem Kind oder Haustier heute 5 Minuten volle Aufmerksamkeit.",
  "Schicke einer gestressten Person ein beruhigendes Bild oder einen Gru\303\237.",
  "Bedanke dich heute beim Partner oder Mitbewohner f\303\274r eine Kleinigkeit.",
  "Teile heute etwas Leckeres, statt es allein zu essen.",
  "Schreib jemandem: Ich bin froh, dass es dich in meinem Leben gibt!",
  "Gr\303\274\303\237e heute auf der Stra\303\237e auch Menschen, an denen man sonst vorbei geht.",
  "Nimm eine kleine M\303\274ll- oder Verpackungssache drau\303\237en kurz mit zum Eimer.",
  "Empfehle jemandem ein Buch, Film oder Cafe von Herzen weiter.",
  "Mach jemandem ein Foto von ihm selbst in einem sch\303\266nen Moment.",
  "Schicke heute eine Postkarte oder plane einen kleinen Brief f\303\274r jemanden.",
  "Verzeihe heute jemandem eine kleine Ungeschicklichkeit sofort mit L\303\244cheln.",
  "Frag eine \303\244ltere Person in deiner N\303\244he kurz, ob sie Hilfe braucht.",
  "Schreib jemandem heute vor dem Schlafengehen: Schlaf gut und sch\303\266n!",
  "Mach jemandem Mut f\303\274r eine Aufgabe, die ihm gerade schwerf\303\244llt.",
  "Schenke heute beim Spazieren einem Tierfreund ein nettes Wort.",
  "Bring eine Blume, ein sch\303\266nes Blatt oder Stein als Mini-Mitbringsel heim.",
  "Sag heute einmal mehr Bitte und Danke mit ganzem Herzen.",
  "Schick einem Freund ein Meme, bei dem ihr sicher lachen m\303\274sst.",
  "Mach jemandem eine kleine Playlist oder schick 3 passende Songs.",
  "R\303\244um f\303\274r jemanden eine kleine Pflicht weg, damit er sich freut.",
  "Erz\303\244hle jemandem heute ehrlich, was dich an ihm inspiriert.",
  "Lass heute beim Telefonieren dem anderen bewusst den ersten Raum.",
  "Spende heute ein paar Cent oder einen kleinen Betrag f\303\274r etwas Gutes.",
  "Mach heute auf dem Tisch f\303\274r jemanden ein kleines liebevolles Detail.",
  "Schreib einer Person nach einem Treffen noch kurz: War sehr sch\303\266n mit dir!",
  "Schenke heute jedem Missgeschick eines anderen ein sanftes L\303\244cheln.",
  "Teile heute einen guten Tipp oder ein Rezept mit jemandem.",
  "Frag heute nach einem Projekt oder Hobby einer anderen Person nach.",
  "Schreib jemandem eine kurze Motivation f\303\274r den Rest der Woche.",
  "Gib heute jemandem das Gef\303\274hl, wirklich willkommen zu sein.",
  "Stell eine Schale Wasser f\303\274r V\303\266gel oder Insekten drau\303\237en auf.",
  "Mach heute bewusst Platz f\303\274r andere auf dem B\303\274rgersteig mit L\303\244cheln.",
  "Schicke heute zwei Menschen hintereinander jeweils einen warmen Gru\303\237.",
  "Danke heute jemandem f\303\274r seine Geduld oder Freundlichkeit.",
  "Erw\303\244hne eine gute Eigenschaft von jemandem in der Runde positiv.",
  "Schenke heute deiner Oma, Opa, Tante oder Onkel eine kleine Aufmerksamkeit.",
  "Mach heute eine Sache richtig ordentlich, damit sich andere mitfreuen.",
  "Schreib einem Freund ein ehrliches: Wann sehen wir uns mal wieder?",
  "L\303\244chle heute jemanden an, der etwas m\303\274de oder gestresst wirkt.",
  "Teile ein Kompliment \303\274ber jemandes Stil, Lachen oder Idee.",
  "Bereite jemandem heute eine kleine s\303\274\303\237e oder gesunde \303\234berraschung.",
  "Sei heute genau der freundliche Mensch, dem du selbst gern begegnest.",
  "Schicke einem Menschen heute einfach ein Herz ohne gro\303\237en Anlass.",
  "Geh heute freundlich und sanft mit jedem um - inklusive dir selbst.",
  "Trinke heute in aller Ruhe ein gro\303\237es Glas Wasser mehr als gewohnt.",
  "Nimm dir heute 10 Minuten Zeit f\303\274r gar nichts - einfach nur sein.",
  "Schreib abends 3 kleine Dinge auf, die heute gut geklappt haben.",
  "Leg das Handy heute f\303\274r 30 Minuten in ein anderes Zimmer.",
  "H\303\266re ein Lieblingslied ganz bewusst von Anfang bis Ende mit geschlossenen Augen.",
  "Sprich heute mit dir selbst so liebevoll wie mit deinem besten Freund.",
  "Mach heute eine kleine Ecke zu Hause ordentlich, nur f\303\274r dein gutes Gef\303\274hl.",
  "Trink eine Tasse Tee oder Kaffee ganz langsam und ohne nebenbei zu tippen.",
  "Atme 5 Mal tief ein und lass beim Ausatmen eine Sorge einfach gehen.",
  "Sag heute einmal freundlich Nein zu etwas, das dich nur stresst.",
  "Gie\303\237 deine Pflanzen oder streichel ein Tier mit voller Ruhe.",
  "Schreib einen Gedanken auf Papier, damit dein Kopf heute leichter wird.",
  "Mach heute 5 Minuten Augen-Pause weg von jedem Bildschirm.",
  "Genie\303\237e heute dein Essen ganz bewusst ohne Fernseher oder Handy.",
  "Vergib dir selbst eine Kleinigkeit, die heute nicht perfekt lief.",
  "Mach heute abend warmes, ged\303\244mpftes Licht an und komm sanft runter.",
  "L\303\244chle dich heute einmal kurz im Spiegel an und sag: Ich mach das gut.",
  "Zieh dir heute etwas an, worin du dich rundum wohl und weich f\303\274hlst.",
  "Lass heute bewusst eine unwichtige Aufgabe f\303\274r morgen liegen ohne Schuld.",
  "Nimm heute drei tiefe Seufzer und entspann Kiefer und Stirn.",
  "Lies heute 5 Seiten in einem Buch oder Magazin einfach zum Vergn\303\274gen.",
  "H\303\266re heute 5 Minuten lang Naturger\303\244usche oder Regen zum Durchatmen.",
  "Mach eine digitale Mini-Di\303\244t: heute 1 Stunde keine Nachrichten checken.",
  "Denke an eine Person oder Erinnerung, die dir sofort W\303\244rme gibt.",
  "Mach heute etwas nur f\303\274r dich, ohne produktiv sein zu m\303\274ssen.",
  "Z\303\244hl beim Einatmen bis 4 und beim Ausatmen langsam bis 6.",
  "Schau dir heute drei sch\303\266ne Fotos aus deinem eigenen Handy-Album an.",
  "Bereite dir heute eine Mahlzeit oder ein Snack richtig sch\303\266n auf dem Teller zu.",
  "Beende eine kleine 2-Minuten-Sache, die du schon lange vor dir herschiebst.",
  "Schlie\303\237e heute f\303\274r 3 Minuten die Augen und h\303\266r auf deinen Herzschlag.",
  "Nimm heute bewusst wahr, wie gut sich eine warme Dusche oder H\303\244ndewaschen anf\303\274hlt.",
  "Schreibe heute eine einzige Sache auf, auf die du diese Woche stolz bist.",
  "Lass heute die Schultern sinken, immer wenn du deinen Buddy anschaust.",
  "Mach dir heute abend frische Bettw\303\244sche oder sch\303\274ttle die Kissen gut auf.",
  "Schalte heute f\303\274r eine halbe Stunde alle Benachrichtigungen auf stumm.",
  "Sp\303\274re beim n\303\244chsten Schritt ganz bewusst, wie deine F\303\274\303\237e den Boden ber\303\274hren.",
  "Sag dir heute selbst: Ich muss heute nicht alles schaffen.",
  "Zieh heute einmal tief frischen Duft ein: Kaffee, Zitrone, Regen oder Seife.",
  "Mach heute eine kurze Pause, BEVOR du komplett m\303\274de bist.",
  "Schau heute einem Sonnenuntergang oder der D\303\244mmerung f\303\274r 3 Minuten zu.",
  "Ordne heute genau 5 Dateien, Fotos oder einen kleinen Stapel Papier.",
  "Tu heute etwas Kreatives f\303\274r 10 Minuten: kritzeln, malen oder summen.",
  "Nimm dir vor, heute abend 20 Minuten fr\303\274her ins Bett zu gehen.",
  "G\303\266nn dir heute dein Lieblingsgetr\303\244nk in deiner sch\303\266nsten Tasse.",
  "Lass heute die Meinungen anderer einfach mal drau\303\237en vor der T\303\274r.",
  "Denke heute an 3 Dinge an deinem K\303\266rper, f\303\274r die du dankbar bist.",
  "Mach heute einen langsamen Start in den Tag ohne sofortiges Scrollen.",
  "Summ oder sing heute unter der Dusche oder in der K\303\274che ein Lied.",
  "R\303\244um heute Abend den Schreibtisch in 2 Minuten f\303\274r morgen auf.",
  "Mach heute eine Mini-Meditation: einfach 10 ruhige Atemz\303\274ge z\303\244hlen.",
  "Erlaube dir heute, auch mal albern oder vertr\303\244umt zu sein.",
  "Nimm heute eine sch\303\266ne Erinnerung mit in den Schlaf statt Sorgen.",
  "Lass heute Vergleiche mit anderen komplett los - dein Tempo z\303\244hlt.",
  "Sp\303\274re heute beim Lachen bewusst, wie leicht der Bauch sich anf\303\274hlt.",
  "Mach heute einen kleinen Wunschzettel nur mit sch\303\266nen Erlebnissen.",
  "Putz heute kurz deinen Bildschirm oder die Brille f\303\274r klaren Blick.",
  "Atme drau\303\237en tief ein und denk an etwas, das gut werden wird.",
  "Genie\303\237e heute genau einen Moment voll und ganz ohne ihn zu bewerten.",
  "Mach heute 5 Minuten Power-Napping oder einfach Augen ausruhen.",
  "Schreibe einen kurzen Satz \303\274ber das Beste an deinem heutigen Tag.",
  "Streiche dir heute sanft \303\274ber die H\303\244nde und danke ihnen f\303\274r alles.",
  "Lass heute einmal bewusst die Stille im Raum wirken ohne Musik.",
  "Mach heute etwas Langsames mit den H\303\244nden: kochen, falten oder pflanzen.",
  "Sag heute innerlich Danke f\303\274r dein Zuhause und dein gem\303\274tliches Bett.",
  "G\303\266nne deinen Gedanken heute einfach mal Pause wie Wolken am Himmel.",
  "Nimm heute das Wetter genau so an, wie es ist, und mach das Beste draus.",
  "Suche heute nach drei guten Gr\303\274nden, morgen fr\303\266hlich aufzuwachen.",
  "Leg heute vor dem Einschlafen das Handy au\303\237er Reichweite vom Bett.",
  "Sp\303\274re heute bewusst W\303\244rme - von einer Decke, Sonne oder Tasse.",
  "Erinnere dich heute: Kleine Schritte jeden Tag ver\303\244ndern ganze Jahre.",
  "Mach heute deinen Frieden mit einem unperfekten Detail des Tages.",
  "Atme ruhig ein, l\303\244chle dem DeskBuddy zu und sei lieb mit dir.",
  "Danke dir selbst daf\303\274r, dass du heute auf dich geachtet hast.",
};
static const int Q_DAILY_N = sizeof(Q_DAILY) / sizeof(Q_DAILY[0]);

static const char *Q_WEEKLY[] PROGMEM = {
  "Mach diese Woche einen l\303\244ngeren Spaziergang von mindestens 45 Minuten an einem sch\303\266nen Ort.",
  "Fotografiere diese Woche an 5 Tagen je ein kleines sch\303\266nes Moment-Foto.",
  "Besuche ein Cafe, einen Park oder ein Viertel, wo du lange nicht warst.",
  "Ruf diese Woche einen Menschen an, mit dem du schon lange mal sprechen wolltest.",
  "Mach diese Woche einen ganzen Abend lang 2 Stunden komplett bildschirmfrei.",
  "Bereite ein leckeres Essen oder Dessert mit viel Liebe nur f\303\274r dich oder andere zu.",
  "Schreib jemandem diese Woche eine echte Karte oder einen handgeschriebenen Brief.",
  "Mach eine kleine Foto-Safari: suche 5 sch\303\266ne T\303\274ren oder Pflanzen in der N\303\244he.",
  "Sortiere eine Schublade oder Ecke aus und spende/verschenke etwas Gutes.",
  "Schau dir diese Woche bewusst mindestens einen Sonnenaufgang oder Sonnenuntergang an.",
  "Unternimm einen kleinen Ausflug ins Gr\303\274ne: Wald, See, Fluss oder Feldweg.",
  "\303\234berrasche diese Woche jemanden mit einer kleinen, unerwarteten Aufmerksamkeit.",
  "Probier diese Woche ein neues Rezept, einen neuen Tee oder ein neues Obst.",
  "Mach 3 Mal diese Woche 10 Minuten Dehnung oder ruhige Bewegung f\303\274r den R\303\274cken.",
  "Besuche diese Woche eine B\303\274cherei, Museum, Markt oder botanische Ecke.",
  "L\303\266sche 50 alte Screenshot- oder M\303\274llfotos auf dem Handy und speichere 3 Lieblingsbilder.",
  "Verbringe diese Woche bewusst eine Stunde drau\303\237en ganz ohne Kopfh\303\266rer.",
  "Mach jemandem diese Woche ein richtig ausf\303\274hrliches, ehrliches Kompliment.",
  "Leg dir eine neue Wohlf\303\274hl-Playlist mit 10 Songs an, die dir gute Laune machen.",
  "Geh diese Woche an einen Ort am Wasser und bleib dort 15 Minuten sitzen.",
  "Backe oder koche etwas und teile eine Portion mit Nachbarn, Freunden oder Kollegen.",
  "Lies diese Woche ein gutes St\303\274ck in einem Buch, das dich inspiriert.",
  "Mach eine kleine Radtour oder einen Entdecker-Spaziergang durch Nachbarorte.",
  "Ruf deine Familie oder enge Freunde an und frag nur nach ihren sch\303\266nen Erlebnissen.",
  "Gestalte diese Woche eine kleine Ecke zu Hause besonders gem\303\274tlich mit Licht oder Blume.",
  "Mach 5 kreative Handy-Fotos nur zum Thema Schatten, Licht oder Spiegelung.",
  "Probiere diese Woche einmal morgens vor dem Handy 15 Minuten in Ruhe wach zu werden.",
  "Sag diese Woche bei 3 Menschen ganz bewusst Danke f\303\274r etwas Konkretes.",
  "Besuche diese Woche einen kleinen lokalen Laden statt online zu bestellen.",
  "Schreib diese Woche eine kleine Liste mit 10 Dingen, auf die du dich freust.",
  "Mach diese Woche ein Picknick auf einer Bank, Wiese oder dem Wohnzimmerboden.",
  "Schicke 3 verschiedenen Freunden diese Woche ein ehrliches liebes Sprachmemo.",
  "Beobachte diese Woche 15 Minuten lang drau\303\237en Tiere, Wolken oder B\303\244ume.",
  "G\303\266nn dir diese Woche ein richtig langes Bad, Fu\303\237bad oder Wellness-Stunde daheim.",
  "Entdecke diese Woche einen neuen Wander-, Spazier- oder Radweg in deiner Umgebung.",
  "Mach diese Woche ein Erinnerungsfoto mit einem lieben Menschen zusammen.",
  "Verzichte an einem Abend auf Nachrichten und h\303\266re stattdessen Musik oder ein H\303\266rbuch.",
  "Hilf diese Woche jemandem bei etwas Praktischem ohne Gegenleistung zu erwarten.",
  "Kaufe oder pfl\303\274cke dir diese Woche selbst eine Blume oder kleine Gr\303\274npflanze.",
  "Mach diese Woche eine kleine Zeichen-, Bastel-, Foto- oder Schreibstunde.",
  "Geh diese Woche bewusst an einem neuen Ort spazieren und merk dir den Weg.",
  "Bring diese Woche etwas Kaputtes in Ordnung oder pflege deine Schuhe/Sachen.",
  "Nimm dir diese Woche 30 Minuten f\303\274r eine echte kleine Belohnung ganz ohne Eile.",
  "Sammle diese Woche drau\303\237en einen sch\303\266nen Stein, ein Blatt oder eine Kastanie.",
  "Mach diese Woche einen fr\303\274hen Morgenspaziergang, wenn drau\303\237en noch alles ruhig ist.",
  "Erz\303\244hle jemandem diese Woche von einem sch\303\266nen Erlebnis aus deiner Vergangenheit.",
  "Probiere diese Woche eine neue Sport-, Yoga- oder Atem\303\274bung aus.",
  "Schenke diese Woche einer Sache oder einem Buch, das du liebst, eine neue Chance.",
  "Geh diese Woche einmal allein ins Cafe, Eisdiele oder auf eine Bank und genie\303\237e.",
  "Schreib diese Woche jeden zweiten Tag einen einzigen Gl\303\274cks-Moment auf.",
  "R\303\244um diese Woche deinen Rucksack, Tasche oder Schreibtisch komplett auf.",
  "Schlie\303\237e die Woche mit einem Dankbarkeits-Spaziergang und einem L\303\244cheln ab.",
};
static const int Q_WEEKLY_N = sizeof(Q_WEEKLY) / sizeof(Q_WEEKLY[0]);

static const char *Q_MONTHLY[] PROGMEM = {
  "Mach einen langen Spaziergang an der frischen Luft und starte eine kleine Wohlf\303\274hl-Gewohnheit.",
  "Schicke 3 lieben Menschen eine handgeschriebene Karte oder eine richtig herzliche Nachricht.",
  "Geh bewusst mit offenen Augen raus und fotografiere 5 kleine Natur-Highlights deiner Umgebung.",
  "Entdecke in diesem Monat einen ganz neuen Ort oder Ausflugspunkt in deiner n\303\244heren Region.",
  "Verbringe einen ganzen Nachmittag ohne Zeitdruck drau\303\237en in der Natur mit Snack und Ruhe.",
  "Mach eine abendliche Lichter- oder Sonnenuntergangs-Tour und genie\303\237e die Stimmung.",
  "G\303\266nne dir ein echtes Mini-Abenteuer ans Wasser, in den Wald oder auf einen sch\303\266nen Aussichtspunkt.",
  "Lade Freunde oder Familie auf ein einfaches Treffen, einen Kaffee oder ein Picknick ein.",
  "Verbinde einen ruhigen Spaziergang im Gr\303\274nen mit einer Stunde f\303\274r ein gutes Buch oder H\303\266rbuch.",
  "Sammle diesen Monat besondere Farben und Lieblingsmomente auf Fotos und mach es dir daheim gem\303\274tlich.",
  "Tu diesen Monat jemandem ganz \303\274berraschend eine gro\303\237e Freude und schenke echte Aufmerksamkeit.",
  "Blicke dankbar auf deine sch\303\266nsten Erlebnisse der letzten Zeit zur\303\274ck und feiere dich selbst.",
};
static const int Q_MONTHLY_N = sizeof(Q_MONTHLY) / sizeof(Q_MONTHLY[0]);

static const char * const Q_DAILY_EN[] PROGMEM = {
  "Take a relaxed 10-minute walk outside in the fresh air.",
  "Loosen your shoulders and neck gently for 5 calm minutes.",
  "Take the stairs today instead of the elevator once.",
  "Stand by an open window for 3 minutes and breathe deeply.",
  "Walk one extra loop around the block with no set goal.",
  "Take a short stroll and focus only on the sounds around you.",
  "Stretch all the way from fingertips to toes after waking up.",
  "Step outside during your break and soak up some daylight.",
  "Walk for 15 minutes at your favorite pace without your phone.",
  "Do 10 easy squats or gentle stretches between tasks.",
  "Find a bench outside and sit in the sun for a few minutes.",
  "Walk to the store or run one small errand on foot today.",
  "Shake out your arms and legs for 30 seconds after work.",
  "Take a brief evening walk and look up at the sky.",
  "Stand up once every hour today and take a few steps.",
  "Slowly circle your wrists and ankles for 2 calm minutes.",
  "Walk down a street today that you rarely take.",
  "Pause outdoors and feel the breeze or sun on your skin.",
  "Dance around your room to one full favorite song.",
  "Go for a 10-minute walk while listening to a podcast.",
  "Get off one stop early today and walk the rest of the way.",
  "Lean against a wall or railing and stretch your back gently.",
  "Try balancing on each foot for 30 seconds just for fun.",
  "Take 20 slow, mindful steps barefoot across your floor.",
  "Do a quick 3-minute stretch routine before dinner tonight.",
  "Roll your shoulders back 10 times slowly right now.",
  "Walk around the corner and notice every tree along the way.",
  "Swing your arms loosely for 60 seconds to wake up.",
  "Enjoy a relaxed after-dinner walk of at least 10 minutes.",
  "March briskly in place for 1 minute to boost your energy.",
  "Take a short walk today without wearing any headphones.",
  "Step outside at dusk and watch the evening light change.",
  "Open your chest wide and take 5 deep belly breaths.",
  "Walk slowly up and down your hallway for 2 quiet minutes.",
  "Pause for 3 minutes outside to feel the air temperature.",
  "Do 5 gentle neck tilts to each side without rushing.",
  "Pick a sunny sidewalk and stroll down it at an easy pace.",
  "Pace while taking your next phone call instead of sitting.",
  "Stretch your calves on a step for 30 seconds each side.",
  "Walk to a nearby park bench and back with empty hands.",
  "Lie flat on your back for 3 minutes and let everything relax.",
  "Try 10 easy arm circles forward and 10 backward today.",
  "Walk out to the mailbox and add 3 minutes of wandering.",
  "Take a brief brisk walk to clear your head after a task.",
  "Sit tall, drop your shoulders, and unclench your jaw.",
  "Do 8 gentle torso twists while standing comfortably.",
  "Skip one short ride today and enjoy moving on your feet.",
  "Reach high toward the ceiling and exhale with a big sigh.",
  "Follow the quietest lane near your home for 10 minutes.",
  "Stretch your forearms and fingers after typing for a while.",
  "Stand up, face the light, and smile into the room.",
  "Walk to the corner cafe just to enjoy the stroll there.",
  "Do 10 slow heel raises while waiting for water to boil.",
  "Pause halfway down the stairs and enjoy the fresh breeze.",
  "Take a playful walk trying to step lightly and quietly.",
  "Roll out your upper back gently against a doorframe.",
  "Walk past a green hedge or garden and slow your steps.",
  "Stretch your hips with a gentle lunge on each side.",
  "Step out onto your balcony or porch for 5 quiet minutes.",
  "Take 5 minutes to tidy up standing while music plays.",
  "Look toward a point on the horizon for 1 full minute.",
  "Move your body for 4 minutes to any upbeat playlist track.",
  "Walk a figure-eight around your living room for a laugh.",
  "Enjoy a slow cool-down stretch right before heading to bed.",
  "Count 100 easy steps outside while breathing calmly.",
  "Do a quick posture check and sit up comfortably tall.",
  "Take a short walk around the block right after lunch.",
  "Tap your toes and shake out tension from your knees.",
  "Walk outside until you spot something tall against the sky.",
  "Follow a curve of sunlight along the floor for a minute.",
  "Open two windows wide to invite fresh air right through.",
  "Close your eyes while stretching and feel every muscle.",
  "Kick back and elevate your legs for 5 restful minutes.",
  "Take a photo of something that made you smile today.",
  "Capture a pretty light beam or shadow cast on a wall.",
  "Snap a quick picture of your coffee, tea, or favorite drink.",
  "Photograph a plant, flower, or leaf from right up close.",
  "Take a photo of today's sky: blue, cloudy, or colorful.",
  "Spot your favorite color of the day outdoors and shoot it.",
  "Take a cute or funny picture of your Buddy on your desk.",
  "Photograph an interesting old building, gate, or window.",
  "Snap a photo of a pet, bird, squirrel, or tiny bug.",
  "Take a black-and-white photo of something very ordinary.",
  "Capture a reflection inside a puddle, window, or mirror.",
  "Photograph an unusual cloud shape before it drifts away.",
  "Take a photo looking straight up into tree branches.",
  "Snap a picture of your favorite mug in morning light.",
  "Capture a pattern on tiles, bricks, wood, or fabric.",
  "Take a photo of a cozy corner inside your own home.",
  "Photograph a street sign or shop window with cool lettering.",
  "Snap your shoes resting on an interesting ground texture.",
  "Take a picture of your lunch or favorite snack today.",
  "Capture a winding path or empty road leading ahead.",
  "Photograph a tiny detail most people walk right past.",
  "Take a photo of raindrops, dew, or glistening water.",
  "Snap the glow of a warm lamp or candle as dusk falls.",
  "Capture a bicycle leaning somewhere in your neighborhood.",
  "Photograph a clean geometric shape hiding in plain sight.",
  "Take a picture of a book or notebook you enjoy using.",
  "Snap the view from your nearest window right this minute.",
  "Capture your workspace with one small cheerful decoration.",
  "Photograph a staircase or handrail from a cool low angle.",
  "Take a photo of fresh fruit or colorful kitchen items.",
  "Snap a neat line of shadows across the sidewalk today.",
  "Capture a wooden door with a nice handle or knocker.",
  "Photograph a single flower growing near stone or pavement.",
  "Take a quick photo of something soft, fluffy, or warm.",
  "Snap the golden hour sunlight hitting a wall or rooftop.",
  "Capture a tiny sticker, chalk drawing, or street doodle.",
  "Photograph a teacup or glass with pretty sparkles of light.",
  "Take a photo of something round that catches your eye.",
  "Snap something blue and send it to a friend for fun.",
  "Capture a neat row of rooftops, windows, or balconies.",
  "Photograph your favorite pair of socks or cozy sweater.",
  "Take a picture of a sparkling fountain or flowing stream.",
  "Snap a fun silhouette against the bright afternoon sky.",
  "Capture an open notebook ready for fresh ideas today.",
  "Photograph two colors sitting side by side that look great.",
  "Take a photo of a bench waiting peacefully in the shade.",
  "Snap a tiny treasure sitting on your shelf at home.",
  "Capture the first streetlamp glowing after sunset tonight.",
  "Photograph a ray of sunlight landing across your floor.",
  "Take a photo of a winding shadow made by a railing.",
  "Snap a playful picture from your pet's or knee's viewpoint.",
  "Capture a neat stack of books, magazines, or vinyl.",
  "Photograph a peaceful empty hallway or quiet archway.",
  "Take a picture of a neat texture on tree bark or stone.",
  "Snap a warm drink steaming next to a frosted window.",
  "Capture a cheerful yellow object somewhere around you.",
  "Photograph a tiny sprouting leaf or fresh green bud.",
  "Take a photo of your favorite key, pen, or daily tool.",
  "Snap a bridge, wooden dock, or scenic railing nearby.",
  "Capture the sparkle of sunlight bouncing off parked cars.",
  "Photograph a pretty tiled floor or mosaic pattern.",
  "Take a quick photo of a colorful poster or mural.",
  "Snap a picture of your hands holding something lovely.",
  "Capture a tiny insect or busy bee resting on a leaf.",
  "Photograph a doorway that makes you wonder what is inside.",
  "Take a photo of a neat cloud shadow over the street.",
  "Snap a leaf dancing in the wind with crisp details.",
  "Capture your favorite calm view at the end of the day.",
  "Photograph something shiny, metallic, or neatly mirrored.",
  "Take a photo of a door you would love to peek through.",
  "Snap a quirky shop sign or charming handwritten board.",
  "Capture a small souvenir photo for your personal gallery.",
  "Photograph a smile: yours or something shaped like one.",
  "Visit a street or corner in your area you rarely walk.",
  "Grab your coffee or water from a small local shop today.",
  "Sit on a park bench nearby that you have never tried.",
  "Pop briefly into a library, bookshop, or reading nook.",
  "Visit a local bakery, market stall, or neighborhood store.",
  "Walk to a lookout point, hill, or bridge near your home.",
  "Discover a small courtyard, alley, or footpath nearby.",
  "Pass a fountain or monument and read its little plaque.",
  "Spend 5 quiet minutes in a calm garden, park, or woods.",
  "Try a tea, snack, or pastry from a spot new to you.",
  "Walk past a historic wall or ivy-covered fence nearby.",
  "Find the quietest corner inside your favorite local park.",
  "Visit a free little neighborhood library and browse titles.",
  "Check out a nearby square you usually just rush across.",
  "Stroll past a cozy window display you have not noticed.",
  "Explore a small cafe or kiosk just by walking past it.",
  "Take a brief detour through a green walkway or bike path.",
  "Pause near a bus stop you never use and look around.",
  "Walk along the edge of a field, meadow, or wooded trail.",
  "Spot a clock tower or rooftop weathervane near your route.",
  "Look for a mural, mosaic, or little sculpture in town.",
  "Walk across a footbridge and watch the path below you.",
  "Check out the view from the top of a safe public stair.",
  "Find a new shady spot under a big tree for warm days.",
  "Visit a calm spot beside a pond, canal, or small river.",
  "Find the most peaceful outdoor seat near your neighborhood.",
  "Peek into a greenhouse, garden center, or flower shop.",
  "Walk down a pedestrian street taking in all the details.",
  "Discover a side street you have only ever seen on a map.",
  "Visit a cozy shop selling handmade items or stationery.",
  "Walk around an old church or town hall to admire its sides.",
  "Find a sunny wall where it feels nice to stand for 2 mins.",
  "Take a short bus or tram loop just to watch new streets.",
  "Notice the oldest-looking door or gate within 10 minutes.",
  "Follow a paved trail through a green strip in your town.",
  "Find a new favorite mini-spot within a 10-minute walk.",
  "Pause by a playground or lawn to enjoy the open space.",
  "Explore a quiet shopping arcade or covered walkway nearby.",
  "Walk along a row of trees you usually only drive past.",
  "Spot three different kinds of streetlamps on one walk.",
  "Visit a fruit stand or farmers stall just to look around.",
  "Stroll to the nearest corner with a wide view of the sky.",
  "Walk past a music school, studio, or gallery window.",
  "Pass a small workshop or bakery smelling of fresh bread.",
  "Visit a cozy spot that smells like wood, rain, or coffee.",
  "Take a mini detour through a calm residential lane.",
  "Find a spot where you can hear running water for a minute.",
  "Stand at a quiet rail crossing or harbor edge briefly.",
  "Look up at a balcony filled with pretty potted plants.",
  "Walk past a community garden and admire what is growing.",
  "Check out a local bulletin board for fun neighborhood news.",
  "Stroll along the outer rim of a park instead of the middle.",
  "Step onto a safe pier, bank, or bridge railing by water.",
  "Walk down a quiet lane lit by warm evening lanterns.",
  "Spot a friendly neighborhood cat lounging near a porch.",
  "Pause in an open plaza to take in all four directions.",
  "Find a neat brick archway or vine-draped garden gate.",
  "Explore a new corner of the store you visit every week.",
  "Walk past a local bookstore window and note one title.",
  "Take a quiet path behind familiar buildings to switch view.",
  "Look closely at an old plaque, carving, or cornerstone.",
  "Visit the nearest hilltop or elevated bridge at sunset.",
  "Stand briefly by a lively square and watch the city lights.",
  "Find a cozy sheltered bench out of the wind for a pause.",
  "Walk past an art display case or poster wall nearby.",
  "Check out a calm courtyard garden tucked off a busy road.",
  "Walk past a bakery right when warm pastries are cooling.",
  "Search deliberately for beauty right in your own block.",
  "Stroll down a tree-lined avenue and enjoy the open feel.",
  "Visit one calm place where you can take a deep slow breath.",
  "Pick one lovely spot today to revisit again very soon.",
  "Find a quiet staircase leading up to a nice open view.",
  "Notice one charming window box or doorstep on your walk.",
  "Text someone a quick note on why you appreciate them.",
  "Give one honest compliment to a friend or stranger today.",
  "Thank the cashier, driver, or baker with extra warmth.",
  "Share three genuine warm smiles with people you pass.",
  "Call someone who will definitely smile to hear your voice.",
  "Send a funny photo or fond memory to a loved one today.",
  "Hold a door open kindly and wish them a great day.",
  "Leave a sweet mini note for someone at home or work.",
  "Text someone from years ago: Hey, just thought of you!",
  "Ask a friend honestly how they are doing and listen well.",
  "Let one car or pedestrian go ahead of you with a smile.",
  "Bring someone a small snack, tea, or surprise coffee.",
  "Recommend your favorite song, movie, or book to a friend.",
  "Thank a coworker or teammate for something specific today.",
  "Give a hearty high-five or long warm hug if someone wants.",
  "Leave a kind positive comment under a small creator's post.",
  "Offer help with a tiny chore before anyone has to ask.",
  "Send a short cheerful voice memo to a close friend.",
  "Tell someone three honest things you really like about them.",
  "Send a quick thank-you text to a person who helped you.",
  "Share a good laugh or silly meme to brighten a friend's day.",
  "Greet a neighbor warmly by name when you see them today.",
  "Leave a generous friendly tip or warm note next time out.",
  "Tell someone they look great or have awesome energy today.",
  "Cheer up a friend who has been stressed with kind words.",
  "Send a photo of a pretty flower or sky to someone dear.",
  "Listen without interrupting while a friend shares news.",
  "Invite someone for a quick coffee chat or casual walk.",
  "Thank your partner or roommate for one small daily thing.",
  "Write a kind sticky note and hide it on someone's mug.",
  "Celebrate a friend's small win like it is huge today.",
  "Wish a stranger waiting in line a wonderful afternoon.",
  "Pass along a book or item you think a friend would love.",
  "Send a quick proud-of-you message to someone working hard.",
  "Share a favorite recipe or snack idea with a buddy.",
  "Give a polite wave to a bus driver or delivery person.",
  "Return a shopping cart neatly for the next person's ease.",
  "Leave a positive 5-star review for a local shop you love.",
  "Text your family a simple good morning or sleep well.",
  "Check in gently on someone who has been quiet lately.",
  "Ask someone about their favorite memory from last year.",
  "Compliment a colleague's idea or neat work directly.",
  "Share a comforting cup of tea with someone close today.",
  "Send a tiny heart emoji to a loved one with zero reason.",
  "Offer your seat gladly to someone who could use a rest.",
  "Praise a kid's or pet's cute moment to brighten their day.",
  "Recall a funny shared story and send it to that friend.",
  "Pick up one stray piece of litter and toss it properly.",
  "Donate a small coin or tiny amount to a good cause today.",
  "Water a drooping plant or tidy a shared table quietly.",
  "Tell a friend why they make your life a bit brighter.",
  "Send a cheerful GIF to kick off someone's morning smile.",
  "Be extra patient with someone who seems rushed today.",
  "Give a warm thank-you to someone behind the scenes.",
  "Ask a loved one what made them smile earlier today.",
  "Drop a kind postcard or handwritten line in the mail.",
  "Share your umbrella, charger, or spare pen if needed.",
  "Text a funny throwback photo to an old school friend.",
  "Send two people in a row a warm, caring greeting today.",
  "Thank someone simply for always being easy to talk to.",
  "Leave the shared kitchen or desk cleaner than you found it.",
  "Say hello clearly and warmly to the next person you meet.",
  "Tell a friend you are genuinely glad they are in your life.",
  "Write down one good thing about someone and tell them.",
  "Share a tasty homemade treat or piece of fruit nearby.",
  "Give someone extra room and grace on a crowded sidewalk.",
  "Wish a friend good luck ahead of an upcoming busy day.",
  "Reply kindly to a message you have been putting off.",
  "Send a little heart to someone dear with no big occasion.",
  "Treat every person you meet gently, including yourself.",
  "Say thank you out loud for a small kindness you notice.",
  "Leave a bright doodle on a notepad for someone to spot.",
  "End the day by sending one sweet goodnight message.",
  "Drink one big extra glass of calm water right now.",
  "Take 10 quiet minutes doing nothing at all, just being.",
  "Write down 3 small things that went really well today.",
  "Put your phone in another room for 30 peaceful minutes.",
  "Listen to a favorite song eyes closed from start to end.",
  "Speak to yourself today as kindly as to your best friend.",
  "Tidy up one tiny corner at home just for calm feelings.",
  "Sip a cup of tea or coffee slowly with zero multitasking.",
  "Take 5 deep breaths and let one worry go on each exhale.",
  "Say a polite no today to one thing that only adds stress.",
  "Close every unneeded browser tab for instant mental calm.",
  "Light a cozy candle or turn on a warm lamp this evening.",
  "Write down one small thing you are proud of yourself for.",
  "Wash your face with cool water to reset and refresh.",
  "Open the window briefly and listen to just 1 quiet minute.",
  "Sit softly with no screens while eating one meal today.",
  "Pick your comfiest shirt or cozy socks just because.",
  "Write a single kind sentence to your future self tomorrow.",
  "Leave one unimportant chore for tomorrow without guilt.",
  "Read 5 relaxing pages from a book you truly enjoy.",
  "Do a quick brain dump of racing thoughts onto paper.",
  "Put your favorite scent, lotion, or lip balm on mindfully.",
  "Pause for 30 seconds to thank your body for carrying you.",
  "Lower notification volume for an hour of quiet focus.",
  "Take a warm shower paying attention to the cozy steam.",
  "Enjoy one sweet treat slowly without any rush or guilt.",
  "Draw a silly little doodle or mandala for 3 calm minutes.",
  "Spend 5 minutes watching clouds or rain drift calmly by.",
  "Finish one tiny 2-minute task you kept putting off.",
  "Mute one noisy chat group for a day of breathing room.",
  "Make your bed neatly or fluff your pillows for comfort.",
  "Rest your tired eyes looking away from screens for 3 mins.",
  "Name 5 things you can see and 3 things you can hear now.",
  "Smile softly to yourself in the mirror just once today.",
  "Drink a warm cup of herbal tea before getting sleepy.",
  "Organize your desktop icons or clear 10 old screenshots.",
  "Take a short break BEFORE you feel completely exhausted.",
  "Listen to gentle rain or fireplace sounds for 5 minutes.",
  "Check in gently: am I hungry, thirsty, or just tired?",
  "Wrap yourself in a blanket for 5 cozy quiet minutes.",
  "Let go of one tiny perfectionist rule just for today.",
  "Say aloud: Today is good enough, and I am doing fine.",
  "Flip through 5 happy photos in your camera roll tonight.",
  "Refill your water bottle so your future self has water.",
  "Dim bright overhead lights an hour before going to sleep.",
  "Give your hands a gentle 1-minute lotion massage now.",
  "Write down 3 cozy ideas you look forward to this month.",
  "Sit quietly for 2 minutes counting slow breaths to ten.",
  "Tidy your desk for 2 quick minutes to greet tomorrow fresh.",
  "Play a gentle childhood favorite song and soak in nostalgia.",
  "Forgive yourself softly for one tiny mistake you made.",
  "Put your phone out of bed reach before turning off lights.",
  "Journal three random words that describe your mood now.",
  "Take a slow mindful sniff of fresh coffee, herbs, or soap.",
  "Skip checking the news once today to protect your peace.",
  "Lay your palms flat on your lap and feel their warmth.",
  "Do one small task completely offline using pen and paper.",
  "Enjoy a calm 5-minute power nap or simply rest your eyes.",
  "Pick your very next step and drop the other ten for now.",
  "Notice one comfortable texture touching your skin right now.",
  "Write a tiny gratitude list of just three ordinary joys.",
  "Swap harsh thoughts for softer curiosity for one hour.",
  "Set a gentle bedtime alarm so you wind down calmly.",
  "Enjoy 3 slow breaths right after finishing work today.",
  "Clear your pockets, bag, or backpack of tiny loose scraps.",
  "Drink a sip of water and drop your shoulders away from ears.",
  "Read something uplifting or heartwarming before you sleep.",
  "Celebrate making it through the day with one quiet nod.",
  "Feel the gentle warmth of a blanket, sunbeam, or warm cup.",
  "Allow yourself to move a bit slower than usual for 10 mins.",
  "Pause right now and take the deepest relaxed breath today.",
  "Think of one cozy ritual that always makes you feel safe.",
  "End the evening reminding yourself that rest is productive.",
};

static const char * const Q_WEEKLY_EN[] PROGMEM = {
  "Visit a neighborhood park or forest you have not been to in a long time.",
  "Call a friend or family member you have not spoken to in weeks.",
  "Cook or bake something completely new and enjoy it peacefully.",
  "Spend a whole hour without your phone: walk, read, or just daydream.",
  "Write a genuine handwritten postcard or thank-you letter to someone.",
  "Go on a tiny photo walk and collect 5 bright moments of the week.",
  "Meet a dear friend for a relaxed coffee, tea, or easy evening walk.",
  "Try a new cafe, bakery, or local spot somewhere near your town.",
  "Tidy up one small drawer or corner and donate what you do not need.",
  "Watch one sunrise or sunset this week completely without rushing.",
  "Make a little surprise treat for someone you care deeply about.",
  "Learn one fun small skill, recipe, or interesting fact just for joy.",
  "Visit a museum, bookstore, exhibition, or cozy library for an hour.",
  "Create a fresh music playlist filled with songs that lift your mood.",
  "Write down 3 personal highlights at the end of your week.",
  "Spend an entire afternoon without any plans, just go with the flow.",
  "Take a short bus or train ride to explore a nearby village or district.",
  "Surprise a friend or neighbor with a small flower or sweet gesture.",
  "Do one hour of pure movement that feels genuinely fun to your body.",
  "Plan a cozy movie, board game, or reading night with zero guilt.",
  "Leave 3 honest positive notes or reviews for small places you love.",
  "Sit down for a calm breakfast offline with your favorite drink.",
  "Sort through favorite photos from the last month and keep the best.",
  "Visit a spot by water (lake, river, stream, or fountain) and unwind.",
  "Go to bed 45 minutes earlier on one evening to truly recharge.",
  "Check in on a loved one and ask how you could lighten their week.",
  "Pick up a small bundle of litter during a calm walk outdoors.",
  "Watch a movie or documentary from a genre you rarely ever choose.",
  "Write a short encouraging letter to yourself for a future hard day.",
  "Take a calm evening walk specifically to admire city lights or stars.",
  "Try a quiet creative hobby for 30 minutes: sketch, fold, or craft.",
  "Send 3 different friends a warm honest voice note this week.",
  "Observe animals, clouds, or swaying trees outside for 15 calm mins.",
  "Treat yourself to a long bath, foot soak, or cozy home spa hour.",
  "Explore a new walking, hiking, or cycling path in your local area.",
  "Take a happy keepsake photo together with someone you truly love.",
  "Skip the news for one evening and enjoy music or an audiobook.",
  "Help someone with something practical expecting nothing in return.",
  "Buy or pick yourself a single fresh flower or little green plant.",
  "Take a playful 45-minute art, photo, craft, or writing session.",
  "Stroll somewhere brand new and try remembering the path back home.",
  "Fix one broken little thing or give your favorite shoes good care.",
  "Take 30 unhurried minutes for a genuine small reward for yourself.",
  "Find and admire a cool rock, leaf, or shell during a walk outside.",
  "Take an early morning walk while the streets are still peaceful.",
  "Share a happy memory from your past with someone close this week.",
  "Try a brand new stretching, yoga, or calm breathing session.",
  "Revisit a beloved book, album, or hobby you have missed lately.",
  "Visit a cafe, ice cream shop, or sunny bench solo and just enjoy.",
  "Jot down one tiny happy moment every second day throughout the week.",
  "Empty and neatly reorganize your backpack, purse, or desk space.",
  "Wrap up the week with a grateful walk and a relaxed gentle smile.",
};

static const char * const Q_MONTHLY_EN[] PROGMEM = {
  "Take a long fresh-air walk and start one gentle new feel-good habit.",
  "Send 3 loved ones a handwritten card or a truly heartfelt message.",
  "Step out with open eyes and photograph 5 little nature highlights.",
  "Discover one brand new place or scenic spot in your wider region.",
  "Spend a whole unhurried afternoon outdoors with a snack and calm.",
  "Go on an evening lights or sunset walk and soak in the atmosphere.",
  "Treat yourself to a mini adventure by water, woods, or a lookout.",
  "Invite friends or family for a simple hangout, coffee, or picnic.",
  "Pair a peaceful green walk with an hour for a good book or audio.",
  "Capture special colors and favorite moments on camera all month.",
  "Surprise someone close with a generous gesture and real attention.",
  "Look back gratefully on your best recent moments and celebrate you.",
};

static inline const char *tr(const char *de, const char *en) {
  return (lang == 1) ? en : de;
}
static bool hasValidTime() {
  return time(nullptr) > 1700000000L;
}

static bool getLocalTm(struct tm &ti) {
  time_t nowSec = time(nullptr);
  if (nowSec <= 1700000000L) return false;
  localtime_r(&nowSec, &ti);
  return true;
}
static int32_t todayDateKey() {
  struct tm ti;
  if (!getLocalTm(ti)) return 0;
  return (int32_t)(ti.tm_year + 1900) * 10000 + (int32_t)(ti.tm_mon + 1) * 100 + (int32_t)ti.tm_mday;
}
static int32_t weekPeriodKey() {
  if (!hasValidTime()) return 0;
  time_t nowSec = time(nullptr);
  struct tm ti;
  localtime_r(&nowSec, &ti);
  int wdayMon = (ti.tm_wday + 6) % 7;
  time_t monSec = nowSec - (time_t)wdayMon * 86400;
  struct tm mTm;
  localtime_r(&monSec, &mTm);
  return (int32_t)(mTm.tm_year + 1900) * 10000 + (int32_t)(mTm.tm_mon + 1) * 100 + (int32_t)mTm.tm_mday;
}
static int32_t monthPeriodKey() {
  struct tm ti;
  if (!getLocalTm(ti)) return 0;
  return (int32_t)(ti.tm_year + 1900) * 100 + (int32_t)(ti.tm_mon + 1);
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
static Rgb pastelRainbowRgb(uint32_t ms) {
  float h = fmodf(ms * 0.00018f, 1.0f) * 6.0f;
  int sect = (int)h % 6;
  float f = h - (int)h;
  float q = 1.0f - f;
  float r = 1.0f, g = 1.0f, b = 1.0f;
  switch (sect) {
    case 0: r = 1.0f; g = f;    b = 0.0f; break;
    case 1: r = q;    g = 1.0f; b = 0.0f; break;
    case 2: r = 0.0f; g = 1.0f; b = f;    break;
    case 3: r = 0.0f; g = q;    b = 1.0f; break;
    case 4: r = f;    g = 0.0f; b = 1.0f; break;
    default: r = 1.0f; g = 0.0f; b = q;   break;
  }
  return {(uint8_t)(115 + r * 140), (uint8_t)(115 + g * 140), (uint8_t)(115 + b * 140)};
}
static int questLevel() {
  int lvl = 1;
  for (int i = 1; i < LVL_N; i++) {
    if (qXp >= LVL_XP[i]) lvl = i + 1;
  }
  return lvl;
}
static bool isAccUnlocked(uint8_t a) {
  if (a >= ACC_N) return false;
  return questLevel() >= ACC_REQ_LVL[a];
}
static bool isSpecColUnlocked(uint8_t c) {
  if (c < SPEC_COL_BASE || c >= SPEC_COL_BASE + SPEC_COL_N) return false;
  return questLevel() >= SPEC_COL_REQ[c - SPEC_COL_BASE];
}
static Rgb eyeRgb() {
  if (colIdx == PAL_N) {
    return {(uint8_t)((customCol >> 16) & 255), (uint8_t)((customCol >> 8) & 255), (uint8_t)(customCol & 255)};
  }
  if (colIdx == SPEC_COL_BASE && isSpecColUnlocked(colIdx)) {
    float s = 0.5f + 0.5f * sinf(millis() * 0.0032f);
    return {255, (uint8_t)(195 + s * 40), (uint8_t)(55 + s * 65)};
  }
  if (colIdx == SPEC_COL_BASE + 1 && isSpecColUnlocked(colIdx)) {
    float s = 0.5f + 0.5f * sinf(millis() * 0.0015f);
    return {(uint8_t)(50 + s * 115), (uint8_t)(240 - s * 115), (uint8_t)(185 + s * 70)};
  }
  if (colIdx == SPEC_COL_BASE + 2 && isSpecColUnlocked(colIdx)) {
    return pastelRainbowRgb(millis());
  }
  if (colIdx >= PAL_N) return PALETTE[0];
  return PALETTE[colIdx];
}

static uint16_t eyeColor() {
  Rgb c = eyeRgb();
  return gfx->color565(c.r, c.g, c.b);
}
static uint16_t eyeShade(float darkMul, float whiteMix) {  // 3D-Abstufung fuer plastische Augen
  Rgb c = eyeRgb();
  float lum = (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
  float r = c.r * darkMul;
  float g = c.g * darkMul;
  float b = c.b * darkMul;
  if (lum > 0.85f && darkMul < 0.99f) {  // Weiss erhaelt kuehlen Rand-Schatten fuer echte 3D-Tiefe
    r *= 0.92f;
    g *= 0.96f;
    b = min(255.0f, b * 1.04f);
  }
  if (whiteMix > 0.0f) {
    r = r + (255.0f - r) * whiteMix;
    g = g + (255.0f - g) * whiteMix;
    b = b + (255.0f - b) * whiteMix;
  }
  return gfx->color565((uint8_t)constrain((int)roundf(r), 0, 255),
                       (uint8_t)constrain((int)roundf(g), 0, 255),
                       (uint8_t)constrain((int)roundf(b), 0, 255));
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
// 5x7 Bitmaps fuer deutsche Umlaute & Eszett (passend zur eingebauten Arduino_GFX Schrift)
static const uint8_t UMLAUT_5X7[7][5] PROGMEM = {
  {0x20, 0x55, 0x54, 0x55, 0x78},  // 0: ae (0xC3 0xA4)
  {0x38, 0x45, 0x44, 0x45, 0x38},  // 1: oe (0xC3 0xB6)
  {0x3C, 0x41, 0x40, 0x21, 0x7C},  // 2: ue (0xC3 0xBC)
  {0x70, 0x29, 0x24, 0x29, 0x70},  // 3: Ae (0xC3 0x84)
  {0x38, 0x45, 0x44, 0x45, 0x38},  // 4: Oe (0xC3 0x96)
  {0x3C, 0x41, 0x40, 0x41, 0x3C},  // 5: Ue (0xC3 0x9C)
  {0x7E, 0x01, 0x49, 0x4D, 0x32},  // 6: ss (0xC3 0x9F)
};

static int umlautGlyphIdx(uint8_t b2) {
  switch (b2) {
    case 0xA4: return 0;
    case 0xB6: return 1;
    case 0xBC: return 2;
    case 0x84: return 3;
    case 0x96: return 4;
    case 0x9C: return 5;
    case 0x9F: return 6;
    default: return -1;
  }
}

static int textVisualLen(const char *s) {
  if (!s) return 0;
  int len = 0;
  const uint8_t *p = (const uint8_t *)s;
  while (*p) {
    if (p[0] == 0xC3 && p[1] != 0 && umlautGlyphIdx(p[1]) >= 0) {
      p += 2;
    } else if ((p[0] & 0xC0) == 0x80) {
      p++;
      continue;
    } else {
      p++;
    }
    len++;
  }
  return len;
}

static void drawUmlautGlyph(int x, int y, uint8_t gi, int sz, uint16_t col) {
  if (gi >= 7) return;
  for (int cx = 0; cx < 5; cx++) {
    uint8_t bits = pgm_read_byte(&UMLAUT_5X7[gi][cx]);
    for (int cy = 0; cy < 7; cy++) {
      if ((bits >> cy) & 1) {
        gfx->fillRect(x + cx * sz, y + cy * sz, sz, sz, col);
      }
    }
  }
}

static void drawTextDE(int x, int y, const char *s, int sz, uint16_t col) {
  if (!s) return;
  int curX = x;
  const uint8_t *p = (const uint8_t *)s;
  gfx->setTextSize(sz);
  gfx->setTextColor(col);
  while (*p) {
    if (p[0] == 0xC3 && p[1] != 0) {
      int gi = umlautGlyphIdx(p[1]);
      if (gi >= 0) {
        drawUmlautGlyph(curX, y, (uint8_t)gi, sz, col);
        curX += 6 * sz;
        p += 2;
        continue;
      }
    }
    gfx->setCursor(curX, y);
    gfx->write(*p);
    curX += 6 * sz;
    p++;
  }
}

static void drawCentered(const char *s, int size, int y, uint16_t col) {
  int w = textVisualLen(s) * 6 * size;
  drawTextDE(CX - w / 2, y, s, size, col);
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
  int tw = textVisualLen(label) * 6 * txtSize;
  int th = 8 * txtSize;
  drawTextDE(x + (w - tw) / 2, y + (h - th) / 2, label, txtSize, txtCol);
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


// ---------------------------------------------------- GoQuest-Style Quests (3 Tag / 1 Woche / 1 Monat) & 12 Erfolge
static uint8_t nextUnlockedColor(uint8_t curCol) {
  for (int step = 1; step <= SPEC_COL_BASE + SPEC_COL_N; step++) {
    uint8_t cand = (curCol + step) % (SPEC_COL_BASE + SPEC_COL_N);
    if (cand < PAL_N || isSpecColUnlocked(cand)) return cand;
  }
  return 0;
}

static uint8_t nextUnlockedAcc(uint8_t curAcc) {
  for (int step = 1; step <= ACC_N; step++) {
    uint8_t cand = (curAcc + step) % ACC_N;
    if (isAccUnlocked(cand)) return cand;
  }
  return 0;
}

static const char *colLabel() {
  static const char *PAL_NAMES[PAL_N] = {"Cyan", "Violett", "Gr\303\274n", "Orange", "Pink", "Gelb", "Rot", "Wei\303\237"};
  static const char *PAL_NAMES_EN[PAL_N] = {"Cyan", "Violet", "Green", "Orange", "Pink", "Yellow", "Red", "White"};
  if (colIdx < PAL_N) return tr(PAL_NAMES[colIdx], PAL_NAMES_EN[colIdx]);
  if (colIdx == PAL_N) return tr("Eigene", "Custom");
  int si = colIdx - SPEC_COL_BASE;
  if (si >= 0 && si < SPEC_COL_N) return tr(SPEC_COL_NAMES[si], SPEC_COL_NAMES_EN[si]);
  return "Cyan";
}

static void loadQuestState() {
  qXp = prefs.getUInt("qxp", 0);
  qDoneD = prefs.getUShort("qdd", 0);
  qDoneW = prefs.getUShort("qdw", 0);
  qDoneM = prefs.getUShort("qdm", 0);
  qStreak = prefs.getUShort("qstr", 0);
  qPerfDays = prefs.getUShort("qpd", 0);
  qAchMask = prefs.getUShort("qach", 0);
  qBadges = prefs.getUChar("qbdg", 0);
  if (qAchMask == 0 && qBadges != 0) qAchMask = qBadges;  // Migration alter Abzeichen
  qDoneMaskD = prefs.getUChar("qdm3", 0) & 0x07;
  qLastD = prefs.getInt("qld", 0);
  qLastW = prefs.getInt("qlw", 0);
  qLastM = prefs.getInt("qlm", 0);
  qOffD = prefs.getUShort("qod", 0) % Q_DAILY_N;
  qOffW = prefs.getUShort("qow", 0) % Q_WEEKLY_N;
  qOffM = prefs.getUShort("qom", 0) % Q_MONTHLY_N;
  for (int i = 0; i < 3; i++) {
    char key[8];
    snprintf(key, sizeof(key), "qsd%d", i);
    qSkipD[i] = prefs.getUShort(key, 0) % Q_DAILY_N;
  }
  qSkipW = prefs.getUShort("qsw", 0) % Q_WEEKLY_N;
  qSkipM = prefs.getUShort("qsm", 0) % Q_MONTHLY_N;
  accIdx = prefs.getUChar("acc", 0);
  if (!isAccUnlocked(accIdx)) accIdx = 0;
}

static void saveQuestState() {
  qBadges = (uint8_t)(qAchMask & 0x3F);
  prefs.putUInt("qxp", qXp);
  prefs.putUShort("qdd", qDoneD);
  prefs.putUShort("qdw", qDoneW);
  prefs.putUShort("qdm", qDoneM);
  prefs.putUShort("qstr", qStreak);
  prefs.putUShort("qpd", qPerfDays);
  prefs.putUShort("qach", qAchMask);
  prefs.putUChar("qbdg", qBadges);
  prefs.putUChar("qdm3", qDoneMaskD);
  prefs.putInt("qld", qLastD);
  prefs.putInt("qlw", qLastW);
  prefs.putInt("qlm", qLastM);
  prefs.putUShort("qod", qOffD);
  prefs.putUShort("qow", qOffW);
  prefs.putUShort("qom", qOffM);
}

static int32_t currentPeriodKey(uint8_t kind) {
  if (hasValidTime()) {
    if (kind == 0) return todayDateKey();
    if (kind == 1) return weekPeriodKey();
    return monthPeriodKey();
  }
  if (kind == 0) return -(int32_t)(qOffD + 1);
  if (kind == 1) return -(int32_t)(qOffW + 1);
  return -(int32_t)(qOffM + 1);
}

static bool isDailySlotDone(uint8_t slot) {
  if (slot > 2) return false;
  if (qLastD != currentPeriodKey(0)) return false;
  return (qDoneMaskD & (1 << slot)) != 0;
}

static uint8_t dailyDoneCount() {
  if (qLastD != currentPeriodKey(0)) return 0;
  uint8_t c = 0;
  for (uint8_t i = 0; i < 3; i++) if (qDoneMaskD & (1 << i)) c++;
  return c;
}

static bool isQuestSlotDone(uint8_t kind, uint8_t slot) {
  if (kind == 0) return isDailySlotDone(slot);
  if (kind == 1) return qLastW == currentPeriodKey(1);
  return qLastM == currentPeriodKey(2);
}

static bool isQuestDone(uint8_t kind) {
  if (kind == 0) return dailyDoneCount() == 3;
  return isQuestSlotDone(kind, 0);
}

static int questXpValue(uint8_t kind) {
  if (kind == 0) return 100;
  if (kind == 1) return 300;
  return 500;
}

static uint32_t gcdU32(uint32_t a, uint32_t b) {
  while (b) { uint32_t t = a % b; a = b; b = t; }
  return a;
}

static uint32_t mixU32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7FEB352Du;
  x ^= x >> 15;
  x *= 0x846CA68Bu;
  x ^= x >> 16;
  return x;
}

static uint32_t questDeviceSeed() {
  static uint32_t cached = 0;
  if (cached == 0) {
    uint64_t mac = ESP.getEfuseMac();
    cached = mixU32((uint32_t)(mac ^ (mac >> 32)) ^ 0xA5A55A5Au);
    if (cached == 0) cached = 0x13579BDFu;
  }
  return cached;
}

static uint32_t permPick(uint32_t seq, uint32_t n, uint32_t seed, uint32_t salt) {
  if (n <= 1) return 0;
  uint32_t s1 = mixU32(seed ^ salt);
  uint32_t s2 = mixU32(s1 ^ 0x9E3779B9u);
  uint32_t off = s1 % n;
  uint32_t stride = (s2 % (n - 1)) + 1;
  while (gcdU32(stride, n) != 1) {
    stride++;
    if (stride >= n) stride = 1;
  }
  return (off + (seq % n) * stride) % n;
}

static uint32_t localDaySerial(const struct tm &ti) {
  int y = ti.tm_year + 1900;
  int m = ti.tm_mon + 1;
  int d = ti.tm_mday;
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int32_t days = era * 146097 + doe - 719468;
  return (days > 0) ? (uint32_t)days : 0u;
}

static const char *currentQuestTextSlot(uint8_t kind, uint8_t slot) {
  if (slot > 2) slot = 0;
  uint32_t seed = questDeviceSeed();
  if (hasValidTime()) {
    struct tm ti;
    getLocalTm(ti);
    uint32_t dayNum = localDaySerial(ti);
    if (kind == 0) {
      uint32_t gBase = dayNum * 3u + (uint32_t)slot;
      uint32_t cat = permPick(gBase % 5u, 5u, seed, 0x11u);
      uint32_t inCat = permPick((gBase / 5u) + (uint32_t)qSkipD[slot], 73u, seed, 0x100u + cat);
      uint32_t qi = cat * 73u + inCat;
      return tr(Q_DAILY[qi], Q_DAILY_EN[qi]);
    }
    if (kind == 1) {
      uint32_t weekSeq = (dayNum + 3u) / 7u + (uint32_t)qSkipW;
      uint32_t qi = permPick(weekSeq, Q_WEEKLY_N, seed, 0x200u);
      return tr(Q_WEEKLY[qi], Q_WEEKLY_EN[qi]);
    }
    uint32_t monthSeq = (uint32_t)((ti.tm_year + 1900) * 12 + ti.tm_mon) + (uint32_t)qSkipM;
    uint32_t qi = permPick(monthSeq, Q_MONTHLY_N, seed, 0x300u);
    return tr(Q_MONTHLY[qi], Q_MONTHLY_EN[qi]);
  }
  if (kind == 0) {
    uint32_t gBase = (uint32_t)qOffD * 3u + (uint32_t)slot;
    uint32_t cat = permPick(gBase % 5u, 5u, seed, 0x11u);
    uint32_t inCat = permPick((gBase / 5u) + (uint32_t)qSkipD[slot], 73u, seed, 0x100u + cat);
    uint32_t qi = cat * 73u + inCat;
    return tr(Q_DAILY[qi], Q_DAILY_EN[qi]);
  }
  if (kind == 1) {
    uint32_t seq = (uint32_t)qOffW + (uint32_t)qSkipW;
    uint32_t qi = permPick(seq, Q_WEEKLY_N, seed, 0x200u);
    return tr(Q_WEEKLY[qi], Q_WEEKLY_EN[qi]);
  }
  uint32_t seq = (uint32_t)qOffM + (uint32_t)qSkipM;
  uint32_t qi = permPick(seq, Q_MONTHLY_N, seed, 0x300u);
  return tr(Q_MONTHLY[qi], Q_MONTHLY_EN[qi]);
}

static void swapQuestSlot(uint8_t kind, uint8_t slot) {
  if (kind == 0 && slot < 3) {
    qSkipD[slot] = (qSkipD[slot] + 1) % 73u;
    char key[8];
    snprintf(key, sizeof(key), "qsd%d", (int)slot);
    prefs.putUShort(key, qSkipD[slot]);
  } else if (kind == 1) {
    qSkipW = (qSkipW + 1) % Q_WEEKLY_N;
    prefs.putUShort("qsw", qSkipW);
  } else if (kind == 2) {
    qSkipM = (qSkipM + 1) % Q_MONTHLY_N;
    prefs.putUShort("qsm", qSkipM);
  }
}

static uint16_t achProgress(int idx) {
  uint16_t tot = qDoneD + qDoneW + qDoneM;
  switch (idx) {
    case 0: return tot;
    case 1: return qPerfDays;
    case 2: return qDoneW;
    case 3: return qDoneM;
    case 4: return tot;
    case 5: return tot;
    case 6: return tot;
    case 7: return qStreak;
    case 8: return qStreak;
    case 9: return qPerfDays;
    case 10: return questLevel();
    case 11: return (tot >= 50) ? 10 : questLevel();
    default: return 0;
  }
}

static uint8_t achUnlockedCount() {
  uint8_t c = 0;
  for (int i = 0; i < ACH_N; i++) if (qAchMask & (1 << i)) c++;
  return c;
}

static void evaluateAchievements(int &firstNewAch) {
  firstNewAch = -1;
  uint16_t tot = qDoneD + qDoneW + qDoneM;
  for (int i = 0; i < ACH_N; i++) {
    if (qAchMask & (1 << i)) continue;
    bool hit = (i == 11) ? (questLevel() >= 10 || tot >= 50) : (achProgress(i) >= ACH_DEFS[i].target);
    if (hit) {
      qAchMask |= (1 << i);
      if (firstNewAch < 0) firstNewAch = i;
    }
  }
}

static void completeQuestSlot(uint8_t kind, uint8_t slot, uint32_t now) {
  if (kind > 2 || slot > 2) return;
  if (isQuestSlotDone(kind, slot)) return;
  int oldLvl = questLevel();
  int gained = questXpValue(kind);
  int32_t pk = currentPeriodKey(kind);

  if (kind == 0) {
    if (qLastD != pk) {
      qLastD = pk;
      qDoneMaskD = 0;
    }
    if (qDoneMaskD == 0) qStreak++;  // Aktive Tage zaehlen einmalig pro Tag hoch
    qDoneMaskD |= (uint8_t)(1 << slot);
    qDoneD++;
    if ((qDoneMaskD & 0x07) == 0x07) qPerfDays++;
  } else if (kind == 1) {
    qLastW = pk;
    qDoneW++;
  } else {
    qLastM = pk;
    qDoneM++;
  }

  qXp += (uint32_t)gained;
  int firstNewAch = -1;
  evaluateAchievements(firstNewAch);
  saveQuestState();

  int newLvl = questLevel();
  questCelebXp = gained;
  questCelebLvlUp = (newLvl > oldLvl);
  questCelebNote[0] = '\0';
  questCelebAch[0] = '\0';
  if (questCelebLvlUp) {
    if (newLvl == 2) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Krone & Gold!", "NEW: Crown & Gold!"));
    else if (newLvl == 3) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Herz-Aura!", "NEW: Heart Aura!"));
    else if (newLvl == 4) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Polarlicht-Farbe!", "NEW: Aurora Color!"));
    else if (newLvl == 5) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Blume-Extra!", "NEW: Flower Extra!"));
    else if (newLvl == 6) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Regenbogen-Farbe!", "NEW: Rainbow Color!"));
    else if (newLvl == 7) snprintf(questCelebNote, sizeof(questCelebNote), "%s", tr("NEU: Heiligenschein!", "NEW: Halo Extra!"));
    else snprintf(questCelebNote, sizeof(questCelebNote), tr("NEUES LEVEL %d!", "NEW LEVEL %d!"), newLvl);
  }
  if (firstNewAch >= 0) {
    snprintf(questCelebAch, sizeof(questCelebAch), tr("ERFOLG: %s", "ACHIEVED: %s"), tr(ACH_DEFS[firstNewAch].title, ACH_DEFS_EN[firstNewAch].title));
  }
  questConfirmActive = false;
  questCelebUntil = now + 3800;
  updateBleStateChar();
}

static void drawAccessory(uint32_t now, int ey, int exL, int exR, float es) {
  (void)ey;
  (void)exL;
  (void)es;
  if (accIdx == 0 || !isAccUnlocked(accIdx)) return;
  int bob = (int)roundf(3.0f * sinf(now * 0.003f));
  if (accIdx == 1) {  // Krone
    int cx = CX + (int)(gx * 0.35f);
    int by = 104 + bob;
    uint16_t gold = gfx->color565(255, 205, 50);
    uint16_t gem = gfx->color565(255, 95, 165);
    fRect(cx - 38, by - 12, cx + 38, by, gold);
    fTri(cx - 38, by - 12, cx - 34, by - 36, cx - 12, by - 12, gold);
    fTri(cx - 18, by - 12, cx, by - 44, cx + 18, by - 12, gold);
    fTri(cx + 12, by - 12, cx + 34, by - 36, cx + 38, by - 12, gold);
    fCirc(cx, by - 44, 4, gem);
    fCirc(cx - 34, by - 36, 3, gfx->color565(80, 225, 255));
    fCirc(cx + 34, by - 36, 3, gfx->color565(80, 225, 255));
  } else if (accIdx == 2) {  // Schwebende Herzen
    uint16_t h1 = gfx->color565(255, 95, 155);
    uint16_t h2 = gfx->color565(255, 140, 185);
    int b2 = (int)roundf(4.0f * cosf(now * 0.0035f));
    fHeart(116, 134 + bob, 11.0f, h1);
    fHeart(350, 134 - bob, 11.0f, h1);
    fHeart(168, 86 - b2, 8.5f, h2);
    fHeart(298, 86 + b2, 8.5f, h2);
  } else if (accIdx == 3) {  // Blume rechts oben
    int fx = min(352, exR + 46);
    int fy = 106 + bob;
    uint16_t petal = gfx->color565(255, 150, 200);
    uint16_t leaf = gfx->color565(90, 220, 135);
    fEll(fx - 18, fy + 16, 12, 6, leaf);
    for (int i = 0; i < 5; i++) {
      float a = now * 0.0005f + i * (2.0f * PI / 5.0f);
      fCirc(fx + (int)(cosf(a) * 15), fy + (int)(sinf(a) * 15), 11, petal);
    }
    fCirc(fx, fy, 9, gfx->color565(255, 220, 70));
  } else if (accIdx == 4) {  // Heiligenschein
    int hx = CX + (int)(gx * 0.30f);
    int hy = 84 + bob;
    uint16_t gold = gfx->color565(255, 220, 75);
    fEll(hx, hy, 56, 14, gold);
    fEll(hx, hy, 42, 7, COL_BLACK);
    fSparkle4(hx - 64, hy, 7, COL_WHITE);
    fSparkle4(hx + 64, hy + 2, 6, gfx->color565(255, 235, 140));
  }
}

// ---------------------------------------------------- GoQuest Zeichen-Helfer
static void drawLightningBolt(int cx, int cy, uint16_t col) {
  fTri(cx + 3, cy - 12, cx - 8, cy + 2, cx + 1, cy + 2, col);
  fTri(cx - 3, cy + 12, cx + 8, cy - 2, cx - 1, cy - 2, col);
}

static void drawCheckIcon(int cx, int cy, uint16_t col) {
  fLine(cx - 9, cy + 1, cx - 2, cy + 8, 4, col);
  fLine(cx - 2, cy + 8, cx + 10, cy - 7, 4, col);
}

static void formatCountdown(uint8_t kind, char *buf, size_t sz) {
  if (!hasValidTime()) {
    snprintf(buf, sz, "OFFLINE");
    return;
  }
  time_t nowSec = time(nullptr);
  struct tm ti;
  localtime_r(&nowSec, &ti);
  struct tm target = ti;
  target.tm_hour = 0;
  target.tm_min = 0;
  target.tm_sec = 0;
  target.tm_isdst = -1;
  if (kind == 0) {
    target.tm_mday += 1;
  } else if (kind == 1) {
    int dow = (ti.tm_wday + 6) % 7;  // Mo=0 .. So=6
    target.tm_mday += (7 - dow);
  } else {
    target.tm_mday = 1;
    target.tm_mon += 1;
  }
  time_t endSec = mktime(&target);
  long rem = (long)(endSec - nowSec);
  if (rem < 0) rem = 0;
  long days = rem / 86400L;
  long hrs = (rem % 86400L) / 3600L;
  long mins = (rem % 3600L) / 60L;
  if (kind == 0) snprintf(buf, sz, "%02ldH %02ldM", hrs, mins);
  else snprintf(buf, sz, tr("%ldT %02ldH", "%ldD %02ldH"), days, hrs);
}

static void drawTimerBadge(int x, int y, const char *txt, uint16_t col) {
  gfx->drawCircle(x + 8, y + 8, 8, col);
  gfx->drawCircle(x + 8, y + 8, 7, col);
  gfx->drawLine(x + 8, y + 8, x + 8, y + 3, col);
  gfx->drawLine(x + 8, y + 8, x + 13, y + 8, col);
  drawTextDE(x + 22, y + 1, txt, 2, col);
}

static void drawGoQuestHeader(int yPos = 38) {
  uint16_t gold = gfx->color565(255, 208, 28);
  const char *title = "QuestBuddy";
  int w = (int)strlen(title) * 18;
  gfx->setTextSize(3);
  gfx->setTextColor(gold);
  gfx->setCursor(CX - w / 2 + 8, yPos);
  gfx->print(title);
  // Kleines Stoppuhr-Symbol links vom Titel
  int cx = CX - w / 2 - 8, cy = yPos + 11;
  gfx->drawCircle(cx, cy, 9, gold);
  gfx->drawCircle(cx, cy, 8, gold);
  fRect(cx - 2, cy - 13, cx + 2, cy - 10, gold);
  fTri(cx - 2, cy - 4, cx - 2, cy + 4, cx + 5, cy, gold);
}

static String utf8TakeVisual(const String &word, int maxc, String &rest) {
  int vis = 0;
  unsigned int i = 0, n = word.length();
  while (i < n && vis < maxc) {
    uint8_t c = (uint8_t)word[i];
    if (c == 0xC3 && i + 1 < n && umlautGlyphIdx((uint8_t)word[i + 1]) >= 0) i += 2;
    else i++;
    vis++;
  }
  rest = word.substring(i);
  return word.substring(0, i);
}

static int wrapLinesToBuf(const char *s, int maxc, String outLines[6], int maxLines) {
  int n = 0;
  String cur_ = "", word = "";
  String t = String(s) + " ";
  for (unsigned int i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c != ' ') { word += c; continue; }
    while (textVisualLen(word.c_str()) > maxc) {
      if (cur_.length()) { if (n < maxLines) outLines[n++] = cur_; cur_ = ""; }
      String rest = "";
      String head = utf8TakeVisual(word, maxc, rest);
      if (n < maxLines) outLines[n++] = head;
      word = rest;
    }
    int curVis = textVisualLen(cur_.c_str());
    int wordVis = textVisualLen(word.c_str());
    if (curVis + wordVis + (cur_.length() ? 1 : 0) > maxc && cur_.length()) {
      if (n < maxLines) outLines[n++] = cur_;
      cur_ = word;
    } else if (word.length()) {
      cur_ += (cur_.length() ? " " : "") + word;
    }
    word = "";
  }
  if (cur_.length() && n < maxLines) outLines[n++] = cur_;
  return n;
}

static void drawQuestCard(int x, int y, int w, int h, const char *text, int xp, bool done) {
  uint16_t mainCol = done ? gfx->color565(24, 150, 82) : gfx->color565(18, 152, 248);
  uint16_t sideCol = done ? gfx->color565(12, 84, 46) : gfx->color565(10, 68, 118);
  uint16_t gold = gfx->color565(255, 214, 38);
  int xpW = 62;
  int txtW = w - xpW;

  // Abgerundete Doppel-Karte (Blau Text + Dunkelblau XP, bzw. Gruen wenn erledigt)
  gfx->fillRoundRect(x, y, w, h, 14, sideCol);
  gfx->fillRoundRect(x, y, txtW, h, 14, mainCol);
  gfx->fillRect(x + txtW - 14, y, 14, h, mainCol);
  gfx->drawRoundRect(x, y, w, h, 14, done ? gfx->color565(90, 235, 150) : gfx->color565(95, 195, 255));

  // Grosse Schrift (size 2 fuer alle 429 Quests, Fallback auf size 1 nur falls je noetig)
  String lines[6];
  int maxLines2 = (h >= 110) ? 5 : 4;
  int maxC2 = (txtW - 16) / 12;
  int n2 = wrapLinesToBuf(text, maxC2, lines, 6);
  bool fits2 = (n2 <= maxLines2);
  int totalVis = 0;
  for (int i = 0; i < n2; i++) totalVis += textVisualLen(lines[i].c_str());
  if (textVisualLen(text) > totalVis + n2 + 1) fits2 = false;

  int sz = fits2 ? 2 : 1;
  int maxC = fits2 ? maxC2 : ((txtW - 16) / 6);
  int n = wrapLinesToBuf(text, maxC, lines, 6);
  int lh = (sz == 2) ? ((n >= 4 && h < 90) ? 17 : ((n >= 5) ? 20 : 21)) : 11;
  int ty0 = y + (h - n * lh) / 2 + 1;
  for (int i = 0; i < n; i++) {
    drawTextDE(x + 10, ty0 + i * lh, lines[i].c_str(), sz, COL_WHITE);
  }

  // Rechte XP-Box mit Blitz (oder Haekchen + grosses OK wenn geschafft)
  int sx = x + txtW + xpW / 2;
  if (done) {
    drawCheckIcon(sx, y + h / 2 - 11, COL_WHITE);
    const char *dl = "OK";
    gfx->setTextSize(2);
    gfx->setTextColor(gfx->color565(180, 255, 205));
    gfx->setCursor(sx - ((int)strlen(dl) * 12) / 2, y + h / 2 + 8);
    gfx->print(dl);
  } else {
    drawLightningBolt(sx, y + h / 2 - 10, gold);
    char xb[10];
    snprintf(xb, sizeof(xb), "%d", xp);
    gfx->setTextSize(2);
    gfx->setTextColor(gold);
    gfx->setCursor(sx - ((int)strlen(xb) * 12) / 2, y + h / 2 + 9);
    gfx->print(xb);
  }
}

static void drawNavArrowsAndDots(uint8_t activePage) {
  uint16_t arrCol = gfx->color565(190, 205, 222);
  // Linker Pfeil (<)
  fLine(27, 222, 17, 232, 4, arrCol);
  fLine(17, 232, 27, 242, 4, arrCol);
  // Rechter Pfeil (>)
  fLine(439, 222, 449, 232, 4, arrCol);
  fLine(449, 232, 439, 242, 4, arrCol);

  // 4 Seiten-Punkte: Tag | Woche | Monat | Erfolge
  uint16_t gold = gfx->color565(255, 208, 28);
  for (int i = 0; i < 4; i++) {
    int dx = CX - 24 + i * 16;
    bool sel = (activePage == (uint8_t)(P_DAILY + i));
    fCirc(dx, 418, sel ? 5 : 3, sel ? gold : gfx->color565(80, 92, 110));
  }
}

static void drawQuestCelebOverlay(uint32_t now) {
  uint32_t rem = (questCelebUntil > now) ? (questCelebUntil - now) : 0;
  float t = (3800 - min((uint32_t)3800, rem)) / 1000.0f;
  static const uint16_t COLS[5] = {0xFFE0, 0xF81F, 0x07FF, 0x07E0, 0xFD20};
  for (int i = 0; i < 24; i++) {
    float a = i * 1.37f;
    int px = CX + (int)(sinf(a * 3.1f + t * 1.4f) * (70 + (i % 6) * 24));
    int py = 50 + ((int)(i * 31 + t * (95 + (i % 4) * 28)) % 350);
    int dx = px - CX, dy = py - CY;
    if (dx * dx + dy * dy < 215 * 215) {
      fCirc(px, py, 4 + (i % 3), COLS[i % 5]);
    }
  }
  uint16_t gold = gfx->color565(255, 215, 65);
  fStar(CX, 134, 42.0f + 4.0f * sinf(now * 0.01f), gold);
  char xpBuf[24];
  snprintf(xpBuf, sizeof(xpBuf), "+%d XP!", questCelebXp);
  drawCentered(xpBuf, 4, 196, gold);
  drawCentered(tr("QUEST GESCHAFFT!", "QUEST COMPLETE!"), 2, 242, COL_WHITE);
  if (questCelebLvlUp) {
    char lb[28];
    snprintf(lb, sizeof(lb), "LEVEL UP -> LVL %d!", questLevel());
    drawCentered(lb, 2, 276, gfx->color565(90, 255, 160));
  }
  if (questCelebNote[0]) {
    drawCentered(questCelebNote, 2, 304, gfx->color565(255, 160, 210));
  }
  if (questCelebAch[0]) {
    drawCentered(questCelebAch, 2, questCelebNote[0] ? 336 : 292, gold);
  }
  drawCentered(tr("Tippen zum Weitergehen", "Tap to continue"), 2, 380, COL_GREY);
}

static void drawDailyPage(uint32_t now) {
  (void)now;
  uint16_t gold = gfx->color565(255, 208, 28);
  drawGoQuestHeader(38);

  gfx->setTextSize(2);
  gfx->setTextColor(COL_WHITE);
  gfx->setCursor(58, 81);
  gfx->print(tr("Tages-Quests", "Daily Quests"));

  char tbuf[18];
  formatCountdown(0, tbuf, sizeof(tbuf));
  int tw = (int)strlen(tbuf) * 12 + 22;
  drawTimerBadge(408 - tw, 80, tbuf, gold);

  for (uint8_t s = 0; s < 3; s++) {
    int cy = 112 + (int)s * 82;
    drawQuestCard(46, cy, 374, 76, currentQuestTextSlot(0, s), 100, isDailySlotDone(s));
  }

  uint8_t dc = dailyDoneCount();
  if (dc == 3 && !hasValidTime()) {
    drawBtn(138, 362, 190, 40, gfx->color565(24, 30, 40), eyeColor(), tr("Neuer Tag >", "New Day >"), 2, COL_WHITE);
  } else {
    char st[32];
    snprintf(st, sizeof(st), tr("Erledigt: %u/3 | %lu XP", "Done: %u/3 | %lu XP"), dc, (unsigned long)qXp);
    drawCentered(st, 2, 370, (dc == 3) ? gfx->color565(90, 240, 150) : COL_WHITE);
  }
  drawNavArrowsAndDots(P_DAILY);
}

static void drawSingleQuestPage(uint8_t kind) {
  uint16_t gold = gfx->color565(255, 208, 28);
  uint16_t green = gfx->color565(65, 225, 140);
  bool done = isQuestSlotDone(kind, 0);
  drawGoQuestHeader(42);

  drawCentered(kind == 1 ? tr("Wochen-Quest", "Weekly Quest") : tr("Monats-Quest", "Monthly Quest"), 3, 86, COL_WHITE);
  char tbuf[18];
  formatCountdown(kind, tbuf, sizeof(tbuf));
  int tw = (int)strlen(tbuf) * 12 + 22;
  drawTimerBadge(CX - tw / 2, 124, tbuf, gold);

  drawQuestCard(46, 158, 374, 132, currentQuestTextSlot(kind, 0), questXpValue(kind), done);

  if (done) {
    if (!hasValidTime()) {
      drawBtn(123, 314, 220, 48, gfx->color565(24, 30, 40), eyeColor(), kind == 1 ? tr("Neue Woche", "New Week") : tr("Neuer Monat", "New Month"), 2, COL_WHITE);
    } else {
      drawBtn(123, 314, 220, 48, gfx->color565(12, 84, 46), green, tr("GESCHAFFT!", "DONE!"), 2, COL_WHITE);
    }
    drawCentered(kind == 1 ? tr("Stark diese Woche!", "Awesome week!") : tr("Gro\303\237artiger Monat!", "Great month!"), 2, 374, COL_GREY);
  } else {
    drawCentered(tr("Tippen zum Best\303\244tigen", "Tap to confirm"), 2, 320, gfx->color565(145, 215, 255));
    char st[32];
    snprintf(st, sizeof(st), "LVL %d  |  %lu XP", questLevel(), (unsigned long)qXp);
    drawCentered(st, 2, 362, COL_GREY);
  }
  drawNavArrowsAndDots(kind == 1 ? P_WEEKLY : P_MONTHLY);
}

static void drawQuestConfirmOverlay() {
  uint16_t gold = gfx->color565(255, 208, 28);
  uint16_t lime = gfx->color565(112, 198, 20);
  uint16_t backCol = gfx->color565(145, 215, 255);
  const char *hdr = (confirmKind == 0) ? tr("Tages-Quest", "Daily Quest") : ((confirmKind == 1) ? tr("Wochen-Quest", "Weekly Quest") : tr("Monats-Quest", "Monthly Quest"));
  drawCentered(hdr, 3, 66, COL_WHITE);

  char tbuf[18];
  formatCountdown(confirmKind, tbuf, sizeof(tbuf));
  int tw = (int)strlen(tbuf) * 12 + 22;
  drawTimerBadge(CX - tw / 2, 104, tbuf, gold);

  drawQuestCard(44, 136, 378, 128, currentQuestTextSlot(confirmKind, confirmSlot), questXpValue(confirmKind), false);

  // Grosser limetten-gruener Bestaetigungs-Button (wie im GoQuest-Beispiel)
  gfx->fillRoundRect(108, 282, 250, 58, 29, lime);
  gfx->drawRoundRect(108, 282, 250, 58, 29, gfx->color565(190, 255, 110));
  const char *doneTxt = tr("ERLEDIGT!", "COMPLETE!");
  int lw = (int)strlen(doneTxt) * 18;
  gfx->setTextSize(3);
  gfx->setTextColor(COL_WHITE);
  gfx->setCursor(CX - lw / 2, 299);
  gfx->print(doneTxt);

  drawBtn(80, 354, 144, 46, gfx->color565(24, 30, 42), backCol, tr("Zur\303\274ck", "Back"), 2, backCol);
  drawBtn(242, 354, 144, 46, gfx->color565(24, 30, 42), gfx->color565(84, 98, 120), tr("Tauschen", "Swap"), 2, COL_WHITE);
}

static void drawAchievPage(uint32_t now) {
  (void)now;
  uint16_t accent = eyeColor();
  uint16_t gold = gfx->color565(255, 208, 28);
  uint16_t cardBg = gfx->color565(20, 26, 36);
  uint16_t cardBd = gfx->color565(58, 70, 88);
  int lvl = questLevel();
  uint8_t got = achUnlockedCount();

  drawCentered(tr("ERFOLGE", "ACHIEVEMENTS"), 3, 36, gold);
  char sub[28];
  snprintf(sub, sizeof(sub), "%u/%d | LVL %d", got, ACH_N, lvl);
  drawCentered(sub, 2, 70, COL_WHITE);

  // XP Fortschrittsbalken
  uint32_t curBase = LVL_XP[lvl - 1];
  uint32_t nxtBase = (lvl < LVL_N) ? LVL_XP[lvl] : LVL_XP[LVL_N - 1];
  float prog = (lvl >= LVL_N) ? 1.0f : constrain((float)(qXp - curBase) / (float)max((uint32_t)1, nxtBase - curBase), 0.0f, 1.0f);
  gfx->fillRoundRect(118, 94, 230, 10, 5, gfx->color565(32, 38, 50));
  gfx->fillRoundRect(118, 94, max(10, (int)(230 * prog)), 10, 5, accent);

  // 3 grosse Erfolgs-Karten pro Unterseite (4 Seiten x 3 = 12 Erfolge, komplett in size 2!)
  int startIdx = (int)achPage * 3;
  for (int row = 0; row < 3; row++) {
    int idx = startIdx + row;
    if (idx >= ACH_N) break;
    const AchDef &a = ACH_DEFS[idx];
    bool ok = (qAchMask & (1 << idx)) != 0;
    int cy = 114 + row * 74;
    uint16_t mcol = ok ? gfx->color565(a.r, a.g, a.b) : gfx->color565(58, 66, 80);
    gfx->fillRoundRect(50, cy, 366, 68, 14, ok ? gfx->color565(24, 38, 50) : cardBg);
    gfx->drawRoundRect(50, cy, 366, 68, 14, ok ? mcol : cardBd);

    if (ok) {
      fCirc(76, cy + 34, 16, mcol);
      fStar(76, cy + 34, 8.5f, COL_BLACK);
    } else {
      gfx->drawCircle(76, cy + 34, 16, mcol);
    }

    drawTextDE(102, cy + 10, tr(a.title, ACH_DEFS_EN[idx].title), 2, ok ? COL_WHITE : gfx->color565(190, 200, 215));

    char pbuf[14];
    if (ok) strcpy(pbuf, "OK");
    else {
      uint16_t curP = min(achProgress(idx), a.target);
      snprintf(pbuf, sizeof(pbuf), "%u/%u", curP, a.target);
    }
    int pw = textVisualLen(pbuf) * 12;
    drawTextDE(406 - pw, cy + 10, pbuf, 2, ok ? gold : COL_GREY);

    drawTextDE(102, cy + 38, tr(a.desc, ACH_DEFS_EN[idx].desc), 2, ok ? gfx->color565(155, 235, 190) : COL_GREY);
  }

  // Untere Steuerung in grosser Schrift: Unterseite wechseln + Extra / Farbe
  char pgLbl[12];
  snprintf(pgLbl, sizeof(pgLbl), "< %u/4 >", (unsigned)(achPage + 1));
  drawBtn(76, 342, 102, 46, cardBg, gold, pgLbl, 2, COL_WHITE);
  drawBtn(186, 342, 102, 46, cardBg, isAccUnlocked(1) ? gold : cardBd, tr(ACC_NAMES[accIdx], ACC_NAMES_EN[accIdx]), 2, COL_WHITE);
  const char *cl = colLabel();
  drawBtn(296, 342, 94, 46, cardBg, accent, cl, (textVisualLen(cl) * 12 <= 86) ? 2 : 1, COL_WHITE);

  drawNavArrowsAndDots(P_ACHIEV);
}

static void handleQuestConfirmTap(int x, int y, uint32_t now) {
  if (hitRect(x, y, 104, 276, 258, 70)) {
    completeQuestSlot(confirmKind, confirmSlot, now);
  } else if (hitRect(x, y, 76, 348, 152, 58)) {
    questConfirmActive = false;
  } else if (hitRect(x, y, 238, 348, 152, 58)) {
    swapQuestSlot(confirmKind, confirmSlot);
  }
}

static void handleQuestPageTap(int x, int y, uint32_t now) {
  (void)now;
  // Seitliche Pfeile < / >
  if (y >= 175 && y <= 290) {
    if (x < 44) {
      page = (uint8_t)((page + MAIN_PAGE_N - 1) % MAIN_PAGE_N);
      prevMainPage = page;
      updateBleStateChar();
      return;
    }
    if (x > 422) {
      page = (uint8_t)((page + 1) % MAIN_PAGE_N);
      prevMainPage = page;
      updateBleStateChar();
      return;
    }
  }

  if (page == P_DAILY) {
    for (uint8_t s = 0; s < 3; s++) {
      int cy = 112 + (int)s * 82;
      if (hitRect(x, y, 46, cy, 374, 76)) {
        if (!isDailySlotDone(s)) {
          confirmKind = 0;
          confirmSlot = s;
          questConfirmActive = true;
        }
        return;
      }
    }
    if (dailyDoneCount() == 3 && !hasValidTime() && hitRect(x, y, 128, 356, 210, 50)) {
      qOffD = (qOffD + 1) % Q_DAILY_N;
      qDoneMaskD = 0;
      prefs.putUShort("qod", qOffD);
      prefs.putUChar("qdm3", 0);
    }
  } else if (page == P_WEEKLY || page == P_MONTHLY) {
    uint8_t kind = (page == P_WEEKLY) ? 1 : 2;
    if (hitRect(x, y, 46, 158, 374, 132)) {
      if (!isQuestSlotDone(kind, 0)) {
        confirmKind = kind;
        confirmSlot = 0;
        questConfirmActive = true;
      }
    } else if (isQuestSlotDone(kind, 0) && !hasValidTime() && hitRect(x, y, 118, 308, 230, 58)) {
      if (kind == 1) { qOffW = (qOffW + 1) % Q_WEEKLY_N; prefs.putUShort("qow", qOffW); }
      else { qOffM = (qOffM + 1) % Q_MONTHLY_N; prefs.putUShort("qom", qOffM); }
    }
  } else if (page == P_ACHIEV) {
    if (hitRect(x, y, 72, 338, 110, 54)) {
      achPage = (uint8_t)((achPage + 1) % 4);
    } else if (hitRect(x, y, 184, 338, 108, 54)) {
      accIdx = nextUnlockedAcc(accIdx);
      prefs.putUChar("acc", accIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 294, 338, 102, 54)) {
      colIdx = nextUnlockedColor(colIdx);
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    }
  }
}

// ---------------------------------------------------- Augen
static inline int sc(float v, float scale) { return max(1, (int)roundf(v * scale)); }

static uint16_t eyeLut[256];
static uint8_t eyeLutR = 0, eyeLutG = 0, eyeLutB = 0;
static bool eyeLutReady = false;
static float sqrtLut[256];
static bool sqrtLutReady = false;

static void buildEyeLut() {
  if (!sqrtLutReady) {
    for (int i = 0; i < 256; i++) {
      float v = 1.0f - (float)i / 255.0f;
      sqrtLut[i] = (v > 0.0f) ? sqrtf(v) : 0.0f;
    }
    sqrtLutReady = true;
  }
  Rgb c = eyeRgb();
  if (eyeLutReady && c.r == eyeLutR && c.g == eyeLutG && c.b == eyeLutB) return;
  eyeLutR = c.r; eyeLutG = c.g; eyeLutB = c.b;
  float lum = (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
  bool isWhiteLike = (lum > 0.85f);
  for (int i = 0; i < 256; i++) {
    float r, g, b;
    if (i <= 180) {
      float t = (float)i / 180.0f;
      float m = 0.58f + 0.42f * t;
      r = c.r * m;
      g = c.g * m;
      b = c.b * m;
      if (isWhiteLike) {
        float tint = 1.0f - t;
        r *= (1.0f - 0.10f * tint);
        g *= (1.0f - 0.05f * tint);
        b = min(255.0f, b * (1.0f + 0.03f * tint));
      }
    } else {
      float w = ((float)(i - 180) / 75.0f) * 0.42f;
      r = c.r + (255.0f - c.r) * w;
      g = c.g + (255.0f - c.g) * w;
      b = c.b + (255.0f - c.b) * w;
    }
    eyeLut[i] = gfx->color565((uint8_t)constrain((int)roundf(r), 0, 255),
                              (uint8_t)constrain((int)roundf(g), 0, 255),
                              (uint8_t)constrain((int)roundf(b), 0, 255));
  }
  eyeLutReady = true;
}

static inline uint16_t scale565(uint16_t col, float f) {
  int fi = constrain((int)roundf(f * 256.0f), 0, 256);
  uint32_t r = (((col >> 11) & 0x1F) * fi) >> 8;
  uint32_t g = (((col >> 5) & 0x3F) * fi) >> 8;
  uint32_t b = ((col & 0x1F) * fi) >> 8;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static void drawClosedSlit(int ex, int ey, int rx) {
  buildEyeLut();
  uint16_t col = eyeLut[210];
  int hr = 2;
  int len = max(4, rx - hr);
  fRect(ex - len, ey - hr, ex + len, ey + hr, col);
  fCirc(ex - len, ey, hr, col);
  fCirc(ex + len, ey, hr, col);
}

static void drawSmooth3DEye(int ex, int ey, int rx, int ry, uint8_t shape, float lidVal) {
  buildEyeLut();
  float effLid = constrain(lidVal, 0.0f, 1.0f);
  int rxS = max(4, (int)roundf(rx * (1.0f + 0.07f * (1.0f - effLid))));
  int ryS = max(3, (int)roundf(ry * effLid));
  if (ryS <= 4) {
    drawClosedSlit(ex, ey, rxS);
    return;
  }

  int yMin = max(-ryS, -ey);
  int yMax = min(ryS, (int)H - 1 - ey);
  float invRx = 1.0f / (float)rxS;
  float invRy = 1.0f / (float)ryS;
  bool isCapsule = (shape == 2 && ryS > rxS);
  bool isCat = (shape == 3);
  float capR = (float)rxS;
  float mid = isCapsule ? (float)(ryS - rxS) : 0.0f;
  float gOffX = constrain(gx * 0.004f, -0.14f, 0.14f);
  float gOffY = constrain(gy * 0.004f, -0.10f, 0.10f);

  gfx->startWrite();
  for (int y = yMin; y <= yMax; y++) {
    int py = ey + y;
    float v = (float)y * invRy;
    float vy = v;
    float hwF;
    if (isCapsule) {
      float ay = fabsf((float)y);
      if (ay <= mid) {
        hwF = (float)rxS;
        vy = 0.0f;
      } else {
        float dy = (ay - mid) / capR;
        if (dy >= 1.0f) continue;
        hwF = capR * sqrtf(1.0f - dy * dy);
        vy = (y < 0) ? -dy : dy;
      }
    } else {
      float vv = v * v;
      if (vv >= 1.0f) continue;
      hwF = (float)rxS * sqrtf(1.0f - vv);
      if (isCat) {
        float taper = 1.0f - 0.16f * vv;
        hwF *= taper;
      }
    }
    int hw = (int)floorf(hwF);
    if (hw < 1) continue;
    int xMin = max(-hw, -ex);
    int xMax = min(hw, (int)W - 1 - ex);
    float invHw = (hwF > 0.5f) ? (1.0f / hwF) : 1.0f;
    float vy2 = vy * vy;
    float nyLight = vy - gOffY;

    for (int x = xMin; x <= xMax; x++) {
      float u = (float)x * invHw;
      float r2 = u * u + vy2;
      if (r2 > 1.0f) continue;
      int lutR = constrain((int)(r2 * 255.0f), 0, 255);
      float nz = sqrtLut[lutR];
      float nx = u - gOffX;
      float ndl = (-0.18f * nx) + (-0.28f * nyLight) + (0.94f * nz);
      if (ndl < 0.0f) ndl = 0.0f;
      float nh = (-0.10f * nx) + (-0.20f * nyLight) + (0.974f * nz);
      float spec = 0.0f;
      if (nh > 0.0f) {
        float nh2 = nh * nh;
        float nh4 = nh2 * nh2;
        spec = nh4 * nh4;
      }
      int idx = constrain((int)roundf(ndl * 182.0f + spec * 73.0f), 0, 255);
      uint16_t col = eyeLut[idx];
      if (r2 > 0.93f) {
        float edge = (1.0f - r2) / 0.07f;
        col = scale565(col, edge);
      }
      gfx->writePixel(ex + x, py, col);
    }
  }
  gfx->endWrite();
}

static void baseEye(int ex, int ey, uint16_t c, float scale = 1.0f, float lidVal = 1.0f) {
  (void)c;
  switch (eyeShape) {
    case 1: drawSmooth3DEye(ex, ey, sc(55, scale), sc(55, scale), 1, lidVal); break;
    case 2: drawSmooth3DEye(ex, ey, sc(46, scale), sc(62, scale), 2, lidVal); break;
    case 3: drawSmooth3DEye(ex, ey, sc(48, scale), sc(60, scale), 3, lidVal); break;
    default: drawSmooth3DEye(ex, ey, sc(48, scale), sc(60, scale), 0, lidVal); break;
  }
}

static void coverTop(int ex, int cutY, int ey, float es = 1.0f) {  // halb geschlossenes Lid: oben schwarz ueberdecken
  fRect(ex - sc(74, es), ey - sc(108, es), ex + sc(74, es), cutY, COL_BLACK);
}

// side: -1 = linkes Auge, +1 = rechtes Auge
static void drawEye(int side, int ex, int ey, uint32_t now, float es, float lidVal = 1.0f) {
  uint16_t c = eyeColor();
  float ps = es;  // beide Augen exakt synchron & symmetrisch
  if (lidVal <= 0.08f) {
    drawClosedSlit(ex, ey, sc(50, es));
    return;
  }
  float ies = es * (0.55f + 0.45f * lidVal);  // sanftes Oeffnen bei Symbol-Ausdruecken
  switch (cur) {
    case E_NEUTRAL:
      baseEye(ex, ey, c, ps, lidVal);
      break;
    case E_HAPPY:
      fEll(ex, ey + sc(12, ies), sc(52, ies), sc(44, ies), c);
      fEll(ex, ey + sc(34, ies), sc(52, ies), sc(44, ies), COL_BLACK);
      break;
    case E_SQUINT: {  // > <
      int a = ex + side * sc(36, ies), tip = ex - side * sc(30, ies);
      fLine(a, ey - sc(40, ies), tip, ey, sc(14, ies), c);
      fLine(tip, ey, a, ey + sc(40, ies), sc(14, ies), c);
      break;
    }
    case E_STAR:
      fStar(ex, ey, (50.0f + 4.0f * sinf(now / 180.0f)) * ies, c);
      fStar(ex, ey, 18.0f * ies, COL_WHITE);
      break;
    case E_SPIRAL: {
      float ph = now * 0.0065f * side;
      for (int i = 0; i < 150; i++) {
        float a = ph + i * 0.17f;
        float r = (2.0f + i * 0.25f) * es;
        fCirc(ex + (int)(cosf(a) * r), ey + (int)(sinf(a) * r), sc(4, es), c);
      }
      break;
    }
    case E_CROSS:  // x x
      fLine(ex - sc(34, ies), ey - sc(34, ies), ex + sc(34, ies), ey + sc(34, ies), sc(14, ies), c);
      fLine(ex - sc(34, ies), ey + sc(34, ies), ex + sc(34, ies), ey - sc(34, ies), sc(14, ies), c);
      break;
    case E_SURPRISED: {  // erstaunt: weit aufgerissen (samtig 3D) + Braue
      drawSmooth3DEye(ex, ey, sc(54, es), sc(68, es), 0, lidVal);
      if (lidVal > 0.40f) fArc(ex, ey - sc(76, es), sc(34, es), sc(14, es), 1.15f * PI, 1.85f * PI, sc(8, es), c);
      break;
    }
    case E_SKEPTIC:  // ein Auge halb geschlossen
      baseEye(ex, ey, c, ps, lidVal);
      if (side == skepSide && lidVal > 0.40f) coverTop(ex, ey - sc(8, es), ey, es);
      break;
    case E_SLEEPY:  // muede: beide Augen halb zu + schwebendes zZ
      baseEye(ex, ey, c, ps, lidVal);
      if (lidVal > 0.40f) coverTop(ex, ey + sc(8, es), ey, es);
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
      baseEye(ex, ey, c, ps, lidVal);
      if (lidVal > 0.40f) {
        int rx = sc(EYE_RX + 10, es), ry = sc(EYE_RY + 10, es);
        int outer = ex + side * rx, inner = ex - side * rx;
        fTri(outer, ey - ry, inner, ey - sc(4, es), inner, ey - ry, COL_BLACK);
        fLine(outer, ey - sc(74, es), inner, ey - sc(38, es), sc(10, es), c);
      }
      break;
    }
    case E_SAD: {  // aeussere obere Ecke nach unten + Sorgenbraue + Traene
      baseEye(ex, ey, c, ps, lidVal);
      if (lidVal > 0.40f) {
        int rx = sc(EYE_RX + 10, es), ry = sc(EYE_RY + 10, es);
        int outer = ex + side * rx, inner = ex - side * rx;
        fTri(outer, ey - sc(6, es), inner, ey - ry, outer, ey - ry, COL_BLACK);
        fLine(outer, ey - sc(44, es), inner, ey - sc(72, es), sc(9, es), c);
      }
      int ty2 = ey + sc(EYE_RY - 10, es) + (int)((now / 25) % 60);
      fEll(ex + side * sc(30, es), ty2, sc(8, es), sc(12, es), gfx->color565(90, 170, 255));
      break;
    }
    case E_LOVE: {  // pulsierende Herzaugen
      float hs = (44.0f + 4.0f * sinf(now / 160.0f)) * ies;
      fHeart(ex, ey, hs, gfx->color565(255, 75, 130));
      break;
    }
    case E_WINK:  // ein Auge zwinkert suess, das andere strahlt gross
      if (side == skepSide) fArc(ex, ey + sc(14, ies), sc(44, ies), sc(34, ies), 1.12f * PI, 1.88f * PI, sc(12, ies), c);
      else baseEye(ex, ey, c, ps * 1.05f, lidVal);
      break;
    case E_BLUSH: {  // verlegen mit Schweisstropfen
      baseEye(ex, ey, c, ps * 0.96f, lidVal);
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
        baseEye(ex, ey - sc(4, es), c, ps * 1.12f, lidVal);
        if (lidVal > 0.40f) fArc(ex, ey - sc(80, es), sc(32, es), sc(12, es), 1.15f * PI, 1.85f * PI, sc(7, es), c);
      } else {
        baseEye(ex, ey + sc(4, es), c, ps * 0.84f, lidVal);
        if (lidVal > 0.40f) fLine(ex - sc(26, es), ey - sc(56, es), ex + sc(26, es), ey - sc(56, es), sc(7, es), c);
      }
      break;
    }
    case E_LAUGH: {  // huepfende ^ ^ Lachaugen
      int bob = (int)(4.0f * sinf(now / 70.0f));
      fArc(ex, ey + sc(18, ies) + bob, sc(46, ies), sc(36, ies), 1.15f * PI, 1.85f * PI, sc(13, ies), c);
      break;
    }
    case E_SPARKLE: {  // funkelnde Glitzersterne im Auge
      baseEye(ex, ey, c, ps * 1.06f, lidVal);
      if (lidVal > 0.35f) {
        int sp = sc(14, es) + (int)(4.0f * sinf(now / 120.0f + side));
        fSparkle4(ex - sc(20, es), ey - sc(22, es), sp, COL_WHITE);
        fSparkle4(ex + sc(22, es), ey + sc(16, es), max(6, sp - sc(5, es)), COL_WHITE);
      }
      break;
    }
    case E_EXHAUSTED: {  // erschoepft (Akku <= 20%): schwere Lider, Augenringe, Schweisstropfen
      int sigh = (int)(3.0f * sinf(now / 750.0f));
      int eyS = ey + sc(6, es) + sigh;
      baseEye(ex, eyS, c, ps * 0.90f, lidVal);
      if (lidVal > 0.40f) {
        int hw = sc(68, es), hh = sc(100, es);
        int topInner = eyS - sc(8, es);
        int topOuter = eyS + sc(8, es);
        fRect(ex - hw, eyS - hh, ex + hw, eyS - sc(12, es), COL_BLACK);
        int outer = ex + side * hw, inner = ex - side * hw;
        fTri(inner, eyS - sc(14, es), outer, topOuter, outer, eyS - sc(14, es), COL_BLACK);
        fLine(inner + side * sc(8, es), topInner, outer - side * sc(6, es), topOuter, sc(7, es), c);
        fArc(ex, eyS + sc(54, es), sc(42, es), sc(14, es), 0.12f * PI, 0.88f * PI, sc(5, es), gfx->color565(95, 105, 128));
      }
      if (side == 1) {
        int dy = (int)((now / 45) % 24);
        uint16_t drop = gfx->color565(120, 210, 255);
        int dx = ex + sc(56, es), dy0 = eyS - sc(18, es) + dy;
        fCirc(dx, dy0 + sc(9, es), sc(7, es), drop);
        fTri(dx - sc(7, es), dy0 + sc(8, es), dx + sc(7, es), dy0 + sc(8, es), dx, dy0 - sc(7, es), drop);
      }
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
static void mouthExhausted(int mx, int my, uint16_t c) {  // erschoepfter Mund mit Hechel-Stoehnen
  fArc(mx, my + 24, 48, 22, 1.15f * PI, 1.85f * PI, 8, c);
  fEll(mx + 22, my + 12, 10, 12, c);
  fEll(mx + 22, my + 12, 4, 6, COL_BLACK);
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
    case E_EXHAUSTED:
      mouthExhausted(mx, my, c);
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
         e == E_ANGRY || e == E_SAD || e == E_BLUSH || e == E_CURIOUS || e == E_SPARKLE ||
         e == E_EXHAUSTED;
}

static Expr pickExpr() {  // gewichtete Auswahl (E_SPIRAL nur noch durch Schuetteln!)
  static const Expr list[] = {
    E_HAPPY, E_SURPRISED, E_SKEPTIC, E_SQUINT, E_STAR, E_SLEEPY, E_CROSS,
    E_ANGRY, E_SAD, E_LOVE, E_WINK, E_BLUSH, E_CURIOUS, E_LAUGH, E_SPARKLE
  };
  static const uint8_t w[] = {18, 8, 8, 5, 6, 5, 2, 3, 3, 8, 8, 6, 7, 6, 7};  // Summe 100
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
  bool joy = !lowBattMode && emotionsOn && (joyUntil != 0) && ((int32_t)(joyUntil - now) > 0);

  if (lowBattMode) {
    joyUntil = 0;
    wasJoy = false;
    swapPending = false;
    nxt = E_EXHAUSTED;
    if (cur != E_EXHAUSTED) cur = E_EXHAUSTED;
  } else if (!emotionsOn) {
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
      lid = 0.5f * (1.0f + cosf(p * PI));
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
      lid = 0.5f * (1.0f - cosf(p * PI));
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

  if (!lowBattMode && emotionsOn && !blinking && !joy && (int32_t)(now - exprUntil) >= 0) {  // naechster Ausdruck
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
    gx += (tx - gx) * 0.11f;
    gy += (ty - gy) * 0.11f;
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
  float curLid = blinking ? lid : 1.0f;
  drawEye(-1, exL, ey, now, es, curLid);
  drawEye(+1, exR, ey, now, es, curLid);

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

  if (mouthOn) drawMouthFor(CX + (int)(gx * 0.60f), MOUTH_Y + (int)(gy * 0.40f), eyeColor());
  drawAccessory(now, ey, exL, exR, es);
  if (lowBattMode) {
    uint16_t redC = gfx->color565(245, 70, 75);
    uint16_t darkBg = gfx->color565(48, 18, 22);
    gfx->fillRoundRect(CX - 54, 376, 108, 30, 10, darkBg);
    gfx->drawRoundRect(CX - 54, 376, 108, 30, 10, redC);
    gfx->drawRect(CX - 42, 384, 24, 14, redC);
    gfx->fillRect(CX - 18, 387, 3, 8, redC);
    gfx->fillRect(CX - 40, 386, 5, 10, redC);
    char bbuf[10];
    snprintf(bbuf, sizeof(bbuf), "%d%%", (int)battPct);
    gfx->setTextSize(2);
    gfx->setTextColor(redC);
    gfx->setCursor(CX - 8, 384);
    gfx->print(bbuf);
  }
}

static int isoWeekNumber(const struct tm &ti) {
  int dow = (ti.tm_wday + 6) % 7;  // Mo=0 .. So=6
  struct tm thuTm = ti;
  thuTm.tm_hour = 12;
  thuTm.tm_min = 0;
  thuTm.tm_sec = 0;
  thuTm.tm_isdst = -1;
  thuTm.tm_mday += (3 - dow);
  time_t tThu = mktime(&thuTm);
  if (tThu <= 0) return 1;
  struct tm thu;
  localtime_r(&tThu, &thu);
  return (thu.tm_yday / 7) + 1;
}

static void drawDayOverlay(uint32_t now) {
  (void)now;
  uint16_t accent = eyeColor();
  uint16_t hdrBg = gfx->color565(215, 58, 68);
  uint16_t paperBg = gfx->color565(22, 26, 35);

  fCirc(CX, CY, 224, paperBg);
  for (int r = 221; r <= 225; r++) gfx->drawCircle(CX, CY, r, accent);

  fRect(CX - 104, 36, CX + 104, 92, hdrBg);
  fCirc(CX - 58, 48, 5, COL_WHITE);
  fCirc(CX + 58, 48, 5, COL_WHITE);

  struct tm ti;
  if (getLocalTm(ti)) {
    char buf[36];
    snprintf(buf, sizeof(buf), "%s %d", tr(MON_FULL[ti.tm_mon % 12], MON_FULL_EN[ti.tm_mon % 12]), ti.tm_year + 1900);
    drawCentered(buf, 2, 66, COL_WHITE);
    drawCentered(tr(WD_FULL[ti.tm_wday % 7], WD_FULL_EN[ti.tm_wday % 7]), 3, 114, accent);

    snprintf(buf, sizeof(buf), "%d", ti.tm_mday);
    drawCentered(buf, 12, 158, COL_WHITE);

    fRect(96, 278, 370, 279, gfx->color565(64, 76, 98));
    snprintf(buf, sizeof(buf), tr("KW %02d  |  %02d:%02d Uhr", "WK %02d  |  %02d:%02d"), isoWeekNumber(ti), ti.tm_hour, ti.tm_min);
    drawCentered(buf, 2, 298, COL_WHITE);

    int yr = ti.tm_year + 1900;
    bool leap = ((yr % 4 == 0 && yr % 100 != 0) || (yr % 400 == 0));
    snprintf(buf, sizeof(buf), tr("Tag %d / %d", "Day %d / %d"), ti.tm_yday + 1, leap ? 366 : 365);
    drawCentered(buf, 2, 330, COL_GREY);
  } else {
    drawCentered(tr("AKTUELLER TAG", "TODAY"), 2, 66, COL_WHITE);
    drawCentered("--", 10, 168, COL_WHITE);
    drawCentered(tr("Zeit via Handy-App senden", "Send time via phone app"), 2, 298, COL_GREY);
  }
  drawCentered(tr("Tippen zum Schlie\303\237en", "Tap to close"), 2, 378, COL_GREY);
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
  statusMsg = tr("Zeit synchronisiert!", "Time synced!");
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
  String j = "{\"dev\":\"buddygo\",\"shape\":" + String(eyeShape) + ",\"mouth\":" + String(mouthSel) +
             ",\"col\":" + String(colIdx) + ",\"ccol\":\"" + String(ccBuf) +
             "\",\"page\":" + String(page) +
             ",\"bt\":" + String(btEnabled ? 1 : 0) + ",\"time\":" + String(hasValidTime() ? 1 : 0) +
             ",\"emo\":" + String(emotionsOn ? 1 : 0) + ",\"mon\":" + String(mouthOn ? 1 : 0) +
             ",\"bri\":" + String(briLevel) +
             ",\"xp\":" + String(qXp) + ",\"lvl\":" + String(questLevel()) +
             ",\"qd\":" + String(isQuestDone(0) ? 1 : 0) + ",\"qw\":" + String(isQuestDone(1) ? 1 : 0) +
             ",\"qm\":" + String(isQuestDone(2) ? 1 : 0) + ",\"qtot\":" + String(qDoneD + qDoneW + qDoneM) +
             ",\"qstr\":" + String(qStreak) + ",\"qbdg\":" + String(qBadges) +
             ",\"qach\":" + String(achUnlockedCount()) + ",\"qd3\":" + String(dailyDoneCount()) +
             ",\"acc\":" + String(accIdx) +
             ",\"bat\":" + String(battPresent ? (int)battPct : -1) + ",\"lang\":" + String(lang) + "}";
  bleStateChar->setValue((uint8_t *)j.c_str(), j.length());
  if (bleConnected && btEnabled) bleStateChar->notify();
}

// ---------------------------------------------------- Akku-Verwaltung (AXP2101 PMIC ueber I2C 0x34)
static bool axpReadReg(uint8_t reg, uint8_t &val) {
  Wire.beginTransmission(AXP2101_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)AXP2101_ADDR, (size_t)1) != 1) return false;
  val = (uint8_t)Wire.read();
  return true;
}

static void axpWriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(AXP2101_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

static void initPMU() {
  uint8_t v = 0;
  if (!axpReadReg(0x00, v)) { pmuOk = false; return; }
  pmuOk = true;
  if (axpReadReg(0x68, v)) axpWriteReg(0x68, v | 0x01);  // Battery-Detection aktivieren
  if (axpReadReg(0x18, v)) axpWriteReg(0x18, v | 0x08);  // Fuel-Gauge (E-Gauge) aktivieren
  if (axpReadReg(0x30, v)) axpWriteReg(0x30, v | 0x01);  // VBAT ADC aktivieren
}

static void pollBattery(uint32_t now) {
  static uint32_t lastBatPoll = 0;
  if (!pmuOk) return;
  if (lastBatPoll != 0 && (now - lastBatPoll < 3000)) return;
  lastBatPoll = now;

  uint8_t st1 = 0, st2 = 0, vh = 0, vl = 0, pct = 0;
  if (!axpReadReg(0x00, st1)) return;
  axpReadReg(0x01, st2);
  bool hasVh = axpReadReg(0x34, vh);
  bool hasVl = axpReadReg(0x35, vl);
  bool hasPct = axpReadReg(0xA4, pct);

  uint16_t rawMv = (hasVh && hasVl) ? (uint16_t)(((uint16_t)(vh & 0x3F) << 8) | vl) : 0;
  bool connBit = (st1 & 0x08) != 0;
  bool present = connBit && (rawMv >= 2500 && rawMv <= 4500) && hasPct && (pct <= 100);

  uint8_t prevPct = battPct;
  bool prevPres = battPresent;
  battPresent = present;
  battMv = rawMv;
  battCharging = ((st2 & 0x60) == 0x20);
  if (present) {
    battPct = pct;
    if (pct <= 20) {
      if (lowBattHits < 3) lowBattHits++;
      if (lowBattHits >= 2 && !lowBattMode) {
        lowBattMode = true;
        cur = nxt = E_EXHAUSTED;
        swapPending = false;
        joyUntil = 0;
        updateBleStateChar();
      }
    } else {
      lowBattHits = 0;
      if (lowBattMode && pct >= 23) {
        lowBattMode = false;
        cur = nxt = E_NEUTRAL;
        swapPending = false;
        updateBleStateChar();
      }
    }
  } else {
    battPct = 100;
    lowBattHits = 0;
    if (lowBattMode) {
      lowBattMode = false;
      cur = nxt = E_NEUTRAL;
      swapPending = false;
      updateBleStateChar();
    }
  }
  if (prevPres != battPresent || (present && abs((int)prevPct - (int)battPct) >= 2)) {
    updateBleStateChar();
  }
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
  BLEDevice::init("BuddyGo");
  BLEDevice::setMTU(517);
#if defined(CONFIG_BLUEDROID_ENABLED)
  BLESecurity *sec = new BLESecurity();
  sec->setAuthenticationMode(ESP_LE_AUTH_BOND);
  sec->setCapability(ESP_IO_CAP_NONE);
  sec->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
#endif
  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new BuddyServerCallbacks());
  BLEService *svc = bleServer->createService(BLE_SVC_UUID);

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

static void applyBleCommand(const String &kv, uint32_t now) {
  int eq = kv.indexOf('=');
  if (eq <= 0) return;
  String k = kv.substring(0, eq);
  String v = kv.substring(eq + 1);
  k.trim();
  v.trim();
  if (k == "lang") {
    lang = (v.toInt() == 1) ? 1 : 0;
    prefs.putUChar("lang", lang);
    langSetupActive = false;
  } else if (k == "shape") {
    eyeShape = constrain(v.toInt(), 0, SHAPE_N - 1);
    prefs.putUChar("shape", eyeShape);
  } else if (k == "mouth") {
    mouthSel = constrain(v.toInt(), 0, MOUTH_N - 1);
    prefs.putUChar("mouth", mouthSel);
  } else if (k == "col") {
    int ci = v.toInt();
    if (ci >= 0 && ci < PAL_N) { colIdx = (uint8_t)ci; prefs.putUChar("col", colIdx); }
    else if (ci >= SPEC_COL_BASE && isSpecColUnlocked((uint8_t)ci)) { colIdx = (uint8_t)ci; prefs.putUChar("col", colIdx); }
  } else if (k == "color") {
    if (v.length() >= 7 && v[0] == '#') {
      customCol = strtoul(v.c_str() + 1, nullptr, 16) & 0xFFFFFF;
      colIdx = PAL_N;
      prefs.putUInt("ccol", customCol);
      prefs.putUChar("col", colIdx);
    }
  } else if (k == "page") {
    page = constrain(v.toInt(), 0, P_COUNT - 1);
    if (page < MAIN_PAGE_N) prevMainPage = page;
    setPage = 0;
  } else if (k == "goeyes") {
    page = P_EYES;
    prevMainPage = P_EYES;
    setPage = 0;
  } else if (k == "goquest") {
    page = P_DAILY;
    prevMainPage = P_DAILY;
    questConfirmActive = false;
    setPage = 0;
  } else if (k == "qtab") {
    int qt = constrain((int)v.toInt(), 0, 3);
    page = (uint8_t)(P_DAILY + qt);
    prevMainPage = page;
    questConfirmActive = false;
    setPage = 0;
  } else if (k == "qdone") {
    completeQuestSlot((uint8_t)constrain((int)v.toInt(), 0, 2), 0, now);
  } else if (k == "qskip") {
    uint8_t qt = (uint8_t)constrain((int)v.toInt(), 0, 2);
    swapQuestSlot(qt, 0);
    page = (uint8_t)(P_DAILY + qt);
    prevMainPage = page;
    questConfirmActive = false;
    setPage = 0;
  } else if (k == "acc") {
    uint8_t a = (uint8_t)v.toInt();
    if (isAccUnlocked(a)) { accIdx = a; prefs.putUChar("acc", accIdx); }
  } else if (k == "expr") {
    if (emotionsOn && !lowBattMode) {
      page = P_EYES;
      showExpr((Expr)constrain(v.toInt(), 1, E_COUNT - 1), now);
    }
  } else if (k == "emo") {
    emotionsOn = (v.toInt() != 0);
    prefs.putBool("emo", emotionsOn);
    if (!emotionsOn) { cur = nxt = E_NEUTRAL; joyUntil = 0; swapPending = false; }
  } else if (k == "mon") {
    mouthOn = (v.toInt() != 0);
    prefs.putBool("mon", mouthOn);
  } else if (k == "gaze") {
    int dir = v.toInt();
    tx = (dir < 0) ? -42.0f : (dir > 0 ? 42.0f : 0.0f);
    ty = 0.0f;
    nextGaze = now + 2600;
  } else if (k == "bri") {
    briLevel = constrain((int)v.toInt(), 0, 2);
    prefs.putUChar("bri", briLevel);
    panel->setBrightness(BRI_VALS[briLevel]);
  } else if (k == "time") {
    setTimeFromString(v, now);
  }
}

static void processBlePending(uint32_t now) {
  if (bleNeedRestartAdv && btEnabled && !bleConnected && (int32_t)(now - bleAdvT0) >= 0) {
    bleNeedRestartAdv = false;
    if (bleInited) BLEDevice::startAdvertising();
  }
  if (bleConnected && btEnabled && (now - lastBleKeepalive >= 8000)) {
    lastBleKeepalive = now;
    updateBleStateChar();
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
  int tw1 = textVisualLen(topLbl) * 6;
  drawTextDE(x + (w - tw1) / 2, y + 9, topLbl, 1, gfx->color565(165, 175, 190));
  int tw2 = textVisualLen(valLbl) * 12;
  drawTextDE(x + (w - tw2) / 2, y + 27, valLbl, 2, COL_WHITE);
}

static void drawMiniFlag(int x, int y, int w, int h, bool isEN) {
  if (!isEN) {
    int sh = h / 3;
    gfx->fillRect(x, y, w, sh, COL_BLACK);
    gfx->fillRect(x, y + sh, w, sh, gfx->color565(220, 42, 42));
    gfx->fillRect(x, y + sh * 2, w, h - sh * 2, gfx->color565(255, 204, 0));
  } else {
    gfx->fillRect(x, y, w, h, gfx->color565(18, 48, 128));
    gfx->fillRect(x + w / 2 - 6, y, 12, h, COL_WHITE);
    gfx->fillRect(x, y + h / 2 - 6, w, 12, COL_WHITE);
    gfx->fillRect(x + w / 2 - 3, y, 6, h, gfx->color565(215, 36, 46));
    gfx->fillRect(x, y + h / 2 - 3, w, 6, gfx->color565(215, 36, 46));
  }
  gfx->drawRect(x, y, w, h, COL_WHITE);
}

static void drawLangPicker() {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(24, 30, 42);
  gfx->drawCircle(CX, CY, 224, accent);
  gfx->drawCircle(CX, CY, 221, accent);
  drawCentered("SPRACHE / LANGUAGE", 2, 66, accent);
  drawCentered("Bitte w\303\244hlen / Choose", 2, 98, COL_WHITE);

  gfx->fillRoundRect(68, 148, 330, 84, 16, cardBg);
  gfx->drawRoundRect(68, 148, 330, 84, 16, accent);
  drawMiniFlag(92, 168, 66, 44, false);
  drawTextDE(184, 178, "DEUTSCH", 3, COL_WHITE);

  gfx->fillRoundRect(68, 252, 330, 84, 16, cardBg);
  gfx->drawRoundRect(68, 252, 330, 84, 16, accent);
  drawMiniFlag(92, 272, 66, 44, true);
  drawTextDE(184, 282, "ENGLISH", 3, COL_WHITE);

  drawCentered("Im Men\303\274 \303\244nderbar", 2, 360, COL_GREY);
  drawCentered("Changeable in Menu", 2, 386, COL_GREY);
}

static void handleLangPickerTap(int x, int y) {
  if (hitRect(x, y, 58, 140, 350, 100)) {
    lang = 0;
    prefs.putUChar("lang", lang);
    langSetupActive = false;
    updateBleStateChar();
  } else if (hitRect(x, y, 58, 244, 350, 100)) {
    lang = 1;
    prefs.putUChar("lang", lang);
    langSetupActive = false;
    updateBleStateChar();
  }
}

static void drawSettingsPage(uint32_t now) {
  uint16_t accent = eyeColor();
  uint16_t cardBg = gfx->color565(26, 31, 40);
  uint16_t cardBd = gfx->color565(64, 74, 90);
  uint16_t greenBd = gfx->color565(70, 220, 140);

  if (setPage == 0) {
    drawCentered(tr("QUESTBUDDY MEN\303\234 1/2", "QUESTBUDDY MENU 1/2"), 2, 42, accent);

    const char *btLbl = !btEnabled ? tr("BT: Aus", "BT: Off") : (bleConnected ? tr("BT: Verbunden", "BT: Connected") : tr("BT: Bereit (BuddyGo)", "BT: Ready (BuddyGo)"));
    drawBtn(73, 82, 320, 54, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

    const char *onLbl = tr("An", "On");
    const char *offLbl = tr("Aus", "Off");
    drawTwoLineBtn(58, 148, 170, 54, cardBg, emotionsOn ? greenBd : cardBd, tr("EMOTIONEN", "EMOTIONS"), emotionsOn ? onLbl : offLbl);
    drawTwoLineBtn(238, 148, 170, 54, cardBg, mouthOn ? greenBd : cardBd, tr("MUND", "MOUTH"), mouthOn ? onLbl : offLbl);

    drawTwoLineBtn(58, 214, 170, 54, cardBg, accent, tr("SPRACHE", "LANGUAGE"), (lang == 1) ? "English" : "Deutsch");
    drawTwoLineBtn(238, 214, 170, 54, cardBg, accent, tr("HELLIGKEIT", "BRIGHTNESS"), tr(BRI_LABELS[briLevel], BRI_LABELS_EN[briLevel]));

    drawBtn(123, 282, 220, 50, cardBg, accent, tr("Aussehen >", "Look >"), 2, COL_WHITE);

    if (statusMsg.length() && (int32_t)(statusMsgUntil - now) > 0) {
      drawCentered(statusMsg.c_str(), 2, 350, accent);
    } else if (battPresent) {
      char bmsg[32];
      snprintf(bmsg, sizeof(bmsg), battCharging ? tr("Akku: %d%% (l\303\244dt)", "Batt: %d%% (chg)") : tr("Akku: %d%%", "Batt: %d%%"), (int)battPct);
      drawCentered(bmsg, 2, 350, lowBattMode ? gfx->color565(245, 70, 75) : accent);
    } else {
      drawCentered(hasValidTime() ? tr("Zeit: Synchron", "Time: Synced") : tr("Offline-Quests aktiv", "Offline quests active"), 2, 350, COL_GREY);
    }
    drawCentered(tr("^ Aussehen | v Zur\303\274ck", "^ Look | v Back"), 2, 382, COL_GREY);
  } else {
    drawCentered(tr("AUSSEHEN 2/2", "LOOK 2/2"), 2, 42, accent);

    drawTwoLineBtn(63, 106, 164, 64, cardBg, cardBd, tr("AUGENFORM", "EYE SHAPE"), tr(SHAPE_NAMES[eyeShape], SHAPE_NAMES_EN[eyeShape]));
    gfx->fillRoundRect(239, 106, 164, 64, 10, cardBg);
    gfx->drawRoundRect(239, 106, 164, 64, 10, cardBd);
    const char *cl = tr("FARBE", "COLOR");
    drawTextDE(239 + (164 - textVisualLen(cl) * 6) / 2, 115, cl, 1, gfx->color565(165, 175, 190));
    fCirc(239 + 82, 148, 12, accent);
    gfx->drawCircle(239 + 82, 148, 13, COL_WHITE);

    drawTwoLineBtn(63, 186, 164, 64, cardBg, cardBd, tr("MUND-FORM", "MOUTH"), tr(MOUTH_LABELS[mouthSel], MOUTH_LABELS_EN[mouthSel]));
    drawTwoLineBtn(239, 186, 164, 64, cardBg, accIdx ? accent : cardBd, "EXTRA", tr(ACC_NAMES[accIdx], ACC_NAMES_EN[accIdx]));

    drawBtn(123, 280, 220, 52, cardBg, accent, tr("< Zur\303\274ck (1/2)", "< Back (1/2)"), 2, COL_WHITE);
    drawCentered(tr("v Seite 1 | ^ Zur\303\274ck", "v Page 1 | ^ Back"), 2, 382, COL_GREY);
  }
}

static void handleSettingsTap(int x, int y, uint32_t now) {
  (void)now;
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
      lang = (lang == 0) ? 1 : 0;
      prefs.putUChar("lang", lang);
      updateBleStateChar();
    } else if (hitRect(x, y, 238, 214, 170, 54)) {
      briLevel = (briLevel + 1) % 3;
      prefs.putUChar("bri", briLevel);
      panel->setBrightness(BRI_VALS[briLevel]);
      updateBleStateChar();
    } else if (hitRect(x, y, 123, 282, 220, 50)) {
      setPage = 1;
    }
  } else {
    if (hitRect(x, y, 63, 106, 164, 64)) {
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 106, 164, 64)) {
      colIdx = nextUnlockedColor(colIdx);
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 63, 186, 164, 64)) {
      mouthSel = (mouthSel + 1) % MOUTH_N;
      prefs.putUChar("mouth", mouthSel);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 186, 164, 64)) {
      accIdx = nextUnlockedAcc(accIdx);
      prefs.putUChar("acc", accIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 123, 280, 220, 52)) {
      setPage = 0;
    }
  }
}

// ---------------------------------------------------- Beruehrung
static void handleTouch(uint32_t now) {
  static uint32_t lastPoll = 0, lastSeen = 0, t0 = 0;
  static uint8_t missCnt = 2;
  static bool down = false;
  static int sx = 0, sy = 0, mx = 0, my = 0, sxL = 0, syL = 0;
  if (now - lastPoll < 25) return;
  lastPoll = now;

  if (touchOk) {
    TouchPoints tp = touch.getTouchPoints();
    if (tp.hasPoints()) {
      const TouchPoint &p = tp.getPoint(0);
      lastSeen = now;
      missCnt = 0;
      mx = p.x;
      my = p.y;
    } else if (missCnt < 2) {
      missCnt++;
    }
  }
  bool pressed = (missCnt < 2);

  if (pressed) {
    int lx = mx, ly = my;
    touchToLogical(lx, ly);
    lxLog = lx;
    lyLog = ly;
    if (!down) { down = true; t0 = now; sx = mx; sy = my; sxL = lx; syL = ly; }
    touching = true;
    if (!dayOverlayActive && !lowBattMode && emotionsOn && page == P_EYES && now - t0 >= 250) joyUntil = now + 2000;
  } else {
    touching = false;
  }

  if (!pressed && down) {
    down = false;
    uint32_t dur = (lastSeen >= t0) ? (lastSeen - t0) : 0;
    int moved = abs(mx - sx) + abs(my - sy);
    int dxl = lxLog - sxL, dyl = lyLog - syL;
    int ax = abs(dxl), ay = abs(dyl);

    if (langSetupActive) {
      if (dur < 550 && abs(dxl) < 55 && abs(dyl) < 55) handleLangPickerTap(lxLog, lyLog);
      lastGlobalTap = 0;
      return;
    }

    if ((int32_t)(questCelebUntil - now) > 0) {
      questCelebUntil = 0;
      lastGlobalTap = 0;
      return;
    }

    if (dayOverlayActive) {
      if ((now - dayOverlayAt) > 350) dayOverlayActive = false;
      lastGlobalTap = 0;
      return;
    }

    if (questConfirmActive) {
      lastGlobalTap = 0;
      if (ax >= ay && ax > 90 && dur < 800) {
        questConfirmActive = false;
      } else if (dur < 450 && moved < 55) {
        handleQuestConfirmTap(lxLog, lyLog, now);
      }
      return;
    }

    if (ay > ax && ay > 70 && dur < 800) {  // vertikales Wischen: Einstellungen
      lastGlobalTap = 0;
      if (page == P_SETTINGS) {
        if (dyl < 0) {
          if (setPage == 0) setPage = 1;
          else { page = prevMainPage; setPage = 0; updateBleStateChar(); }
        } else {
          if (setPage == 1) setPage = 0;
          else { page = prevMainPage; setPage = 0; updateBleStateChar(); }
        }
      } else {
        prevMainPage = page;
        page = P_SETTINGS;
        setPage = 0;
        joyUntil = 0;
        updateBleStateChar();
      }
      return;
    }

    if (ax >= ay && ax > 90 && dur < 800) {  // horizontales Wischen: Augen <-> Tag <-> Woche <-> Monat <-> Erfolge
      lastGlobalTap = 0;
      if (page == P_SETTINGS) {
        page = prevMainPage;
      } else {
        page = (uint8_t)((page + (dxl < 0 ? 1 : MAIN_PAGE_N - 1)) % MAIN_PAGE_N);
        prevMainPage = page;
      }
      setPage = 0;
      joyUntil = 0;
      updateBleStateChar();
      return;
    }

    // Doppeltippen auf Augen/Einstellungen/Erfolgen -> Aktueller Tag Overlay
    bool isShortTap = (dur < 450 && moved < 55);
    bool allowDoubleTap = (page == P_EYES || page == P_SETTINGS || page == P_ACHIEV);
    if (allowDoubleTap && isShortTap && lastGlobalTap > 0 && t0 >= lastGlobalTap && (t0 - lastGlobalTap) <= 650 && lastTapPage == page) {
      lastGlobalTap = 0;
      dayOverlayActive = true;
      dayOverlayAt = now;
      joyUntil = 0;
      return;
    }

    if (allowDoubleTap && isShortTap) {
      lastGlobalTap = lastSeen;
      lastTapPage = page;
    } else {
      lastGlobalTap = 0;
    }

    if (page == P_DAILY || page == P_WEEKLY || page == P_MONTHLY || page == P_ACHIEV) {
      if (dur < 450 && moved < 55) handleQuestPageTap(lxLog, lyLog, now);
    } else if (page == P_SETTINGS) {
      if (dur < 450 && moved < 55) handleSettingsTap(lxLog, lyLog, now);
    } else if (dur < 380 && moved < 45 && page == P_EYES) {
      if (emotionsOn && !lowBattMode) {
        static const Expr react[] = {E_WINK, E_CURIOUS, E_SURPRISED, E_SPARKLE, E_LAUGH, E_BLUSH, E_LOVE};
        Expr pick = react[random(sizeof(react) / sizeof(react[0]))];
        showExpr(pick, now, 3200, (lxLog < CX) ? -1 : 1);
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
    if (langSetupActive && d > 30 && d <= 900) {
      lang = 0;
      prefs.putUChar("lang", 0);
      langSetupActive = false;
      updateBleStateChar();
      return;
    }
    if (d > 3000) {
      rotK = (rotK + 1) & 3;
      prefs.putUChar("rot", rotK);
      delay(100);
      ESP.restart();
    } else if (d > 900) {
      colIdx = nextUnlockedColor(colIdx);
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (d > 30) {
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    }
  }
}

// ---------------------------------------------------- Onboard IMU (QMI8658) Schuettel-Erkennung
static bool imuOk = false;
static uint8_t imuAddr = 0x6B;

static bool imuWriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(imuAddr);
  Wire.write(reg);
  Wire.write(val);
  return (Wire.endTransmission() == 0);
}

static bool imuReadReg(uint8_t reg, uint8_t &out) {
  Wire.beginTransmission(imuAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)imuAddr, (size_t)1) != 1) return false;
  out = Wire.read();
  return true;
}

static void initIMU() {
  static const uint8_t ADDRS[2] = {0x6B, 0x6A};
  for (int i = 0; i < 2; i++) {
    imuAddr = ADDRS[i];
    uint8_t id = 0;
    if (imuReadReg(0x00, id) && id == 0x05) {
      if (imuWriteReg(0x02, 0x60) &&  // CTRL1: Auto-Increment fuer Burst-Reads
          imuWriteReg(0x03, 0x23) &&  // CTRL2: Accel +/-8g (4096 LSB/g), 250 Hz ODR
          imuWriteReg(0x08, 0x01)) {  // CTRL7: Beschleunigungssensor aktiv
        imuOk = true;
        Serial.println("QMI8658 IMU bereit");
        return;
      }
    }
  }
  imuOk = false;
  Serial.println("QMI8658 IMU nicht gefunden");
}

static void pollShakeImu(uint32_t now) {
  static uint32_t lastPoll = 0, lastPeakAt = 0, windowStart = 0, lastShakeAt = 0;
  static float prevAx = 0.0f, prevAy = 0.0f, prevAz = 1.0f;
  static bool hasPrev = false;
  static uint8_t peaks = 0;

  if (!imuOk || (now - lastPoll < 30)) return;
  lastPoll = now;

  Wire.beginTransmission(imuAddr);
  Wire.write((uint8_t)0x35);  // AX_L .. AZ_H
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom((uint8_t)imuAddr, (size_t)6) != 6) return;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = Wire.read();

  int16_t rawX = (int16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
  int16_t rawY = (int16_t)((uint16_t)b[2] | ((uint16_t)b[3] << 8));
  int16_t rawZ = (int16_t)((uint16_t)b[4] | ((uint16_t)b[5] << 8));
  float ax = rawX / 4096.0f;
  float ay = rawY / 4096.0f;
  float az = rawZ / 4096.0f;

  if (!hasPrev) {
    prevAx = ax; prevAy = ay; prevAz = az;
    hasPrev = true;
    return;
  }

  float jerk = fabsf(ax - prevAx) + fabsf(ay - prevAy) + fabsf(az - prevAz);
  float dev = fabsf(sqrtf(ax * ax + ay * ay + az * az) - 1.0f);
  prevAx = ax; prevAy = ay; prevAz = az;

  if (peaks > 0 && (now - windowStart) > 700) peaks = 0;

  if ((jerk > 1.45f || dev > 1.05f) && (now - lastPeakAt) > 80) {
    lastPeakAt = now;
    if (peaks == 0) windowStart = now;
    peaks++;
    if (peaks >= 3 && (lastShakeAt == 0 || (now - lastShakeAt) > 4500)) {
      peaks = 0;
      lastShakeAt = now;
      if (page == P_EYES && emotionsOn && !lowBattMode && !langSetupActive &&
          !dayOverlayActive && !questConfirmActive) {
        cur = E_SPIRAL;
        nxt = E_NEUTRAL;
        swapPending = false;
        blinking = false;
        lid = 1.0f;
        joyUntil = 0;
        exprUntil = now + 3800;
      }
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
  prefs.begin("buddygo", false);
  rotK = prefs.getUChar("rot", 1) & 3;
  uint8_t savedLang = prefs.getUChar("lang", 255);
  if (savedLang > 1) { lang = 0; langSetupActive = true; }
  else { lang = savedLang; langSetupActive = false; }
  loadQuestState();
  colIdx = prefs.getUChar("col", 0);
  if (colIdx > PAL_N && !isSpecColUnlocked(colIdx)) colIdx = 0;
  customCol = prefs.getUInt("ccol", 0x33CCFF);
  eyeShape = prefs.getUChar("shape", 0) % SHAPE_N;
  mouthSel = prefs.getUChar("mouth", 0) % MOUTH_N;
  briLevel = constrain((int)prefs.getUChar("bri", 2), 0, 2);
  btEnabled = prefs.getBool("bt", true);
  emotionsOn = prefs.getBool("emo", true);
  mouthOn = prefs.getBool("mon", false);

  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);
  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(BRI_VALS[briLevel]);
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  initPMU();
  initIMU();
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
  pollBattery(now);
  pollShakeImu(now);
  handleButton(now);
  handleTouch(now);

  if (dayOverlayActive && (now - dayOverlayAt > 30000)) dayOverlayActive = false;

  if (now - lastFrame < 20) return;
  lastFrame = now;
  update(now);
  gfx->fillScreen(COL_BLACK);
  if (langSetupActive) drawLangPicker();
  else if ((int32_t)(questCelebUntil - now) > 0) drawQuestCelebOverlay(now);
  else if (dayOverlayActive) drawDayOverlay(now);
  else if (questConfirmActive) drawQuestConfirmOverlay();
  else if (page == P_DAILY) drawDailyPage(now);
  else if (page == P_WEEKLY) drawSingleQuestPage(1);
  else if (page == P_MONTHLY) drawSingleQuestPage(2);
  else if (page == P_ACHIEV) drawAchievPage(now);
  else if (page == P_SETTINGS) drawSettingsPage(now);
  else drawEyesPage(now);
  gfx->flush();
}

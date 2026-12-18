// ===================================================================
//  BuddyGo - Firmware Stufe 1: Augen & Cozy-RPG Quests (Unterwegs-Edition)
//  Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (CO5300, 466x466, QSPI)
//  Pins laut Waveshare Hardware Reference.
//
//  Bedienung am BuddyGo
//   Streicheln (Augen-Seite)                  = Freude (wenn Emotionen An & Akku > 20%)
//   Kurzes Antippen (Augen-Seite)             = Reaktion
//   Doppeltippen (egal wo)                    = Aktueller Tag (Kalenderblatt-Overlay)
//   Wischen links/rechts                      = Seite wechseln (Augen <-> Quests)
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
  E_EXHAUSTED, E_COUNT
};
enum Page { P_EYES, P_QUEST, P_SETTINGS, P_COUNT };
static const int SHAPE_N = 4;   // Oval, Kreis, Kapsel, Katze
static const int MOUTH_N = 7;   // Katze, Fledermaus, Laecheln, Grinsen, Zunge, Staunen, Flach
static const char *SHAPE_NAMES[SHAPE_N] = {"Oval", "Kreis", "Kapsel", "Katze"};
static const char *MOUTH_LABELS[MOUTH_N] = {"Katze", "Fledermaus", "Laecheln", "Grinsen", "Zunge", "Staunen", "Flach"};

// ---------------------------------------------------- Zustand
Preferences prefs;
static uint8_t rotK = 1;        // Drehung 0..3 (je 90 Grad)
static uint8_t colIdx = 0, eyeShape = 0, mouthSel = 0;
static uint32_t customCol = 0x33CCFF;
static uint8_t page = P_EYES, setPage = 0, prevMainPage = P_EYES;
static uint8_t briLevel = 2;    // 0=Eco(90), 1=Mittel(165), 2=Hell(255)
static const uint8_t BRI_VALS[3] = {90, 165, 255};
static const char *BRI_LABELS[3] = {"Eco", "Mittel", "Hell"};
static const int MAIN_PAGE_N = 2;  // Augen, Quests (Einstellungen ueber Hoch/Runter)
static Expr cur = E_NEUTRAL, nxt = E_NEUTRAL;
static bool blinking = false, swapPending = false, keepSide = false, touchOk = false, touching = false;
static bool rtcOk = false;
static bool pmuOk = false, battPresent = false, battCharging = false, lowBattMode = false;
static uint8_t battPct = 100, lowBattHits = 0;
static uint16_t battMv = 0;
static bool dayOverlayActive = false;
static uint32_t dayOverlayAt = 0, lastGlobalTap = 0;
static uint8_t lastTapPage = P_EYES;
static const char *MON_FULL[12] = {"JANUAR", "FEBRUAR", "MAERZ", "APRIL", "MAI", "JUNI", "JULI", "AUGUST", "SEPTEMBER", "OKTOBER", "NOVEMBER", "DEZEMBER"};
static const char *WD_FULL[7] = {"SONNTAG", "MONTAG", "DIENSTAG", "MITTWOCH", "DONNERSTAG", "FREITAG", "SAMSTAG"};
static bool emotionsOn = true, mouthOn = false, pupilOn = false;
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
static const int SPEC_COL_BASE = PAL_N + 1;  // 6=Gold, 7=Polarlicht, 8=Regenbogen
static const int SPEC_COL_N = 3;
static const int ACC_N = 5;                  // 0=Keins, 1=Krone, 2=Herzen, 3=Blume, 4=Halo
static const int LVL_N = 10;
static const int BADGE_N = 6;
static const uint32_t LVL_XP[LVL_N] = {0, 20, 60, 110, 170, 240, 320, 410, 510, 620};
static const char *LVL_TITLES[LVL_N] = {
  "Neugieriger Funken", "Alltags-Entdecker", "Sonnen-Sammler", "Herzens-Wanderer", "Freude-Schenker",
  "Gluecks-Finder", "Licht-Bringer", "Seelen-Freund", "Welten-Laechler", "Buddy-Legende"
};
static const char *ACC_NAMES[ACC_N] = {"Keins", "Krone", "Herzen", "Blume", "Halo"};
static const uint8_t ACC_REQ_LVL[ACC_N] = {1, 2, 3, 5, 7};
static const char *SPEC_COL_NAMES[SPEC_COL_N] = {"Gold", "Polarlicht", "Regenbogen"};
static const uint8_t SPEC_COL_REQ[SPEC_COL_N] = {2, 4, 6};
static const char *BADGE_NAMES[BADGE_N] = {"Start", "Woche", "Monat", "5x", "3 Tage", "Herz"};

static uint32_t qXp = 0;
static uint16_t qDoneD = 0, qDoneW = 0, qDoneM = 0, qStreak = 0;
static uint16_t qOffD = 0, qOffW = 0, qOffM = 0;
static uint16_t qSkipD = 0, qSkipW = 0, qSkipM = 0;
static uint8_t qBadges = 0, accIdx = 0, questTab = 0;
static int32_t qLastD = 0, qLastW = 0, qLastM = 0;
static uint32_t questCelebUntil = 0;
static int questCelebXp = 0;
static bool questCelebLvlUp = false;
static char questCelebNote[36] = "";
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
  "Stell dich fuer 3 Minuten ans offene Fenster und atme tief durch.",
  "Lauf eine kleine Extrarunde um den Block ohne Ziel.",
  "Mach einen kurzen Spaziergang und achte nur auf Geraeusche.",
  "Streck dich direkt nach dem Aufstehen einmal bis in die Zehen.",
  "Geh heute in der Pause kurz vor die Tuer und tanke Tageslicht.",
  "Spaziere 15 Minuten lang in deinem liebsten Tempo ohne Handy.",
  "Mach 10 Kniebeugen oder leichte Dehnuebungen zwischendurch.",
  "Such dir draussen eine Bank und sitz einfach kurz in der Sonne.",
  "Geh heute zu Fuss einkaufen oder erledige einen Weg zu Fuss.",
  "Schuettel nach der Arbeit Arme und Beine 30 Sekunden aus.",
  "Mach einen kurzen Abendspaziergang und schau in den Himmel.",
  "Steh heute jede Stunde einmal auf und geh ein paar Schritte.",
  "Kreise deine Hand- und Fussgelenke ganz in Ruhe fuer 2 Minuten.",
  "Lauf heute eine Strasse entlang, in der du selten bist.",
  "Bleib draussen stehen und spuere Wind oder Sonne auf der Haut.",
  "Tanze zu genau einem Lieblingssong durch dein Zimmer.",
  "Mach einen 10-Minuten-Walk waehrend du einen Podcast hoerst.",
  "Geh heute eine Station frueher raus und lauf den Rest.",
  "Lehn dich an eine Wand oder ein Gelaender und dehn den Ruecken.",
  "Mach draussen 5 ganz bewusste tiefe Atemzuege in den Bauch.",
  "Geh heute barfuss ueber Teppich, Gras oder kuehlen Boden.",
  "Mach eine Mini-Wanderung im naechsten Gruen oder Park.",
  "Schau heute beim Gehen nach oben statt aufs Display.",
  "Geh ein Stueck schneller fuer 3 Minuten und werde wieder langsam.",
  "Mach eine kurze Yoga- oder Katzenbuckel-Dehnung auf dem Boden.",
  "Trink ein Glas Wasser und geh dazu einmal durch alle Raeume.",
  "Mach einen kleinen Spaziergang kurz vor Sonnenuntergang.",
  "Lauf heute ohne Kopfhoerer durch die Stadt oder Natur.",
  "Leg die Haende in den Nacken und oeffne kurz deinen Brustkorb.",
  "Such draussen nach dem naechsten Baum und schau ihm kurz zu.",
  "Geh heute mittag einmal um ein Gebaeude oder einen Teich herum.",
  "Mach 2 Minuten Wadenheben waehrend der Kaffee oder Tee zieht.",
  "Steig aufs Rad oder mach einen flotten 15-Minuten-Spaziergang.",
  "Geh heute bewusst langsam, als haettest du alle Zeit der Welt.",
  "Streck die Arme hoch zum Himmel und gaehn einmal herzhaft.",
  "Mach eine kurze Atem-Pause auf dem Balkon oder vor der Haustuer.",
  "Lauf heute einmal ans Wasser: Fluss, Bach, See oder Brunnen.",
  "Leg dich fuer 3 Minuten flach auf den Ruecken und entspann alles.",
  "Mach beim Zaehneputzen kurz Balance auf einem Bein.",
  "Spaziere heute an einem Feld, Park oder einer Allee vorbei.",
  "Geh nach dem Essen 10 Minuten locker umher fuer gute Laune.",
  "Such heute draussen eine sonnige Ecke und bleib 5 Minuten.",
  "Lockere deine Kiefern und lass die Schultern bewusst sinken.",
  "Geh heute einmal frueh morgens oder spaet abends kurz raus.",
  "Mach 5 tiefe Ausfallschritte links und rechts ganz ohne Eile.",
  "Schau heute mindestens einmal weit in die Ferne fuer die Augen.",
  "Lauf eine ungewohnte Abkuerzung oder Nebenstrasse auf dem Heimweg.",
  "Steh auf, dreh dich zum Licht und laechle in die Luft.",
  "Mach einen Mini-Spaziergang nur bis zur naechsten Kreuzung.",
  "Lass dir heute fuer 5 Minuten frischen Wind um die Nase wehen.",
  "Beweg dich heute fuer 10 Minuten genau so, wie es Spass macht.",
  "Schlendere heute gemuetlich durch ein ruhiges Wohnviertel.",
  "Mach eine 3-Minuten-Pause mit Kreisen beider Schultern nach hinten.",
  "Geh heute ein Stueck durchs Gruene und zaehle 5 Baeume.",
  "Steh beim Telefonieren auf und lauf entspannt hin und her.",
  "Mach heute eine kurze Stretch-Session vor dem Schlafengehen.",
  "Geh raus, auch wenn das Wetter grau ist, fuer nur 5 Minuten.",
  "Such draussen einen Punkt am Horizont und schau 1 Minute hin.",
  "Mach heute einen langsamen Verdauungsspaziergang nach dem Lunch.",
  "Streck jede Seite deines Koerpers sanft wie eine Katze.",
  "Lauf heute eine Runde um einen Spielplatz, Park oder Sportplatz.",
  "Atme 4 Sekunden ein, halte kurz, atme 6 Sekunden ruhig aus.",
  "Geh heute einmal ueber Kopfsteinpflaster, Waldweg oder Schotter.",
  "Setz dich heute fuer 5 Minuten draussen hin und schau einfach.",
  "Mach heute 20 lockere Hampelmaenner oder marschiere auf der Stelle.",
  "Spaziere heute einmal ohne Einkaufsliste an Schaufenstern vorbei.",
  "Mach einen kurzen Frueh- oder Abendrundgang um das eigene Haus.",
  "Oeffne zwei Fenster weit fuer frische Durchzug-Energie.",
  "Schliesse die Augen beim Strecken und spuere jeden Muskel.",
  "Lass heute die Beine baumeln oder leg sie 5 Minuten hoch.",
  "Mach ein Foto von etwas, das dich heute spontan zum Laecheln bringt.",
  "Fotografiere ein schoenes Lichtspiel oder einen Schatten an der Wand.",
  "Mach ein Bild von deinem Kaffee, Tee oder Lieblingsgetraenk.",
  "Fotografiere eine Pflanze, Blume oder ein Blatt ganz aus der Naehe.",
  "Mach ein Foto vom heutigen Himmel - egal ob blau, wolkig oder bunt.",
  "Finde draussen deine heutige Lieblingsfarbe und fotografiere sie.",
  "Mach ein lustiges oder niedliches Foto mit deinem Buddy auf dem Tisch.",
  "Fotografiere ein interessantes altes Gebaeude, Tor oder Fenster.",
  "Mach ein Foto von einem Tier: Hund, Katze, Vogel oder Kaefer.",
  "Knipse heute ein Detail, an dem du sonst immer vorbeigehst.",
  "Mach ein Foto von einer Spiegelung in einer Pfuetze oder Scheibe.",
  "Fotografiere ein Schild mit einem witzigen oder schoenen Wort.",
  "Mach ein Bild von deinem aktuellen Ausblick aus dem Fenster.",
  "Suche eine Tuer in einer besonderen Farbe und mach ein Foto.",
  "Fotografiere heute etwas Rundes, etwas Gelbes oder etwas Kleines.",
  "Mach ein Abendlicht- oder Lampen-Foto fuer eine warme Stimmung.",
  "Knipse eine Wolke, die aussieht wie ein Tier oder eine Figur.",
  "Mach ein Foto von deinen Schuhen auf einem schoenen Untergrund.",
  "Fotografiere ein Kunstwerk, Graffiti oder Strassenschild unterwegs.",
  "Mach ein Bild von einem gemuetlichen Platz, den du heute siehst.",
  "Fotografiere Regentropfen, Tau oder Glitzer auf einer Oberflaeche.",
  "Mach ein Foto von deinem heutigen Lieblingssnack oder Essen.",
  "Finde drei gleiche Dinge nebeneinander und fotografiere sie.",
  "Mach ein Foto aus einer tiefen Perspektive, fast vom Boden aus.",
  "Fotografiere einen Baum oder Zweig gegen den hellen Himmel.",
  "Mach ein Schwarz-Weiss-Foto von etwas ganz Alltaeglichem.",
  "Knipse etwas Herzfoermiges, das dir heute zufaellig begegnet.",
  "Mach ein Foto von deinem Arbeitsplatz mit kleiner Wohlfuehl-Deko.",
  "Fotografiere eine Treppe, Gasse oder Bruecke mit schoenen Linien.",
  "Mach ein Bild von einem Buch, Notizheft oder Stift, das du magst.",
  "Fotografiere heute ein schoenes Muster in Holz, Stein oder Stoff.",
  "Mach ein Foto von etwas, wofuer du heute dankbar sein kannst.",
  "Knipse eine lustige Grimasse oder ein ehrliches Laecheln als Selfie.",
  "Fotografiere ein Fahrrad, eine Bank oder eine alte Strassenlaterne.",
  "Mach ein Bild von warmem Licht durch Vorhaenge oder Blaetter.",
  "Finde die kleinste Blume in deiner Naehe und fotografiere sie.",
  "Mach ein Foto von deiner Lieblings-Tasse in Szene gesetzt.",
  "Fotografiere etwas Blaues und schicke es jemandem ohne Kommentar.",
  "Mach ein Foto von einem Weg, der dich neugierig macht.",
  "Knipse eine schoene Schrift oder ein Plakat auf der Strasse.",
  "Mach ein Foto von deinem Schatten in lustiger Pose.",
  "Fotografiere heute ein Stueck Natur mitten in der Stadt.",
  "Mach ein Bild von deinen Haenden mit einer warmen Tasse.",
  "Fotografiere etwas Altes neben etwas ganz Modernem.",
  "Mach ein Foto von einem ruhigen Moment nur fuer dein Album.",
  "Finde draussen eine Zahl (Hausnummer, Uhr) und knipse sie kreativ.",
  "Mach ein Foto von etwas Rotem, das dir heute Kraft gibt.",
  "Fotografiere den Sonnenstrahl, der irgendwo reinfaellt.",
  "Mach heute genau ein Foto, das deinen Tag perfekt beschreibt.",
  "Knipse eine Katze am Fenster oder einen Vogel auf dem Dach.",
  "Fotografiere einen Briefkasten, eine Klinke oder ein altes Schloss.",
  "Mach ein Foto von einem Getraenk mit schoenem Schaum oder Eis.",
  "Fotografiere draussen ein Moos-Polster, Stein oder Rinde ganz nah.",
  "Mach ein Bild von deinem Buddy mit Blick ins Gruene oder Zimmer.",
  "Fotografiere ein witziges Detail in einem Schaufenster.",
  "Mach ein Foto in der Daemmerung, wenn die ersten Lichter angehen.",
  "Knipse einen gemuetlichen Sessel, Kissen oder eine Decke daheim.",
  "Fotografiere heute eine Bruecke, einen Steg oder ein Gelaender.",
  "Mach ein Foto von etwas Gruenem, das frisch gewachsen ist.",
  "Fotografiere eine schoene Tuerglocke oder ein Namensschild.",
  "Mach heute drei schnelle Fotos in 1 Minute und waehl das beste.",
  "Knipse eine Kurve, einen Bogen oder eine Spirale im Alltag.",
  "Mach ein Foto vom Mond, einem Stern oder Abendrot am Himmel.",
  "Fotografiere dein aktuelles Lieblingsteil oder Accessoire.",
  "Mach ein Bild von einer sauberen, aufgeraeumten kleinen Ecke.",
  "Fotografiere ein Blatt im Wind oder am Boden in Herbst/Gruen.",
  "Mach ein Foto von einer schoenen Verpackung, Karte oder Briefmarke.",
  "Knipse eine Tuer, durch die du gern einmal schauen wuerdest.",
  "Mach ein Foto von warmen Farben am Abend fuer spaeter.",
  "Fotografiere heute ein kleines Detail, das fast niemand sieht.",
  "Mach ein Bild von deinem liebsten Ruheort heute.",
  "Knipse heute ein Souvenir des Tages fuer deine eigene Galerie.",
  "Fotografiere ein Laecheln - deins oder etwas, das so aussieht.",
  "Besuche heute eine Strasse oder Ecke im Viertel, die du nicht kennst.",
  "Hol dir heute deinen Kaffee oder ein Wasser in einem kleinen Laden.",
  "Setz dich auf eine Parkbank in deiner Naehe, auf der du nie sitzt.",
  "Schau heute kurz in eine Buecherei, Buchhandlung oder Leseecke.",
  "Besuche einen kleinen Wochenmarkt, Baecker oder Tante-Emma-Laden.",
  "Geh heute zu einem Aussichtspunkt, Huegel oder einer Bruecke nahebei.",
  "Entdecke einen kleinen Innenhof, Durchgang oder Pfad in der Naehe.",
  "Geh an einem Brunnen oder Denkmal vorbei und lies die Inschrift.",
  "Besuche heute fuer 5 Minuten einen ruhigen Garten, Park oder Wald.",
  "Probier heute einen Tee, Snack oder ein Gebaeck aus einer neuen Ecke.",
  "Schau in einen offenen Buecherschrank und stoeber zwei Minuten.",
  "Geh heute bewusst zu einem anderen Baecker oder Supermarkt als sonst.",
  "Lauf an einem Spielplatz oder Sportfeld vorbei und spuer die Energie.",
  "Besuche einen Blumenladen oder schau einfach alle Farben an.",
  "Entdecke heute ein kleines Cafe oder einen Kiosk nur durch Vorbeigehen.",
  "Such dir einen ruhigen Ort draussen und bleib dort 5 Minuten offline.",
  "Schau dir heute ein altes Rathaus, Kirche oder Fachwerkhaus an.",
  "Geh heute an einem Bahnhof, Hafen oder Kanal vorbei und schau kurz.",
  "Besuche heute einen Schreibwarenladen oder schau schoene Karten an.",
  "Nimm auf dem Rueckweg heute mal eine andere Strassenseite.",
  "Geh heute bis zum Ende einer Sackgasse oder kleinen Gasse.",
  "Entdecke einen besonderen Baum in deiner Umgebung und merk ihn dir.",
  "Besuche ein kleines Museum, eine Galerie oder schau ins Schaufenster.",
  "Geh heute an einem Ort vorbei, an dem du frueher oft warst.",
  "Finde in deiner Naehe den ruhigsten Sitzplatz unter freiem Himmel.",
  "Lauf heute durch eine Passage oder Arkade, auch ohne zu kaufen.",
  "Besuche heute einen Hofladen, Gemuesestand oder Teeladen.",
  "Geh zu einer Haltestelle weiter und entdecke, was dort herum steht.",
  "Schau heute abend in ein beleuchtetes Viertel oder eine Fussgaengerzone.",
  "Besuche einen Ort mit Wasser ganz in deiner erreichbaren Naehe.",
  "Steig auf eine hoehere Treppe oder Terrasse mit Blick ueber Daecher.",
  "Entdecke heute ein kleines Schild oder Stolperstein auf dem Gehweg.",
  "Schau kurz in ein Antiquariat, Second-Hand-Laden oder Flohmarkt.",
  "Geh heute einmal um einen ganzen Park oder Teich herum.",
  "Finde ein neues Lieblingsplaetzchen in maximal 10 Minuten Entfernung.",
  "Besuche heute eine ruhige Bank, Holzhuette oder einen Pavillon.",
  "Geh bewusst an einem Ort vorbei, wo viel Vogelgezwitscher ist.",
  "Such heute einen Platz mit Abendsonne in deiner unmittelbaren Naehe.",
  "Entdecke eine neue Abzweigung bei deinem gewohnten Spazierweg.",
  "Schau heute bei einem Baecker nach einer Leckerei, die du selten isst.",
  "Besuche eine ruhige Ecke auf dem Campus, Hof oder Gemeindegarten.",
  "Geh heute an einer Mauer mit schoenem Efeu oder Bluemen vorbei.",
  "Finde heute einen Briefkasten auf einem anderen Weg als gewohnt.",
  "Schau in ein kleines Kunsthandwerk- oder Keramik-Schaufenster.",
  "Besuche heute kurz einen Ort, der nach frischem Holz oder Brot riecht.",
  "Lauf heute ueber eine Fussgaengerbruecke und schau kurz hinunter.",
  "Entdecke heute ein Gebaeude-Jahr in einer alten Fassade.",
  "Geh heute zu einem Platz mit schoenen alten Baeumen.",
  "Nimm heute den etwas laengeren, aber viel grueneren Weg nach Hause.",
  "Finde eine Ecke, in der man heute fast keinen Autoverkehr hoert.",
  "Schau dir heute einen kleinen Stadtteilplan oder Wanderweg-Tafel an.",
  "Besuche heute einen Musik- oder Plattenladen oder hoer Strassenmusik.",
  "Geh heute an einem Ort vorbei, der dich an Urlaub erinnert.",
  "Such in deiner Umgebung nach einer schoenen alten Haus-Tuer.",
  "Geh heute kurz ans Ufer, einen Steg oder ein Gelaender am Wasser.",
  "Entdecke heute eine kleine Gruenanlage zwischen den Haeusern.",
  "Besuche einen Ort mit viel Platz fuer weiten Blick in den Himmel.",
  "Schau heute an einer Pinnwand im Supermarkt oder Viertel vorbei.",
  "Geh heute an einem Gewaechshaus, Balkon-Dschungel oder Beet vorbei.",
  "Finde einen ruhigen Ort fuer deinen Nachmittagstee oder Wasser.",
  "Geh heute einmal bewusst ueber einen Marktplatz oder Kirchplatz.",
  "Entdecke heute auf deinem Weg mindestens drei neue Details.",
  "Besuche eine kleine Backstube oder ein Eiscafe im Nachbarblock.",
  "Geh heute zu einem Ort, den du dir schon lange ansehen wolltest.",
  "Schau dir heute abend die Lichter eines belebten Platzes kurz an.",
  "Finde heute einen schattigen Pfad oder eine sonnige Mauer.",
  "Besuche heute eine Ecke, die auch bei Regen gemuetlich aussieht.",
  "Geh an einem Kindergarten oder Park vorbei und hoer kurz froehliche Stimmen.",
  "Entdecke ein kleines Denkmal, Brunnenfigur oder Sonnenuhr.",
  "Such heute bewusst nach Schoenem in deinem eigenen Wohngebiet.",
  "Geh heute durch eine ruhige Allee und spuere die Weite.",
  "Besuche heute einen Platz, an dem du tief durchatmen kannst.",
  "Nimm dir vor, morgen noch einmal an einem schoenen Ort vorbeizugehen.",
  "Schreib jemandem eine kurze Nachricht, warum du ihn oder sie schaetzt.",
  "Mach heute einer fremden oder bekannten Person ein ehrliches Kompliment.",
  "Bedanke dich heute besonders herzlich beim Kassierer, Fahrer oder Baecker.",
  "Schenke heute drei Menschen unterwegs ein echtes, warmes Laecheln.",
  "Ruf jemanden an, der sich ueber deine Stimme garantiert freut.",
  "Schicke einem lieben Menschen ein lustiges Foto oder eine Erinnerung.",
  "Halt heute jemandem freundlich die Tuer auf und wunsch einen schoenen Tag.",
  "Leg jemandem zu Hause oder im Buero eine nette Mini-Notiz hin.",
  "Frage heute jemanden wirklich aufmerksam: Wie geht es dir eigentlich?",
  "Bring jemandem ohne Anlass einen Kaffee, Tee oder kleinen Snack mit.",
  "Lass heute beim Einkaufen oder im Verkehr jemanden freundlich vor.",
  "Schreib einer Person aus frueheren Tagen ein kurzes: Hab an dich gedacht!",
  "Lobe heute die Arbeit oder Muehe von jemandem in deiner Naehe.",
  "Hoer heute einem Menschen ganz ohne Unterbrechung 5 Minuten zu.",
  "Teile ein Lied, Video oder Buch, das jemandem heute Kraft geben koennte.",
  "Hilf heute jemandem bei einer kleinen Sache, bevor er danach fragt.",
  "Schicke deinen Eltern, Geschwistern oder Freunden eine liebe Sprachnachricht.",
  "Hinterlasse in einem oeffentlichen Buch oder Cafe einen kleinen Grusszettel.",
  "Wuensche heute dem Nachbarn oder Postboten einen wunderbaren Tag.",
  "Sag einem Menschen ganz direkt danke fuer etwas, das sonst untergeht.",
  "Stell jemandem ein Glas Wasser, Tee oder Obst einfach liebevoll hin.",
  "Schick jemandem heute drei ehrliche Dinge, die du an ihm magst.",
  "Gib heute an einem guten Ort ein kleines freundliches Trinkgeld.",
  "Erinnere jemanden daran, dass er heute schon genug geleistet hat.",
  "Umarme heute jemanden aus deiner Familie oder Freundeskreis etwas laenger.",
  "Schreib eine nette Bewertung fuer ein kleines Lieblingsgeschaeft.",
  "Nimm heute jemanden gedanklich in Schutz und verbreite keinen Tratsch.",
  "Lass jemandem den besseren Platz, Sitz oder Schattenplatz.",
  "Frag einen Kollegen oder Freund, ob du ihm heute etwas abnehmen kannst.",
  "Schenke einem Kind oder Haustier heute 5 Minuten volle Aufmerksamkeit.",
  "Schicke einer gestressten Person ein beruhigendes Bild oder einen Gruss.",
  "Bedanke dich heute beim Partner oder Mitbewohner fuer eine Kleinigkeit.",
  "Teile heute etwas Leckeres, statt es allein zu essen.",
  "Schreib jemandem: Ich bin froh, dass es dich in meinem Leben gibt!",
  "Gruesse heute auf der Strasse auch Menschen, an denen man sonst vorbei geht.",
  "Nimm eine kleine Muell- oder Verpackungssache draussen kurz mit zum Eimer.",
  "Empfehle jemandem ein Buch, Film oder Cafe von Herzen weiter.",
  "Mach jemandem ein Foto von ihm selbst in einem schoenen Moment.",
  "Schicke heute eine Postkarte oder plane einen kleinen Brief fuer jemanden.",
  "Verzeihe heute jemandem eine kleine Ungeschicklichkeit sofort mit Laecheln.",
  "Frag eine aeltere Person in deiner Naehe kurz, ob sie Hilfe braucht.",
  "Schreib jemandem heute vor dem Schlafengehen: Schlaf gut und schoen!",
  "Mach jemandem Mut fuer eine Aufgabe, die ihm gerade schwerfaellt.",
  "Schenke heute beim Spazieren einem Tierfreund ein nettes Wort.",
  "Bring eine Blume, ein schoenes Blatt oder Stein als Mini-Mitbringsel heim.",
  "Sag heute einmal mehr Bitte und Danke mit ganzem Herzen.",
  "Schick einem Freund ein Meme, bei dem ihr sicher lachen muesst.",
  "Mach jemandem eine kleine Playlist oder schick 3 passende Songs.",
  "Raeum fuer jemanden eine kleine Pflicht weg, damit er sich freut.",
  "Erzaehle jemandem heute ehrlich, was dich an ihm inspiriert.",
  "Lass heute beim Telefonieren dem anderen bewusst den ersten Raum.",
  "Spende heute ein paar Cent oder einen kleinen Betrag fuer etwas Gutes.",
  "Mach heute auf dem Tisch fuer jemanden ein kleines liebevolles Detail.",
  "Schreib einer Person nach einem Treffen noch kurz: War sehr schoen mit dir!",
  "Schenke heute jedem Missgeschick eines anderen ein sanftes Laecheln.",
  "Teile heute einen guten Tipp oder ein Rezept mit jemandem.",
  "Frag heute nach einem Projekt oder Hobby einer anderen Person nach.",
  "Schreib jemandem eine kurze Motivation fuer den Rest der Woche.",
  "Gib heute jemandem das Gefuehl, wirklich willkommen zu sein.",
  "Stell eine Schale Wasser fuer Voegel oder Insekten draussen auf.",
  "Mach heute bewusst Platz fuer andere auf dem Buergersteig mit Laecheln.",
  "Schicke heute zwei Menschen hintereinander jeweils einen warmen Gruss.",
  "Danke heute jemandem fuer seine Geduld oder Freundlichkeit.",
  "Erwaehne eine gute Eigenschaft von jemandem in der Runde positiv.",
  "Schenke heute deiner Oma, Opa, Tante oder Onkel eine kleine Aufmerksamkeit.",
  "Mach heute eine Sache richtig ordentlich, damit sich andere mitfreuen.",
  "Schreib einem Freund ein ehrliches: Wann sehen wir uns mal wieder?",
  "Laechle heute jemanden an, der etwas muede oder gestresst wirkt.",
  "Teile ein Kompliment ueber jemandes Stil, Lachen oder Idee.",
  "Bereite jemandem heute eine kleine suesse oder gesunde Ueberraschung.",
  "Sei heute genau der freundliche Mensch, dem du selbst gern begegnest.",
  "Schicke einem Menschen heute einfach ein Herz ohne grossen Anlass.",
  "Geh heute freundlich und sanft mit jedem um - inklusive dir selbst.",
  "Trinke heute in aller Ruhe ein grosses Glas Wasser mehr als gewohnt.",
  "Nimm dir heute 10 Minuten Zeit fuer gar nichts - einfach nur sein.",
  "Schreib abends 3 kleine Dinge auf, die heute gut geklappt haben.",
  "Leg das Handy heute fuer 30 Minuten in ein anderes Zimmer.",
  "Hoere ein Lieblingslied ganz bewusst von Anfang bis Ende mit geschlossenen Augen.",
  "Sprich heute mit dir selbst so liebevoll wie mit deinem besten Freund.",
  "Mach heute eine kleine Ecke zu Hause ordentlich, nur fuer dein gutes Gefuehl.",
  "Trink eine Tasse Tee oder Kaffee ganz langsam und ohne nebenbei zu tippen.",
  "Atme 5 Mal tief ein und lass beim Ausatmen eine Sorge einfach gehen.",
  "Sag heute einmal freundlich Nein zu etwas, das dich nur stresst.",
  "Giess deine Pflanzen oder streichel ein Tier mit voller Ruhe.",
  "Schreib einen Gedanken auf Papier, damit dein Kopf heute leichter wird.",
  "Mach heute 5 Minuten Augen-Pause weg von jedem Bildschirm.",
  "Geniesse heute dein Essen ganz bewusst ohne Fernseher oder Handy.",
  "Vergib dir selbst eine Kleinigkeit, die heute nicht perfekt lief.",
  "Mach heute abend warmes, gedaempftes Licht an und komm sanft runter.",
  "Laechle dich heute einmal kurz im Spiegel an und sag: Ich mach das gut.",
  "Zieh dir heute etwas an, worin du dich rundum wohl und weich fuehlst.",
  "Lass heute bewusst eine unwichtige Aufgabe fuer morgen liegen ohne Schuld.",
  "Nimm heute drei tiefe Seufzer und entspann Kiefer und Stirn.",
  "Lies heute 5 Seiten in einem Buch oder Magazin einfach zum Vergnuegen.",
  "Hoere heute 5 Minuten lang Naturgeraeusche oder Regen zum Durchatmen.",
  "Mach eine digitale Mini-Diaet: heute 1 Stunde keine Nachrichten checken.",
  "Denke an eine Person oder Erinnerung, die dir sofort Waerme gibt.",
  "Mach heute etwas nur fuer dich, ohne produktiv sein zu muessen.",
  "Zaehl beim Einatmen bis 4 und beim Ausatmen langsam bis 6.",
  "Schau dir heute drei schoene Fotos aus deinem eigenen Handy-Album an.",
  "Bereite dir heute eine Mahlzeit oder ein Snack richtig schoen auf dem Teller zu.",
  "Beende eine kleine 2-Minuten-Sache, die du schon lange vor dir herschiebst.",
  "Schliesse heute fuer 3 Minuten die Augen und hoer auf deinen Herzschlag.",
  "Nimm heute bewusst wahr, wie gut sich eine warme Dusche oder Haendewaschen anfuehlt.",
  "Schreibe heute eine einzige Sache auf, auf die du diese Woche stolz bist.",
  "Lass heute die Schultern sinken, immer wenn du deinen Buddy anschaust.",
  "Mach dir heute abend frische Bettwaesche oder schuettle die Kissen gut auf.",
  "Schalte heute fuer eine halbe Stunde alle Benachrichtigungen auf stumm.",
  "Spuere beim naechsten Schritt ganz bewusst, wie deine Fuesse den Boden beruehren.",
  "Sag dir heute selbst: Ich muss heute nicht alles schaffen.",
  "Zieh heute einmal tief frischen Duft ein: Kaffee, Zitrone, Regen oder Seife.",
  "Mach heute eine kurze Pause, BEVOR du komplett muede bist.",
  "Schau heute einem Sonnenuntergang oder der Daemmerung fuer 3 Minuten zu.",
  "Ordne heute genau 5 Dateien, Fotos oder einen kleinen Stapel Papier.",
  "Tu heute etwas Kreatives fuer 10 Minuten: kritzeln, malen oder summen.",
  "Nimm dir vor, heute abend 20 Minuten frueher ins Bett zu gehen.",
  "Goenn dir heute dein Lieblingsgetraenk in deiner schoensten Tasse.",
  "Lass heute die Meinungen anderer einfach mal draussen vor der Tuer.",
  "Denke heute an 3 Dinge an deinem Koerper, fuer die du dankbar bist.",
  "Mach heute einen langsamen Start in den Tag ohne sofortiges Scrollen.",
  "Summ oder sing heute unter der Dusche oder in der Kueche ein Lied.",
  "Raeum heute Abend den Schreibtisch in 2 Minuten fuer morgen auf.",
  "Mach heute eine Mini-Meditation: einfach 10 ruhige Atemzuege zaehlen.",
  "Erlaube dir heute, auch mal albern oder vertraeumt zu sein.",
  "Nimm heute eine schoene Erinnerung mit in den Schlaf statt Sorgen.",
  "Lass heute Vergleiche mit anderen komplett los - dein Tempo zaehlt.",
  "Spuere heute beim Lachen bewusst, wie leicht der Bauch sich anfuehlt.",
  "Mach heute einen kleinen Wunschzettel nur mit schoenen Erlebnissen.",
  "Putz heute kurz deinen Bildschirm oder die Brille fuer klaren Blick.",
  "Atme draussen tief ein und denk an etwas, das gut werden wird.",
  "Geniesse heute genau einen Moment voll und ganz ohne ihn zu bewerten.",
  "Mach heute 5 Minuten Power-Napping oder einfach Augen ausruhen.",
  "Schreibe einen kurzen Satz ueber das Beste an deinem heutigen Tag.",
  "Streiche dir heute sanft ueber die Haende und danke ihnen fuer alles.",
  "Lass heute einmal bewusst die Stille im Raum wirken ohne Musik.",
  "Mach heute etwas Langsames mit den Haenden: kochen, falten oder pflanzen.",
  "Sag heute innerlich Danke fuer dein Zuhause und dein gemuetliches Bett.",
  "Goenne deinen Gedanken heute einfach mal Pause wie Wolken am Himmel.",
  "Nimm heute das Wetter genau so an, wie es ist, und mach das Beste draus.",
  "Suche heute nach drei guten Gruenden, morgen froehlich aufzuwachen.",
  "Leg heute vor dem Einschlafen das Handy ausser Reichweite vom Bett.",
  "Spuere heute bewusst Waerme - von einer Decke, Sonne oder Tasse.",
  "Erinnere dich heute: Kleine Schritte jeden Tag veraendern ganze Jahre.",
  "Mach heute deinen Frieden mit einem unperfekten Detail des Tages.",
  "Atme ruhig ein, laechle dem DeskBuddy zu und sei lieb mit dir.",
  "Danke dir selbst dafuer, dass du heute auf dich geachtet hast.",
};
static const int Q_DAILY_N = sizeof(Q_DAILY) / sizeof(Q_DAILY[0]);

static const char *Q_WEEKLY[] PROGMEM = {
  "Mach diese Woche einen laengeren Spaziergang von mindestens 45 Minuten an einem schoenen Ort.",
  "Fotografiere diese Woche an 5 Tagen je ein kleines schoenes Moment-Foto.",
  "Besuche ein Cafe, einen Park oder ein Viertel, wo du lange nicht warst.",
  "Ruf diese Woche einen Menschen an, mit dem du schon lange mal sprechen wolltest.",
  "Mach diese Woche einen ganzen Abend lang 2 Stunden komplett bildschirmfrei.",
  "Bereite ein leckeres Essen oder Dessert mit viel Liebe nur fuer dich oder andere zu.",
  "Schreib jemandem diese Woche eine echte Karte oder einen handgeschriebenen Brief.",
  "Mach eine kleine Foto-Safari: suche 5 schoene Tueren oder Pflanzen in der Naehe.",
  "Sortiere eine Schublade oder Ecke aus und spende/verschenke etwas Gutes.",
  "Schau dir diese Woche bewusst mindestens einen Sonnenaufgang oder Sonnenuntergang an.",
  "Unternimm einen kleinen Ausflug ins Gruene: Wald, See, Fluss oder Feldweg.",
  "Ueberrasche diese Woche jemanden mit einer kleinen, unerwarteten Aufmerksamkeit.",
  "Probier diese Woche ein neues Rezept, einen neuen Tee oder ein neues Obst.",
  "Mach 3 Mal diese Woche 10 Minuten Dehnung oder ruhige Bewegung fuer den Ruecken.",
  "Besuche diese Woche eine Buecherei, Museum, Markt oder botanische Ecke.",
  "Loesche 50 alte Screenshot- oder Muellfotos auf dem Handy und speichere 3 Lieblingsbilder.",
  "Verbringe diese Woche bewusst eine Stunde draussen ganz ohne Kopfhoerer.",
  "Mach jemandem diese Woche ein richtig ausfuehrliches, ehrliches Kompliment.",
  "Leg dir eine neue Wohlfuehl-Playlist mit 10 Songs an, die dir gute Laune machen.",
  "Geh diese Woche an einen Ort am Wasser und bleib dort 15 Minuten sitzen.",
  "Backe oder koche etwas und teile eine Portion mit Nachbarn, Freunden oder Kollegen.",
  "Lies diese Woche ein gutes Stueck in einem Buch, das dich inspiriert.",
  "Mach eine kleine Radtour oder einen Entdecker-Spaziergang durch Nachbarorte.",
  "Ruf deine Familie oder enge Freunde an und frag nur nach ihren schoenen Erlebnissen.",
  "Gestalte diese Woche eine kleine Ecke zu Hause besonders gemuetlich mit Licht oder Blume.",
  "Mach 5 kreative Handy-Fotos nur zum Thema Schatten, Licht oder Spiegelung.",
  "Probiere diese Woche einmal morgens vor dem Handy 15 Minuten in Ruhe wach zu werden.",
  "Sag diese Woche bei 3 Menschen ganz bewusst Danke fuer etwas Konkretes.",
  "Besuche diese Woche einen kleinen lokalen Laden statt online zu bestellen.",
  "Schreib diese Woche eine kleine Liste mit 10 Dingen, auf die du dich freust.",
  "Mach diese Woche ein Picknick auf einer Bank, Wiese oder dem Wohnzimmerboden.",
  "Schicke 3 verschiedenen Freunden diese Woche ein ehrliches liebes Sprachmemo.",
  "Beobachte diese Woche 15 Minuten lang draussen Tiere, Wolken oder Baeume.",
  "Goenn dir diese Woche ein richtig langes Bad, Fussbad oder Wellness-Stunde daheim.",
  "Entdecke diese Woche einen neuen Wander-, Spazier- oder Radweg in deiner Umgebung.",
  "Mach diese Woche ein Erinnerungsfoto mit einem lieben Menschen zusammen.",
  "Verzichte an einem Abend auf Nachrichten und hoere stattdessen Musik oder ein Hoerbuch.",
  "Hilf diese Woche jemandem bei etwas Praktischem ohne Gegenleistung zu erwarten.",
  "Kaufe oder pfluecke dir diese Woche selbst eine Blume oder kleine Gruenpflanze.",
  "Mach diese Woche eine kleine Zeichen-, Bastel-, Foto- oder Schreibstunde.",
  "Geh diese Woche bewusst an einem neuen Ort spazieren und merk dir den Weg.",
  "Bring diese Woche etwas Kaputtes in Ordnung oder pflege deine Schuhe/Sachen.",
  "Nimm dir diese Woche 30 Minuten fuer eine echte kleine Belohnung ganz ohne Eile.",
  "Sammle diese Woche draussen einen schoenen Stein, ein Blatt oder eine Kastanie.",
  "Mach diese Woche einen fruehen Morgenspaziergang, wenn draussen noch alles ruhig ist.",
  "Erzaehle jemandem diese Woche von einem schoenen Erlebnis aus deiner Vergangenheit.",
  "Probiere diese Woche eine neue Sport-, Yoga- oder Atemuebung aus.",
  "Schenke diese Woche einer Sache oder einem Buch, das du liebst, eine neue Chance.",
  "Geh diese Woche einmal allein ins Cafe, Eisdiele oder auf eine Bank und geniesse.",
  "Schreib diese Woche jeden zweiten Tag einen einzigen Gluecks-Moment auf.",
  "Raeum diese Woche deinen Rucksack, Tasche oder Schreibtisch komplett auf.",
  "Schliesse die Woche mit einem Dankbarkeits-Spaziergang und einem Laecheln ab.",
};
static const int Q_WEEKLY_N = sizeof(Q_WEEKLY) / sizeof(Q_WEEKLY[0]);

static const char *Q_MONTHLY[] PROGMEM = {
  "Januar-Quest: Mach einen klaren Winterspaziergang und starte eine kleine Wohlfuehl-Gewohnheit.",
  "Februar-Quest: Schicke 3 lieben Menschen eine handgeschriebene Karte oder echte Nachricht.",
  "Maerz-Quest: Begruesse den Fruehling mit einem Foto der ersten Blueten und frischer Luft.",
  "April-Quest: Entdecke bei Wind und Sonne einen ganz neuen Ort in deiner naeheren Region.",
  "Mai-Quest: Verbringe einen ganzen Nachmittag draussen in der Natur mit Decke und Snack.",
  "Juni-Quest: Mach eine abendliche Licht- oder Sonnenuntergangs-Tour und geniesse den Sommer.",
  "Juli-Quest: Goenne dir ein echtes Mini-Abenteuer ans Wasser und ein Foto fuer die Ewigkeit.",
  "August-Quest: Lade Freunde oder Familie auf ein einfaches Treffen, Picknick oder Eis ein.",
  "September-Quest: Starte in den Herbst mit einem Waldspaziergang und einem guten neuen Buch.",
  "Oktober-Quest: Sammle bunte Herbstfarben auf Fotos ein und mach es daheim richtig warm.",
  "November-Quest: Tu in der grauen Zeit jemandem eine grosse Freude und zuende ein Licht an.",
  "Dezember-Quest: Blicke dankbar auf deine Erlebnisse zurueck und feiere dich mit Waerme.",
};
static const int Q_MONTHLY_N = sizeof(Q_MONTHLY) / sizeof(Q_MONTHLY[0]);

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


// ---------------------------------------------------- Cozy-RPG Quests, Extras & Abzeichen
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
  static const char *PAL_NAMES[PAL_N] = {"Cyan", "Violett", "Gruen", "Orange", "Pink"};
  if (colIdx < PAL_N) return PAL_NAMES[colIdx];
  if (colIdx == PAL_N) return "Eigene";
  int si = colIdx - SPEC_COL_BASE;
  if (si >= 0 && si < SPEC_COL_N) return SPEC_COL_NAMES[si];
  return "Cyan";
}

static void loadQuestState() {
  qXp = prefs.getUInt("qxp", 0);
  qDoneD = prefs.getUShort("qdd", 0);
  qDoneW = prefs.getUShort("qdw", 0);
  qDoneM = prefs.getUShort("qdm", 0);
  qStreak = prefs.getUShort("qstr", 0);
  qBadges = prefs.getUChar("qbdg", 0);
  qLastD = prefs.getInt("qld", 0);
  qLastW = prefs.getInt("qlw", 0);
  qLastM = prefs.getInt("qlm", 0);
  qOffD = prefs.getUShort("qod", 0) % Q_DAILY_N;
  qOffW = prefs.getUShort("qow", 0) % Q_WEEKLY_N;
  qOffM = prefs.getUShort("qom", 0) % Q_MONTHLY_N;
  qSkipD = prefs.getUShort("qsd", 0) % Q_DAILY_N;
  qSkipW = prefs.getUShort("qsw", 0) % Q_WEEKLY_N;
  qSkipM = prefs.getUShort("qsm", 0) % Q_MONTHLY_N;
  accIdx = prefs.getUChar("acc", 0);
  if (!isAccUnlocked(accIdx)) accIdx = 0;
}

static void saveQuestState() {
  prefs.putUInt("qxp", qXp);
  prefs.putUShort("qdd", qDoneD);
  prefs.putUShort("qdw", qDoneW);
  prefs.putUShort("qdm", qDoneM);
  prefs.putUShort("qstr", qStreak);
  prefs.putUChar("qbdg", qBadges);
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

static bool isQuestDone(uint8_t kind) {
  int32_t pk = currentPeriodKey(kind);
  if (kind == 0) return qLastD == pk;
  if (kind == 1) return qLastW == pk;
  return qLastM == pk;
}

static const char *currentQuestText(uint8_t kind) {
  if (hasValidTime()) {
    struct tm ti;
    getLocalTm(ti);
    if (kind == 0) return Q_DAILY[(ti.tm_yday + qSkipD) % Q_DAILY_N];
    if (kind == 1) {
      int wIdx = (int)(time(nullptr) / 604800L) % Q_WEEKLY_N;
      if (wIdx < 0) wIdx += Q_WEEKLY_N;
      return Q_WEEKLY[(wIdx + qSkipW) % Q_WEEKLY_N];
    }
    return Q_MONTHLY[(ti.tm_mon + qSkipM) % Q_MONTHLY_N];
  }
  if (kind == 0) return Q_DAILY[(qOffD + qSkipD) % Q_DAILY_N];
  if (kind == 1) return Q_WEEKLY[(qOffW + qSkipW) % Q_WEEKLY_N];
  return Q_MONTHLY[(qOffM + qSkipM) % Q_MONTHLY_N];
}

static void swapQuest(uint8_t kind) {
  if (kind == 0) { qSkipD = (qSkipD + 1) % Q_DAILY_N; prefs.putUShort("qsd", qSkipD); }
  else if (kind == 1) { qSkipW = (qSkipW + 1) % Q_WEEKLY_N; prefs.putUShort("qsw", qSkipW); }
  else if (kind == 2) { qSkipM = (qSkipM + 1) % Q_MONTHLY_N; prefs.putUShort("qsm", qSkipM); }
}

static void completeQuest(uint8_t kind, uint32_t now) {
  if (kind > 2 || isQuestDone(kind)) return;
  int oldLvl = questLevel();
  int gained = (kind == 0) ? 20 : ((kind == 1) ? 50 : 100);
  int32_t pk = currentPeriodKey(kind);

  if (kind == 0) {
    qStreak++;  // Aktive Tage zaehlen nur hoch und verfallen nie
    qLastD = pk;
    qDoneD++;
  } else if (kind == 1) {
    qLastW = pk;
    qDoneW++;
  } else {
    qLastM = pk;
    qDoneM++;
  }

  qXp += (uint32_t)gained;
  uint16_t tot = qDoneD + qDoneW + qDoneM;
  if (tot >= 1) qBadges |= (1 << 0);
  if (qDoneW >= 1) qBadges |= (1 << 1);
  if (qDoneM >= 1) qBadges |= (1 << 2);
  if (tot >= 5) qBadges |= (1 << 3);
  if (qStreak >= 3) qBadges |= (1 << 4);
  if (tot >= 15 || questLevel() >= 5) qBadges |= (1 << 5);
  saveQuestState();

  int newLvl = questLevel();
  questCelebXp = gained;
  questCelebLvlUp = (newLvl > oldLvl);
  questCelebNote[0] = '\0';
  if (questCelebLvlUp) {
    if (newLvl == 2) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Krone & Gold!");
    else if (newLvl == 3) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Herz-Aura!");
    else if (newLvl == 4) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Polarlicht-Farbe!");
    else if (newLvl == 5) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Blume-Extra!");
    else if (newLvl == 6) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Regenbogen-Farbe!");
    else if (newLvl == 7) snprintf(questCelebNote, sizeof(questCelebNote), "NEU: Heiligenschein!");
    else snprintf(questCelebNote, sizeof(questCelebNote), "NEUES LEVEL %d!", newLvl);
  }
  questCelebUntil = now + 3600;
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

static void drawQuestCelebOverlay(uint32_t now) {
  uint32_t rem = (questCelebUntil > now) ? (questCelebUntil - now) : 0;
  float t = (3600 - min((uint32_t)3600, rem)) / 1000.0f;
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
  fStar(CX, 142, 42.0f + 4.0f * sinf(now * 0.01f), gold);
  char xpBuf[24];
  snprintf(xpBuf, sizeof(xpBuf), "+%d XP!", questCelebXp);
  drawCentered(xpBuf, 4, 204, gold);
  drawCentered("QUEST GESCHAFFT!", 2, 250, COL_WHITE);
  if (questCelebLvlUp) {
    int lvl = questLevel();
    char lb[28];
    snprintf(lb, sizeof(lb), "LEVEL UP -> LVL %d!", lvl);
    drawCentered(lb, 2, 286, gfx->color565(90, 255, 160));
  }
  if (questCelebNote[0]) {
    drawCentered(questCelebNote, 2, 318, gfx->color565(255, 160, 210));
  }
  drawCentered("Tippen zum Weitergehen", 1, 386, COL_GREY);
}

static void drawQuestPage(uint32_t now) {
  (void)now;
  uint16_t accent = eyeColor();
  uint16_t gold = gfx->color565(255, 215, 65);
  uint16_t green = gfx->color565(65, 225, 140);
  uint16_t cardBg = gfx->color565(24, 30, 40);
  uint16_t cardBd = gfx->color565(64, 76, 94);
  int lvl = questLevel();

  char hdr[32];
  snprintf(hdr, sizeof(hdr), "LVL %d", lvl);
  drawCentered(hdr, 2, 30, gold);
  drawCentered(LVL_TITLES[lvl - 1], 2, 50, COL_WHITE);

  // XP Fortschrittsbalken
  uint32_t curBase = LVL_XP[lvl - 1];
  uint32_t nxtBase = (lvl < LVL_N) ? LVL_XP[lvl] : LVL_XP[LVL_N - 1];
  float prog = (lvl >= LVL_N) ? 1.0f : constrain((float)(qXp - curBase) / (float)max((uint32_t)1, nxtBase - curBase), 0.0f, 1.0f);
  gfx->fillRoundRect(118, 72, 230, 10, 5, gfx->color565(32, 38, 50));
  int fillW = max(10, (int)(230 * prog));
  gfx->fillRoundRect(118, 72, fillW, 10, 5, accent);

  // 4 Tabs: Tag | Woche | Monat | Profil
  static const char *TABS[4] = {"Tag", "Woche", "Monat", "Profil"};
  static const int TX[4] = {68, 152, 240, 328};
  static const int TW[4] = {78, 82, 82, 70};
  for (int i = 0; i < 4; i++) {
    bool sel = (questTab == i);
    drawBtn(TX[i], 94, TW[i], 32, sel ? accent : cardBg, sel ? COL_WHITE : cardBd, TABS[i], 2, sel ? COL_BLACK : COL_WHITE);
  }

  if (questTab < 3) {
    const char *catLbl = (questTab == 0) ? "TAEGLICH (+20 XP)" : ((questTab == 1) ? "WOECHENTLICH (+50 XP)" : "MONATLICH (+100 XP)");
    uint16_t catCol = (questTab == 0) ? accent : ((questTab == 1) ? green : gold);
    drawCentered(catLbl, 2, 138, catCol);

    drawWrappedAt(currentQuestText(questTab), 2, COL_WHITE, 25, 224, 6);

    bool done = isQuestDone(questTab);
    if (!done) {
      drawBtn(78, 316, 182, 54, gfx->color565(22, 125, 75), green, "ERLEDIGT!", 2, COL_WHITE);
      drawBtn(268, 316, 120, 54, cardBg, cardBd, "Tauschen", 2, COL_WHITE);
      char xpInfo[36];
      snprintf(xpInfo, sizeof(xpInfo), "Dein Tempo zaehlt - %lu XP", (unsigned long)qXp);
      drawCentered(xpInfo, 1, 382, COL_GREY);
    } else {
      if (hasValidTime()) {
        drawBtn(113, 316, 240, 56, cardBg, gold, "GESCHAFFT!", 2, gold);
        drawCentered(questTab == 0 ? "Alles gut, morgen wartet eine neue!" : "Stark gemacht!", 1, 384, COL_GREY);
      } else {
        drawBtn(113, 316, 240, 56, cardBg, accent, "NAECHSTE QUEST", 2, COL_WHITE);
        drawCentered("Offline-Modus: Tippen fuer neue", 1, 384, COL_GREY);
      }
    }
  } else {
    char st[36];
    uint16_t tot = qDoneD + qDoneW + qDoneM;
    snprintf(st, sizeof(st), "Erledigt: %u | Tage: %u", tot, qStreak);
    drawCentered(st, 2, 140, COL_WHITE);

    static const int BX[3] = {123, 233, 343};
    static const int BY[2] = {184, 238};
    static const uint16_t BCOL[BADGE_N] = {0x07FF, 0x07E0, 0xFFE0, 0xFD20, 0xF81F, 0xFB2C};
    for (int i = 0; i < BADGE_N; i++) {
      int cx = BX[i % 3], cy = BY[i / 3];
      bool hasB = (qBadges & (1 << i)) != 0;
      uint16_t c = hasB ? BCOL[i] : gfx->color565(55, 62, 74);
      if (hasB) {
        fCirc(cx, cy, 15, c);
        if (i == 0 || i == 3) fStar(cx, cy, 8.0f, COL_BLACK);
        else if (i == 5) fHeart(cx, cy + 1, 6.0f, COL_BLACK);
        else fCirc(cx, cy, 5, COL_BLACK);
      } else {
        gfx->drawCircle(cx, cy, 15, c);
      }
      int tw = strlen(BADGE_NAMES[i]) * 6;
      gfx->setTextSize(1);
      gfx->setTextColor(hasB ? COL_WHITE : COL_GREY);
      gfx->setCursor(cx - tw / 2, cy + 18);
      gfx->print(BADGE_NAMES[i]);
    }

    drawBtn(73, 282, 156, 54, cardBg, isAccUnlocked(1) ? gold : cardBd, ACC_NAMES[accIdx], 2, COL_WHITE);
    drawBtn(237, 282, 156, 54, cardBg, accent, colLabel(), 2, COL_WHITE);
    gfx->setTextSize(1);
    gfx->setTextColor(COL_GREY);
    gfx->setCursor(136, 286);
    gfx->print("EXTRA");
    gfx->setCursor(300, 286);
    gfx->print("FARBE");

    const char *nxtHint = "Alle Extras freigeschaltet!";
    if (lvl < 2) nxtHint = "Lvl 2: Krone & Gold-Farbe";
    else if (lvl < 3) nxtHint = "Lvl 3: Schwebende Herzen";
    else if (lvl < 4) nxtHint = "Lvl 4: Polarlicht-Farbe";
    else if (lvl < 5) nxtHint = "Lvl 5: Blumen-Extra";
    else if (lvl < 6) nxtHint = "Lvl 6: Regenbogen-Farbe";
    else if (lvl < 7) nxtHint = "Lvl 7: Heiligenschein";
    drawCentered(nxtHint, 1, 354, accent);
  }
  drawCentered("Wischen = Seite | Hoch/Runter = Menue", 1, 404, COL_GREY);
}

static void handleQuestTap(int x, int y, uint32_t now) {
  static const int TX[4] = {68, 152, 240, 328};
  static const int TW[4] = {78, 82, 82, 70};
  for (int i = 0; i < 4; i++) {
    if (hitRect(x, y, TX[i], 88, TW[i], 44)) {
      questTab = i;
      return;
    }
  }
  if (questTab < 3) {
    if (!isQuestDone(questTab)) {
      if (hitRect(x, y, 74, 310, 188, 68)) {
        completeQuest(questTab, now);
      } else if (hitRect(x, y, 266, 310, 128, 68)) {
        swapQuest(questTab);
      }
    } else if (!hasValidTime() && hitRect(x, y, 105, 310, 256, 70)) {
      if (questTab == 0) { qOffD = (qOffD + 1) % Q_DAILY_N; prefs.putUShort("qod", qOffD); }
      else if (questTab == 1) { qOffW = (qOffW + 1) % Q_WEEKLY_N; prefs.putUShort("qow", qOffW); }
      else { qOffM = (qOffM + 1) % Q_MONTHLY_N; prefs.putUShort("qom", qOffM); }
    }
  } else {
    if (hitRect(x, y, 73, 282, 156, 54)) {
      accIdx = nextUnlockedAcc(accIdx);
      prefs.putUChar("acc", accIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 237, 282, 156, 54)) {
      colIdx = nextUnlockedColor(colIdx);
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    }
  }
}

// ---------------------------------------------------- Augen
static inline int sc(float v, float scale) { return max(1, (int)roundf(v * scale)); }

static void baseEye(int ex, int ey, uint16_t c, float scale = 1.0f) {
  int dxMax = sc(18, scale), dyMax = sc(12, scale);
  int px = ex + constrain((int)(gx * 0.36f), -dxMax, dxMax);
  int py = ey + constrain((int)(gy * 0.28f), -dyMax, dyMax);

  switch (eyeShape) {
    case 1:  // Kreis (gross & niedlich)
      fCirc(ex, ey, sc(55, scale), c);
      if (pupilOn) {
        fEll(ex, ey + sc(24, scale), sc(32, scale), sc(15, scale), eyeColorLight());
        fCirc(px, py, sc(28, scale), COL_BLACK);
      }
      break;
    case 2: {  // Kapsel
      int rx = sc(46, scale), ry = sc(62, scale);
      fRect(ex - rx, ey - ry + rx, ex + rx, ey + ry - rx, c);
      fCirc(ex, ey - ry + rx, rx, c);
      fCirc(ex, ey + ry - rx, rx, c);
      if (pupilOn) {
        fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), eyeColorLight());
        int prx = sc(22, scale), pry = sc(32, scale);
        fRect(px - prx, py - pry + prx, px + prx, py + pry - prx, COL_BLACK);
        fCirc(px, py - pry + prx, prx, COL_BLACK);
        fCirc(px, py + pry - prx, prx, COL_BLACK);
      }
      break;
    }
    case 3:  // Katze mit glitzerndem Schlitz
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      if (pupilOn) {
        fEll(ex, ey + sc(24, scale), sc(30, scale), sc(15, scale), eyeColorLight());
        fEll(px, py, sc(10, scale), sc(46, scale), COL_BLACK);
      }
      break;
    default:  // Oval (suesses Comic-Auge)
      fEll(ex, ey, sc(48, scale), sc(60, scale), c);
      if (pupilOn) {
        fEll(ex, ey + sc(26, scale), sc(30, scale), sc(16, scale), eyeColorLight());
        fEll(px, py, sc(23, scale), sc(31, scale), COL_BLACK);
      }
  }
  if (pupilOn) {
    fCirc(px - sc(12, scale), py - sc(18, scale), sc(13, scale), COL_WHITE);
    fCirc(px + sc(13, scale), py + sc(15, scale), sc(5, scale), COL_WHITE);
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
      if (pupilOn) fCirc(ex - side * sc(8, es), ey + sc(28, es), sc(7, es), COL_WHITE);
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
    case E_EXHAUSTED: {  // erschoepft (Akku <= 20%): schwere Lider, Augenringe, Schweisstropfen
      int sigh = (int)(3.0f * sinf(now / 750.0f));
      int eyS = ey + sc(6, es) + sigh;
      baseEye(ex, eyS, c, ps * 0.90f);
      int hw = sc(68, es), hh = sc(100, es);
      int topInner = eyS - sc(8, es);
      int topOuter = eyS + sc(8, es);
      fRect(ex - hw, eyS - hh, ex + hw, eyS - sc(12, es), COL_BLACK);
      int outer = ex + side * hw, inner = ex - side * hw;
      fTri(inner, eyS - sc(14, es), outer, topOuter, outer, eyS - sc(14, es), COL_BLACK);
      fLine(inner + side * sc(8, es), topInner, outer - side * sc(6, es), topOuter, sc(7, es), c);
      fArc(ex, eyS + sc(54, es), sc(42, es), sc(14, es), 0.12f * PI, 0.88f * PI, sc(5, es), gfx->color565(95, 105, 128));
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
    snprintf(buf, sizeof(buf), "%s %d", MON_FULL[ti.tm_mon % 12], ti.tm_year + 1900);
    drawCentered(buf, 2, 66, COL_WHITE);
    drawCentered(WD_FULL[ti.tm_wday % 7], 3, 114, accent);

    snprintf(buf, sizeof(buf), "%d", ti.tm_mday);
    drawCentered(buf, 12, 158, COL_WHITE);

    fRect(96, 278, 370, 279, gfx->color565(64, 76, 98));
    snprintf(buf, sizeof(buf), "KW %02d  |  %02d:%02d Uhr", isoWeekNumber(ti), ti.tm_hour, ti.tm_min);
    drawCentered(buf, 2, 298, COL_WHITE);

    int yr = ti.tm_year + 1900;
    bool leap = ((yr % 4 == 0 && yr % 100 != 0) || (yr % 400 == 0));
    snprintf(buf, sizeof(buf), "Tag %d / %d", ti.tm_yday + 1, leap ? 366 : 365);
    drawCentered(buf, 2, 330, COL_GREY);
  } else {
    drawCentered("AKTUELLER TAG", 2, 66, COL_WHITE);
    drawCentered("--", 10, 168, COL_WHITE);
    drawCentered("Zeit via Handy-App senden", 2, 298, COL_GREY);
  }
  drawCentered("Tippen zum Schliessen", 1, 388, COL_GREY);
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
  String j = "{\"dev\":\"buddygo\",\"shape\":" + String(eyeShape) + ",\"mouth\":" + String(mouthSel) +
             ",\"col\":" + String(colIdx) + ",\"ccol\":\"" + String(ccBuf) +
             "\",\"page\":" + String(page) +
             ",\"bt\":" + String(btEnabled ? 1 : 0) + ",\"time\":" + String(hasValidTime() ? 1 : 0) +
             ",\"emo\":" + String(emotionsOn ? 1 : 0) + ",\"mon\":" + String(mouthOn ? 1 : 0) +
             ",\"pup\":" + String(pupilOn ? 1 : 0) + ",\"bri\":" + String(briLevel) +
             ",\"xp\":" + String(qXp) + ",\"lvl\":" + String(questLevel()) +
             ",\"qd\":" + String(isQuestDone(0) ? 1 : 0) + ",\"qw\":" + String(isQuestDone(1) ? 1 : 0) +
             ",\"qm\":" + String(isQuestDone(2) ? 1 : 0) + ",\"qtot\":" + String(qDoneD + qDoneW + qDoneM) +
             ",\"qstr\":" + String(qStreak) + ",\"qbdg\":" + String(qBadges) +
             ",\"acc\":" + String(accIdx) +
             ",\"bat\":" + String(battPresent ? (int)battPct : -1) + "}";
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
  if (k == "shape") {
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
    page = P_QUEST;
    prevMainPage = P_QUEST;
    setPage = 0;
  } else if (k == "qtab") {
    questTab = constrain((int)v.toInt(), 0, 3);
    page = P_QUEST;
    prevMainPage = P_QUEST;
    setPage = 0;
  } else if (k == "qdone") {
    completeQuest(constrain((int)v.toInt(), 0, 2), now);
  } else if (k == "qskip") {
    uint8_t qt = (uint8_t)constrain((int)v.toInt(), 0, 2);
    swapQuest(qt);
    questTab = qt;
    page = P_QUEST;
    prevMainPage = P_QUEST;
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
  } else if (k == "pup") {
    pupilOn = (v.toInt() != 0);
    prefs.putBool("pup", pupilOn);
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
    drawCentered("BUDDYGO MENUE 1/2", 2, 42, accent);

    const char *btLbl = !btEnabled ? "BT: Aus" : (bleConnected ? "BT: Verbunden" : "BT: Bereit (BuddyGo)");
    drawBtn(73, 82, 320, 54, cardBg, bleConnected ? accent : (btEnabled ? greenBd : cardBd), btLbl, 2, COL_WHITE);

    drawTwoLineBtn(58, 148, 170, 54, cardBg, emotionsOn ? greenBd : cardBd, "EMOTIONEN", emotionsOn ? "An" : "Aus");
    drawTwoLineBtn(238, 148, 170, 54, cardBg, mouthOn ? greenBd : cardBd, "MUND", mouthOn ? "An" : "Aus");

    drawTwoLineBtn(58, 214, 170, 54, cardBg, pupilOn ? greenBd : cardBd, "PUPILLE", pupilOn ? "An" : "Aus");
    drawTwoLineBtn(238, 214, 170, 54, cardBg, accent, "HELLIGKEIT", BRI_LABELS[briLevel]);

    drawBtn(123, 282, 220, 50, cardBg, accent, "Aussehen >", 2, COL_WHITE);

    if (statusMsg.length() && (int32_t)(statusMsgUntil - now) > 0) {
      drawCentered(statusMsg.c_str(), 2, 350, accent);
    } else if (battPresent) {
      char bmsg[32];
      snprintf(bmsg, sizeof(bmsg), battCharging ? "Akku: %d%% (laedt)" : "Akku: %d%%", (int)battPct);
      drawCentered(bmsg, 2, 350, lowBattMode ? gfx->color565(245, 70, 75) : accent);
    } else {
      drawCentered(hasValidTime() ? "Zeit: Synchron" : "Unterwegs: Offline-Quests aktiv", 1, 354, COL_GREY);
    }
    drawCentered("^ Aussehen | v Zurueck", 1, 384, COL_GREY);
    drawCentered("BLE-Name: BuddyGo", 1, 402, COL_GREY);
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
    drawTwoLineBtn(239, 170, 164, 60, cardBg, accIdx ? accent : cardBd, "EXTRA", ACC_NAMES[accIdx]);

    drawBtn(123, 254, 220, 54, cardBg, accent, "< Zurueck (1/2)", 2, COL_WHITE);
    drawCentered("v Seite 1 | ^ Zurueck", 1, 388, COL_GREY);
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
      pupilOn = !pupilOn;
      prefs.putBool("pup", pupilOn);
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
    if (hitRect(x, y, 63, 96, 164, 60)) {
      eyeShape = (eyeShape + 1) % SHAPE_N;
      prefs.putUChar("shape", eyeShape);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 96, 164, 60)) {
      colIdx = nextUnlockedColor(colIdx);
      prefs.putUChar("col", colIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 63, 170, 164, 60)) {
      mouthSel = (mouthSel + 1) % MOUTH_N;
      prefs.putUChar("mouth", mouthSel);
      updateBleStateChar();
    } else if (hitRect(x, y, 239, 170, 164, 60)) {
      accIdx = nextUnlockedAcc(accIdx);
      prefs.putUChar("acc", accIdx);
      updateBleStateChar();
    } else if (hitRect(x, y, 123, 254, 220, 54)) {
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

    if (ax >= ay && ax > 90 && dur < 800) {  // horizontales Wischen: Augen <-> Quests
      lastGlobalTap = 0;
      if (page == P_SETTINGS) {
        page = prevMainPage;
      } else {
        page = (page + (dxl < 0 ? 1 : MAIN_PAGE_N - 1)) % MAIN_PAGE_N;
      }
      setPage = 0;
      joyUntil = 0;
      updateBleStateChar();
      return;
    }

    // Doppeltippen irgendwo auf dem Bildschirm -> Aktueller Tag Overlay
    bool isShortTap = (dur < 450 && moved < 55);
    if (isShortTap && lastGlobalTap > 0 && t0 >= lastGlobalTap && (t0 - lastGlobalTap) <= 650 && lastTapPage == page) {
      lastGlobalTap = 0;
      dayOverlayActive = true;
      dayOverlayAt = now;
      joyUntil = 0;
      return;
    }

    if (isShortTap) {
      lastGlobalTap = lastSeen;
      lastTapPage = page;
    } else {
      lastGlobalTap = 0;
    }

    if (page == P_QUEST) {
      if (dur < 450 && moved < 55) handleQuestTap(lxLog, lyLog, now);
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

// ---------------------------------------------------- Setup / Loop
void setup() {
  Serial.begin(115200);
  randomSeed((uint32_t)micros() ^ (uint32_t)ESP.getEfuseMac());
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
  tzset();
  pinMode(BOOT_PIN, INPUT_PULLUP);
  prefs.begin("buddygo", false);
  rotK = prefs.getUChar("rot", 1) & 3;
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
  pupilOn = prefs.getBool("pup", false);

  gfx = new Arduino_Canvas(W, H, panel, 0, 0, rotK);
  if (!gfx->begin()) Serial.println("Display-Init fehlgeschlagen (PSRAM aktiv?)");
  panel->setBrightness(BRI_VALS[briLevel]);
  gfx->setTextWrap(false);
  gfx->fillScreen(COL_BLACK);
  gfx->flush();

  Wire.begin(I2C_SDA, I2C_SCL);
  initPMU();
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
  handleButton(now);
  handleTouch(now);

  if (dayOverlayActive && (now - dayOverlayAt > 30000)) dayOverlayActive = false;

  if (now - lastFrame < 33) return;
  lastFrame = now;
  update(now);
  gfx->fillScreen(COL_BLACK);
  if ((int32_t)(questCelebUntil - now) > 0) drawQuestCelebOverlay(now);
  else if (dayOverlayActive) drawDayOverlay(now);
  else if (page == P_QUEST) drawQuestPage(now);
  else if (page == P_SETTINGS) drawSettingsPage(now);
  else drawEyesPage(now);
  gfx->flush();
}

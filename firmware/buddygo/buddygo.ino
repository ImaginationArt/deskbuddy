<!doctype html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>DeskBuddy Studio</title>
<script src="https://accounts.google.com/gsi/client" async defer></script>
<style>
  :root{
    --bg:#0d1016; --card:#161b24; --card2:#1e2532; --border:#2a3344;
    --text:#eef2f7; --muted:#91a0b6; --accent:#4ea1ff; --ok:#22c55e; --bad:#ef4444;
  }
  *{box-sizing:border-box}
  body{
    margin:0; font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;
    background:var(--bg); color:var(--text); padding:14px 14px 48px;
  }
  .wrap{max-width:540px; margin:0 auto; display:flex; flex-direction:column; gap:14px}
  .card{
    background:var(--card); border:1px solid var(--border); border-radius:18px; padding:16px;
  }
  h1{margin:0; font-size:21px; letter-spacing:-.2px}
  h2{margin:0 0 10px; font-size:16px; color:#c8d4e6}
  .sub{font-size:13px; color:var(--muted); margin-top:4px}
  .row{display:flex; gap:8px; align-items:center; flex-wrap:wrap}
  .between{justify-content:space-between}
  button{
    border:0; border-radius:12px; padding:11px 14px; font-size:14px; font-weight:600;
    cursor:pointer; color:#fff; background:#293244; transition:transform .08s, background .15s;
  }
  button:active{transform:scale(.97)}
  button.primary{background:var(--accent); color:#071324}
  button.ok{background:#198754}
  button.danger{background:#b91c1c}
  button.ghost{background:var(--card2); border:1px solid var(--border); color:var(--text)}
  button.active{outline:2px solid #fff; background:#2e5cb8}
  button:disabled{opacity:.45; cursor:not-allowed}
  .pill{
    display:inline-flex; align-items:center; gap:6px; font-size:12px; font-weight:600;
    padding:5px 10px; border-radius:999px; background:#232b3a; color:var(--muted);
  }
  .dot{width:8px; height:8px; border-radius:50%; background:var(--bad)}
  .dot.on{background:var(--ok)}
  .warn{
    background:#311e14; border:1px solid #7c4a1d; color:#ffd7a8; border-radius:12px;
    padding:10px 12px; font-size:13px; line-height:1.45; display:none;
  }
  .previewBox{display:flex; flex-direction:column; align-items:center; margin:8px 0 12px}
  #previewCanvas{
    width:270px; height:270px; border-radius:50%; background:#07090d;
    box-shadow:0 12px 32px rgba(0,0,0,.55);
  }
  .slots{display:grid; grid-template-columns:repeat(3,1fr); gap:8px; margin-bottom:12px}
  .slotBtn{
    padding:8px 6px; font-size:12px; text-align:center; background:var(--card2);
    border:1px solid var(--border); border-radius:12px; color:var(--text);
  }
  .slotBtn.active{border-color:#fff; background:#233863}
  .slotBtn small{display:block; color:var(--muted); font-weight:400; white-space:nowrap; overflow:hidden; text-overflow:ellipsis}
  .figGrid{display:grid; grid-template-columns:repeat(4,1fr); gap:8px; margin:8px 0 12px}
  .figBtn{
    padding:6px 4px; background:#fff; border-radius:14px; display:flex; flex-direction:column;
    align-items:center; gap:2px; border:3px solid transparent;
  }
  .figBtn.active{border-color:var(--accent); box-shadow:0 0 0 2px #fff}
  .figBtn canvas{width:56px; height:56px}
  .figBtn span{font-size:10px; color:#1c2430; font-weight:700; text-align:center; line-height:1.1}
  .swatches{display:flex; gap:8px; flex-wrap:wrap; align-items:center; margin:8px 0 12px}
  .sw{width:32px; height:32px; border-radius:50%; padding:0; border:2px solid #0d1016}
  .sw.active{outline:2px solid #fff; outline-offset:2px}
  input[type=color]{
    width:44px; height:34px; border:0; border-radius:10px; background:transparent; padding:0; cursor:pointer;
  }
  input[type=text]{
    width:100%; padding:12px 14px; border-radius:12px; border:1px solid var(--border);
    background:#0f131b; color:#fff; font-size:16px; margin:6px 0 10px;
  }
  .presetGrid{display:grid; grid-template-columns:repeat(2,1fr); gap:8px}
  .presetBtn{
    display:flex; align-items:center; gap:8px; padding:8px 10px; border-radius:12px;
    background:var(--card2); border:1px solid var(--border); text-align:left; font-size:13px;
  }
  .presetBtn canvas{width:34px; height:34px; background:#fff; border-radius:50%; flex-shrink:0}
  .dndRow{display:grid; grid-template-columns:1fr 1fr; gap:8px; margin-top:10px}
  select{
    padding:10px 12px; border-radius:12px; border:1px solid var(--border);
    background:#0f131b; color:#fff; font-size:14px; font-weight:600;
  }
  .ctrlGrid{display:flex; flex-wrap:wrap; gap:6px; margin-bottom:10px}
  .ctrlGrid button{padding:8px 11px; font-size:13px}
  .toast{
    position:fixed; left:50%; bottom:16px; transform:translateX(-50%);
    background:#1f2937; color:#fff; border:1px solid #3b4b66; padding:10px 16px;
    border-radius:999px; font-size:13px; font-weight:600; opacity:0; pointer-events:none;
    transition:opacity .2s; z-index:99;
  }
  .toast.show{opacity:1}
  .evList{margin:10px 0 0; display:flex; flex-direction:column; gap:6px}
  .evItem{
    display:flex; gap:8px; align-items:center; padding:8px 10px;
    border-radius:10px; background:#0f131b; border:1px solid var(--border); font-size:13px;
  }
  .evTime{color:var(--accent); font-weight:700; min-width:62px}
  details{margin-top:10px; font-size:13px; color:var(--muted)}
  summary{cursor:pointer; color:#c8d4e6; font-weight:600}
  .xpTrack{width:100%; height:10px; border-radius:999px; background:#0f131b; border:1px solid var(--border); overflow:hidden; margin:8px 0}
  .xpFill{height:100%; width:0%; background:linear-gradient(90deg,#4ea1ff,#22c55e); border-radius:999px; transition:width .25s}
  .badgeGrid{display:grid; grid-template-columns:repeat(3,1fr); gap:8px; margin:8px 0 12px}
  .badgePill{
    padding:8px 6px; border-radius:12px; background:#0f131b; border:1px solid var(--border);
    text-align:center; font-size:12px; color:var(--muted); font-weight:600;
  }
  .badgePill.on{background:#182b24; border-color:#22c55e; color:#d8ffe9}
  .qBtnRow{display:grid; grid-template-columns:1fr; gap:8px; margin-top:8px}
</style>
</head>
<body>
<div class="wrap">
  <div class="card">
    <div class="row between">
      <div>
        <h1>DeskBuddy Studio</h1>
        <div class="sub">DeskBuddy &amp; BuddyGo Studio — Quests, Moods &amp; Steuerung</div>
      </div>
      <span class="pill"><span id="btDot" class="dot"></span><span id="btText">Getrennt</span></span>
    </div>
    <div class="row" style="margin-top:12px">
      <button id="btnConn" class="primary" onclick="toggleConnect()">Mit Buddy verbinden</button>
      <button class="ghost" onclick="syncTime()">Uhrzeit senden</button>
    </div>
    <div id="btWarn" class="warn" style="margin-top:10px"></div>
    <div id="buddyGoBanner" style="display:none;margin-top:12px;padding-top:12px;border-top:1px solid var(--border)">
      <div class="sub" style="color:#a9f5cb;font-weight:600;margin-bottom:8px">BuddyGo-Modus aktiv (Gesichter &amp; Quests)</div>
      <div class="row">
        <span class="sub" style="margin:0">Helligkeit:</span>
        <button class="ghost" id="briBtn0" onclick="sendCmd('bri=0','Helligkeit: Eco')">Eco</button>
        <button class="ghost" id="briBtn1" onclick="sendCmd('bri=1','Helligkeit: Mittel')">Mittel</button>
        <button class="ghost" id="briBtn2" onclick="sendCmd('bri=2','Helligkeit: Hell')">Hell</button>
      </div>
    </div>
  </div>

  <div class="card" id="cardQuests">
    <div class="row between">
      <h2>Buddy Quests (RPG)</h2>
      <span class="pill" id="qLvlPill">Lvl 1</span>
    </div>
    <div class="row between" style="margin-top:4px">
      <b id="qTitle" style="font-size:14px;color:#eef2f7">Neugieriger Funken</b>
      <span class="sub" id="qXpText" style="margin:0">0 XP</span>
    </div>
    <div class="xpTrack"><div class="xpFill" id="qXpFill"></div></div>
    <div class="sub" id="qStats">Erledigt: 0 | Aktive Tage: 0 (kein Druck, verfällt nie)</div>
    <div class="qBtnRow">
      <div class="row">
        <button id="btnQDaily" class="ok" style="flex:1" onclick="sendCmd('qdone=0','Tages-Quest erledigt!')">Täglich (+20 XP) — Offen</button>
        <button id="btnSDaily" class="ghost" onclick="sendCmd('qskip=0','Neue Tages-Quest gewählt')">Tauschen</button>
      </div>
      <div class="row">
        <button id="btnQWeekly" class="ok" style="flex:1" onclick="sendCmd('qdone=1','Wochen-Quest erledigt!')">Wöchentlich (+50 XP) — Offen</button>
        <button id="btnSWeekly" class="ghost" onclick="sendCmd('qskip=1','Neue Wochen-Quest gewählt')">Tauschen</button>
      </div>
      <div class="row">
        <button id="btnQMonthly" class="ok" style="flex:1" onclick="sendCmd('qdone=2','Monats-Quest erledigt!')">Monatlich (+100 XP) — Offen</button>
        <button id="btnSMonthly" class="ghost" onclick="sendCmd('qskip=2','Neue Monats-Quest gewählt')">Tauschen</button>
      </div>
      <button class="ghost" onclick="sendCmd('goquest=1','Quest-Seite geöffnet')">Quests am Buddy zeigen</button>
    </div>
    <div class="sub" style="margin-top:12px">Sammel-Abzeichen</div>
    <div id="qBadgeGrid" class="badgeGrid"></div>
    <div class="sub">Freigeschaltete Extras</div>
    <div id="qAccBtns" class="ctrlGrid" style="margin-top:6px"></div>
    <div class="sub">Spezial-Augenfarben</div>
    <div id="qSpecCols" class="ctrlGrid" style="margin-top:6px;margin-bottom:0"></div>
  </div>

  <div class="card deskOnly" id="cardGcal">
    <div class="row between">
      <h2>Google Kalender</h2>
      <span class="pill"><span id="gcalDot" class="dot"></span><span id="gcalStatus">Nicht verbunden</span></span>
    </div>
    <div class="sub">Zeigt Termine auf der eigenen Termin-Seite am Buddy — dort bleiben sie stehen, bis du sie als ERLEDIGT bestätigst.</div>
    <div id="gcalWarn" class="warn" style="margin:8px 0"></div>
    <div class="row" style="margin-top:10px">
      <button id="btnGcalConn" class="primary" style="flex:1" onclick="connectGoogleCalendar()">Mit Google Kalender verbinden</button>
      <button id="btnGcalSync" class="ghost" style="display:none" onclick="syncGoogleCalendar(false)">Synchronisieren</button>
      <button id="btnGcalDisc" class="ghost" style="display:none" onclick="disconnectGoogleCalendar()">Trennen</button>
      <button class="ghost" onclick="sendCmd('gocal=1','Termin-Seite geöffnet')">Termin-Seite öffnen</button>
      <button class="ghost" onclick="sendCmd('evclear=force','Termine geleert')">Leeren</button>
    </div>
    <div class="row between" style="margin-top:10px">
      <label class="row" style="font-size:13px;color:#c8d4e6;cursor:pointer">
        <input type="checkbox" id="gcalAuto" onchange="toggleGcalAuto()"> Auto-Sync alle 15 Min
      </label>
      <label class="ghost" style="padding:7px 10px;border-radius:10px;font-size:12px;font-weight:600;cursor:pointer">
        .ics-Datei laden
        <input type="file" accept=".ics" style="display:none" onchange="importIcsFile(event)">
      </label>
    </div>
    <div id="evPreview" class="evList"></div>
    <details id="gcalSetupDetails">
      <summary>Einrichtung (Entwickler Client-ID &amp; Alternativen)</summary>
      <div id="gcalCidWrap" style="margin-top:8px">
        <div class="sub" style="margin-bottom:4px">1. OAuth 2.0 Client-ID (einmalig für dich/deine GitHub-Pages-URL):</div>
        <input id="gcalClientId" type="text" placeholder="Google OAuth Client-ID (...apps.googleusercontent.com)" oninput="saveGcalClientId()">
        <div style="font-size:12px;color:var(--muted);line-height:1.45;margin-bottom:10px">
          • <b>console.cloud.google.com</b> → Google Calendar API aktivieren<br>
          • OAuth-Client-ID (Typ: <i>Webanwendung</i>) erstellen<br>
          • Autorisierte JavaScript-Quelle eintragen (z. B. <code>https://imaginationart.github.io</code> oder <code>http://localhost:8000</code>)<br>
          • Tipp: Sobald du sie als <code>DEFAULT_GOOGLE_CLIENT_ID</code> in dieser HTML-Datei speicherst, sehen Endnutzer diesen Schritt gar nicht mehr.
        </div>
      </div>
      <div class="sub" style="margin-top:6px">Alternative: Google Apps Script Web-App URL</div>
      <input id="gcalUrl" type="text" placeholder="Google Apps Script Web-App URL (https://script.google.com/...)" oninput="saveGcalUrl()">
      <div class="row" style="margin-top:4px">
        <button class="ghost" onclick="syncAppsScriptCalendar(false)">Apps-Script synchronisieren</button>
        <button class="ghost" onclick="copyGcalScript()">Script-Code kopieren</button>
      </div>
    </details>
  </div>

  <div class="card deskOnly" id="cardCustomMoods">
    <h2>Eigene Moods erstellen (Slots 1-6)</h2>
    <div class="sub">Wähle Figur, Ringfarbe und Text. Mit Tippen am Buddy wechselst du durch alle Moods.</div>

    <div class="previewBox">
      <canvas id="previewCanvas" width="466" height="466"></canvas>
    </div>

    <div id="slotRow" class="slots"></div>

    <div class="sub">1. Doodle Mood Sprite wählen:</div>
    <div id="figGrid" class="figGrid"></div>

    <div class="sub">2. Ringfarbe wählen:</div>
    <div class="swatches" id="ringSwatches"></div>

    <div class="sub">3. Text (max. 39 Zeichen — bei "Wann Feierabend?" direkt im Schild):</div>
    <input id="moodText" type="text" maxlength="39" placeholder="z. B. Im Meeting bis 15 Uhr" oninput="onTextEdit()">

    <div class="row">
      <button class="primary" style="flex:1" onclick="saveSlotToBuddy()">Auf DeskBuddy speichern</button>
      <button class="danger" onclick="deleteSlotOnBuddy()">Slot löschen</button>
    </div>
  </div>

  <div class="card deskOnly" id="cardPresets">
    <h2>Doodle Mood Sprites &amp; Rot/Grün-Status</h2>
    <div id="presetGrid" class="presetGrid"></div>
    <div class="dndRow">
      <button class="danger" onclick="sendCmd('dnd=0')">Bitte nicht stören (Rot)</button>
      <button class="ok" onclick="sendCmd('dnd=1')">Ansprechbar (Grün)</button>
    </div>
  </div>

  <div class="card deskOnly" id="cardDailyQuote">
    <h2>Kalenderspruch (Vormittags)</h2>
    <div class="sub">Erscheint 1× täglich vormittags auf der Hauptseite, bis am Buddy OK getippt wird:</div>
    <div class="row" style="margin:8px 0 12px">
      <select id="qHourSel"></select>
      <button class="ghost" onclick="saveQHour()">Uhrzeit speichern</button>
      <button class="primary" onclick="sendCmd('qtest=1','Heutiger Kalenderspruch gestartet!')">Heutigen Spruch zeigen</button>
    </div>
    <div class="sub">Stil der Kalendersprüche:</div>
    <div class="ctrlGrid" style="margin-top:6px;margin-bottom:0">
      <button class="ghost" onclick="sendCmd('tone=0')">Demotivation (365)</button>
      <button class="ghost" onclick="sendCmd('tone=1')">Lieb</button>
      <button class="ghost" onclick="sendCmd('tone=2')">Gemischt</button>
    </div>
  </div>

  <div class="card">
    <h2>Buddy-Einstellungen</h2>
    <div class="sub">Seite</div>
    <div class="ctrlGrid" id="pageBtns">
      <button class="ghost" onclick="sendCmd('goeyes=1')">Augen</button>
      <button class="ghost" onclick="sendCmd('goquest=1')">Quests</button>
      <button class="ghost deskOnlyBtn" onclick="sendCmd('page=1')">Moods</button>
      <button class="ghost deskOnlyBtn" onclick="sendCmd('gocal=1')">Kalender</button>
      <button class="ghost deskOnlyBtn" onclick="sendCmd('page=4')">Uhr</button>
      <button class="ghost deskOnlyBtn" onclick="sendCmd('page=5')">Spruch</button>
      <button class="ghost deskOnlyBtn" onclick="sendCmd('page=6')">Menü</button>
    </div>
    <div class="sub">Augenfarbe</div>
    <div class="swatches" id="eyeSwatches"></div>
    <div class="sub">Augenform</div>
    <div class="ctrlGrid" id="shapeBtns">
      <button class="ghost" onclick="sendCmd('shape=0')">Oval</button>
      <button class="ghost" onclick="sendCmd('shape=1')">Kreis</button>
      <button class="ghost" onclick="sendCmd('shape=2')">Kapsel</button>
      <button class="ghost" onclick="sendCmd('shape=3')">Katze</button>
    </div>
    <div class="sub">Mund</div>
    <div class="ctrlGrid" id="mouthBtns">
      <button class="ghost" onclick="sendCmd('mouth=0')">Katze</button>
      <button class="ghost" onclick="sendCmd('mouth=1')">Fledermaus</button>
      <button class="ghost" onclick="sendCmd('mouth=2')">Lächeln</button>
      <button class="ghost" onclick="sendCmd('mouth=3')">Grinsen</button>
      <button class="ghost" onclick="sendCmd('mouth=4')">Zunge</button>
      <button class="ghost" onclick="sendCmd('mouth=5')">Staunen</button>
      <button class="ghost" onclick="sendCmd('mouth=6')">Flach</button>
    </div>
    <div class="sub">Optionen</div>
    <div class="ctrlGrid">
      <button class="ghost" onclick="toggleOpt('emo')">Emotionen An/Aus</button>
      <button class="ghost" onclick="toggleOpt('mon')">Mund An/Aus</button>
      <button class="ghost" onclick="toggleOpt('pup')">Pupille An/Aus</button>
      <button class="ghost" onclick="sendCmd('gaze=-1')">Schau links</button>
      <button class="ghost" onclick="sendCmd('gaze=1')">Schau rechts</button>
    </div>
  </div>
</div>
<div id="toast" class="toast"></div>

<script>
const BLE_SVC_UUID   = "4fafc201-1fb5-459e-8fcc-c5c9c331914b";
const BLE_CMD_UUID   = "beb5483e-36e1-4688-b7f5-ea07361b26a9";
const BLE_STATE_UUID = "beb5483e-36e1-4688-b7f5-ea07361b26aa";
const DOODLE_DATA = {"signCx":227,"signCy":135,"signW":201,"sprites":[{"id":0,"w":221,"h":288,"x0":117,"y0":165,"ring":"#F582B9","acc1":"#5AC8FF","acc2":"#000000","title":"Mir geht's gut","rle":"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RSRFPz8rRSRFPz8rRSRFPz8rRSREPz8sRSREPz8sRSREPz8tRCREPz8tRCNFPz8tRCNFPz8tRSJFPz8tRSJFPz8tRSJEPz8uRSJEPz8uRSJEPz8uRSJEPz8uRSJEPz8uRSFFPz8uRSFFPz8uRSFFPz8uRSFFPz8uRSFEPz8vRSFEPz8vRSBFPz8vRh9FPz8wRR9FPz8wRR9FPz8wRR9FPz8wRR9EPz8xRR9EPz8xRR9EPz8xRR9EPz8xRR9EPz8xRR5FPz8xRR5FPz8xRR5FPz8xRR5FPz8xRR5FPz8yRB5FPz8yRB5EPz8zRB1FPz8zRB1FPz8zRB1FPz8zRB1FPz8zRB1FPz8zRRxFPz8zRRxFPz8zRRxFPz8zRRxFPz8zRRxFPz8zRRtFPz80RRtFPz80RRtFPz80RRtFPz80RRtFPz80RRtFPz80RRtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RBtFPz81RA=="},{"id":1,"w":296,"h":282,"x0":117,"y0":171,"ring":"#78C3F5","acc1":"#000000","acc2":"#000000","title":"Moin","rle":"PzJaPz8/PwVoPz8/OnA/Pz8xej8/Pyl/QT8/PyJ/Rz8/Pxx/TT8/PxdeE14/Pz8SWSNZPz8/DVYsVz8/PwhWM1U/Pz8EUzxTPz8/AFI/A1E/PzxRPwlQPz84UD8OUD8/NFA/E04/PzJPPxdNPz8vTz8bTD8/LU4/Hk0/PylOPyJMPz8nTT8mSz8/JE0/Kko/PyJMPy1KPz8fTD8wSj8/HUw/M0k/PxtLPzZJPz8ZSz84ST8/F0s/Okk/PxVKPz1IPz8TSz8/SD8/EUs/PwFIPz8PSj8/A0g/Pw5KPz8FSD8/DEo/LUMVRz8/C0o/LEcTSD8/Ckk/LEkTRz8/CUk/LEoTRz8/CEk/LUsTRz8/Bkk/LksTRz8/BUk/L0sURj8/BEk/MEsURz8/Akk/MUoVRz8/Akg/M0kVRz8/AUg/NUcXRj8/AEk/NkQZRj8/AEg/PxZGPz9IL0Q/IkY/PkgvRz8gRj89SS5IPx9HPz1ILko/Hkc/PEgvSj8eRj89RzBLPxxHPzxIMEs/G0g/PEcxSj8cRz88SDFKPxtIPztIM0g/G0g/PEc1Rj8bST87SDdDPxpKPzxHPz8WSj88SD8/FEs/PUc/PxNMPz1IPz8STD8+Rz8/EU0/Pkg/Pw5OPz8ARz8/Dk4/PwFHKUQ/HFA/PwFHKUY/F1I/PwNHKUg/E1I/PwRHKUs/DFU/PwZHKkw/B1Y/PwhHKk4/AVg/PwlHLFA4Wz8/DEYuUjFdPz8NRzBWI2Q/Pw5HMl0Pbz8/DkY1f1s/Pw1HN39MBUc/PwxHOn9FCUc/PwtIPX0PRj8/C0c/AnMVRz8/Ckc/BmobRj8/CkY/D1glRz8/CEc/Pw5HPz8IRz8/D0Y/PwhHPz8PRj8/B0c/PxBHPz8GRz8/EUY/PwZHPz8RRj8/BUc/PxJHPz8ERz8/Ekc/PwRHPz8TRj8/BEY/PxRHPz8CRz8/FEc/PwJHPz8VRj8/Akc/PxVHPz8BRj8/Fkc/PwBHPz8WRz8/AEc/PxdGPz8ARj8/GEc/Pkc/PxhHPz5HPz8YRz8+Rz8/GUY/PkY/PxpHPz1GPz8aRz88Rz8/G0Y/PEc/PxtGPUQ5Rz8/G0c7RjhGG0U/Okc6SDZHG0Y/OkY5STZHGkg/OUY5SjVHGUo/OEc4SjVGGks/N0c4SjVGGks/N0c4SjRHGks/OEY4SzNHG0s/N0Y4SzNHG0s/N0c4SjNHHEs/N0Y4SjNGHUs/N0Y4SjJHHkoZSD8URjlJMkceSxJPPxNHOEkyRx9KC1c/Ekc4SjFHH0oFXT8TRjhLAGAORiBuPxNGOG8MRiFtPxNGOHAKRyFtPxNHNnEKRyFtPxNHNXMJRyBsPxZGNHMKRx9sPxdGM3QKRiBlPx5HMnQKRh9fPyVHMXQLRh9ZPytHMXIMRx5XPy9GMVgmRx5XPy9GMFkmRx1YPy9HL1kmRh5ZPy5HL1kmRh5ZPy5HL1kmRh5ZPy5HL1klRx5ZPy9GL1klRx5ZPy9GL1klRx5ZPy9HLlklRh9ZPy9HLlklRiBYPy9HLlklRiBYPzBGLlgmRiBXPzFGLlglRyFWPzFHLVcmRyFVPzJHLFcnRyJUPzJHLFYoRyNSPzNHLFUpRiVQPzVGK1QrRiVOPzdGK0c4RiRNPzlHKUg4RiRHPz9HKUc5RiRHPz9HKUc4RyRGPz8ARyhHOUcjRz8/AUYoRzlGJEc/PwFGJ0c6RiRGPz8CRidHOkYjRz8/AkcmRjtGI0c/PwNGJUc6RyNHPz8DRiVHOkcjRj8/BEYkRztHI0Y/PwRGJEc7RyJHPz8ERyJHPEYjRz8/BEciRzxGI0c/PwRHIUg8RiNGPz8GRiFHPUYiRz8/BkYhRz1GIkc/PwZHH0c+RiJGPz8HRx9HPUciRj8/B0geRz1HIUc/PwhIHEc+RyFHPz8ISBxHPkchRz8/CEkaRz9HIUY/PwlKGUc/RyBHPz8JShlHP0YhRz8/CUsXRz8ARyBGPz8KTBZHPwBHH0c/PwtMFEc/AUgeRz8/C0wURz8BSR1GPz8MTRJHPwFLHEY/PwxOEUc/AUsbRz8/DE8QRz8BTBpHPz8MTw9HPwJNGUY/Pw1QDkc/Ak4YRj8/DVEMRz8DTxZHPz8NUgtHPwNQFUY/Pw9GAUgKSD8DURRGPz8PRgJICUc/BFISRz8/D0YCSQhHPwRGAkkRRz8/D0YDSAdHPwVGA0gRRj8/EEcDSAZHPwRHA0kQRj8/EEcESARHPwVHBEkORz8/EEcESQNHPwVHBUkNRz8/EUYFSQFIPwVHBkkMRj8/EkYGSQBHPwZHB0kKRz8/EkYHUT8GRwhJCUc/PxJHB08/B0cJSQhGPz8TRwdPPwdHCkkGRz8/E0cITT8IRwtJBUc/PxNHCUw/CEcMSQRHPz8TRwpKPwlGDUoCRz8/FEcKST8KRg5KAUc/PxVGC0g/CkYQUj8/FUYNRT8LRhBRPz8WRg9BPw1GEVA/PxZHPx5GEk4/PxdHPx5GE00/PxdHPx5GFEw/PxdHPx5GFUo/PxhHPx1HF0c/PxpGPx1HGEU/PxtGPx1HPz86Rj8dRz8/OkY/HUc/PzpGPx1HPz86Rz8cRz8/Okc/HEc/PzpHPxxHPz87Rj8cRz8/O0Y/HEY/PzxGPxxGPz88Rj8cRj8/PEY/HEY/PzxHPxtGPz88Rz8bRj8/PEc/G0Y/PzxHPxtGPz88Rz8bRj8/PEc/G0Y/Pz1GPxpHPz89Rj8aRz8/PUY/Gkc/Pz1GPxpHPz89Rj8aRz8/PUY/Gkc/Pz1HPxlHPz8+Rj8ZRz8/PkY/GUc/Pz5GPxlHPz8+Rj8ZRz8/PkY/GUc/Pz5GPxlHPz8+Rj8ZRz8/PkY/GUY/Pz9HPxhGPz8/Rz8YRj8/P0c/GEY/Pz8ARj8YRj8/PwBGPxhGPz8/AEY/GEY/Pz8ARj8YRj8/PwBGPxhGPz8/AEY/GEY/Pz8ARj8YRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AUU/GEY/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxdGPz8/AEc/F0Y/Pz8ARz8XRj8/PwBHPxc="},{"id":2,"w":199,"h":277,"x0":138,"y0":176,"ring":"#FAC35A","acc1":"#000000","acc2":"#000000","title":"Brauche Kaffee","rle":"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"},{"id":3,"w":231,"h":253,"x0":114,"y0":159,"ring":"#B491F5","acc1":"#000000","acc2":"#000000","title":"Brauche Urlaub","rle":"Pz8/BkM/Pz8hRD8/PyFFOkE/PyJFOkM/PyFFOUQ/PyBFOkU/Px5GO0Q/Px5FPEU/PxxFPkQ/PxtGPkU/PxpFPwBFPz8YRj8ART8/GEU/AkU/PxZFPwNFPz8VRj8ERT8/FEU/BUY/PxJFPwdFPz8SRT8HRj8/EEU/CUU/Pw9GPwlGPz8ORT8LRT8/DUU/DUU/PwxFPw1FPz8LRT8PRT8/CUY/D0U/C0Y2RT8RRT8CVyxFPxJFP10pRT8TRDtkJUU/FEQ5aCREJkIrQzZTB1EjQiZEPyNNFk0/CEY/IUseSj8GRz8fSiNKPwJIAkE/GUooSD9JAkQ/FkgtSDxJAkc/EkgxRzlJBEg/EEgzRzdJBkk/DUc2RzVICUo/CUc6RjJJC0o/B0c0RAJGMEkOSj8ERzRGAkYtSRJKPwFGNUcDRitIFUo/RgdBLEcERSlJGEo8RgZFF0YLRwVFJ0gcSjlGB0YSTQhHBkUlSB9JN0YHRxBRB0UIRCRIIUo0RghIDVUHQgpEIkclSjFGCUcNWBNFIkUoSDBFDEYLWxNEIkMrSC5GDEUKXhJFI0AuRi5FD0ELYBJEPxVDLkUdYhFFPz8GRR1kEUQ/PwVFHWUSRD8/BEUcZxFEPz8DRRxoEkQ/PwFFHWkRRD8/AUQdaxBEPz8ARRxsEUQ/P0QcbRFEPz5EHW4RQz89RRxvEUQ/PEQccRBEPztFHHEQRD8XQiBEHHIRQz8XQx5FHHMQRD8VRB5EHHQQRD8KQQhEHUQcdRBEPwlDB0QdRBx1EUM/CEUFRRxFG3YRQz8IRgRFHEQcdxBEIkMhRQREHEUbeBBEIUQiRQNEHEQceBBEIUQiRgJEHEQbeRBEIUQjRgFEG0QceRFDIUQkTBtEHHkRRCBECEIZSxtEG3oRRCBEBkUZShpEHHsQRCBEBUYQRQJJG0QbfBBEH0UERw9TG0McfBBEH0UDRxBTGkQcfBBEH0QDRxFTGkQbfRBEH0UBRxRSGUQbfRBEH0UARhlPGUMbfhBEH0wfSxdEG34QRB9LJ0UWRBt+EEQfSgdBH0UVRBp/EEQfSQVFHkYURBp/EEQfSQFJH0UURBp/EEQfVSBFE0Maf0AQRB9VIUUSQxp/QBBEHlMkRhFDGn9AEEQdUidFEEQZf0EQRBxPLEUPRBl/QRBEG00wRQ5EGX9BEEQaRjhGDUQZf0EQRBlGOkUNRBh/QhBEGEY8RQxEGH9CEEQWRz5FC0QYZAVXEEQVRz8ARQpEGGQHVRBEFEc/AUUKRBdZBUYIUxBDFEc/A0UKQxdXCUQJUhBDE0Y/BkUJQxdVDEQJUQ9EEkY/CEUIQxdTDkQKUA9EEEc/CUUIQxZTEEMLTw9ED0c/C0UHRBVSEkIMTg9EDkc/DUUGRBVRFEAOTQ9DDkc/D0UFRBVQJU0PQw1HPxBGBUMVTydMDkQLRz8TRQVDFE8oTA5ECkc/FUUERBNOKksORAlHPxdFA0QTTipLDkMJRz8YRgJEE04rSg1ECEc/GkUDQxNWI0oNRAZHPx1FAkQTXRtJDkQFRz8fRQFEE2QUSQ5DBUc/IUwVZw5JDUQERz8iTCFfC0gNRAJIPyRLKloHSAxEAkc/J0swVwJJDEUARz8pSjVfC04/K0o6WQtNPy1JP1MLTD8vSj8CTwpMPzFJPwZKC0s/M0k/CUULSj82ST8aST84SD8ZST86SD8XST88Rz8WSD8/Rz8USD8/AUc/Ekc/PwRHPxBHPz8GRj8PRj8/CUY/DUY/PwtEPw1GPz8MRD8MRj8/DEQ/DUU/Pw1EPw1EPz8ORD8NRD8/DUQ/D0M/Pw1EPw9EPz8LRD8QRD8/C0Q/EEQ/PwtEPxBEPz8KRD8RRD8/CkQ/EUQ/PwpEPxFEPz8JRD8SRD8/CUQ/EkQ/PwhFPxJFPz8HRD8URD8/B0Q/FEQ/PwdEPxREPz8GRT8URD8/BkQ/FUQ/PwZEPxVEPz8GRD8WRD8/BEU/FkQ/PwREPxdEPz8ERD8XRD8/BEQ/F0Q/PwREPxdEPz8DRD8YRD8/A0Q/GEQ/PwNEPxlEPz8CRD8ZRD8/AkQ/GUQ/PwJEPxlEPz8BRD8aRD8/AUQ/GkU/PwBEPxtEPz8ARD8bRD8/AEM/HEQ/PwBDPxxEPz8AQz8cRD8/RD8dQz8/RD8dRD8+RD8dRD8+RD8dRD8+RD8dRD8+RD8dRD8+RD8eQz8+RD8eRD89RD8eRD89RD8eRD89Qz8fRD89Qz8gQz89Qz8gQz89Qz8gRD88Qz8gRD88Qz8gRD88Qz8gRD88Qz8gRD88Qz8hQz88Qz8hRD86RD8hRD86RD8hRD86RD8hRD86RD8hRD86RD8hRD87Qz8iQz87Qz8iRD86Qz8iRD86Qz8iRD86Qz8iRD86Qz8iRD86Qz8iRD86RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRT85Qz8jRD85Qz8jRD85Qz8jRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD85RD8iRD86Qz8iRD86RD8hRD86RD8hRD86RD8hRD86RD8hRD86RD8hRD86RD8iQz86RD8iRD86RD8hRD86RD8gRT86RD8gRT86RD8gSj80RT8gTT8uSD8gUD8oSz8hUz8iTD8jVT8cTD8qUz8YSz8xUD8VSz82TT8TSj89ST8RSj8/AUc/EEk/PwZDPxFHPz8/HkU/Pz8hQT8/OQ=="},{"id":4,"w":210,"h":280,"x0":133,"y0":173,"ring":"#8CE191","acc1":"#000000","acc2":"#000000","title":"F*ck You","rle":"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BEU/Pz9GBEU/Pz9GBEU/Pz9GBEU/Pz9GBEU/Pz9GA0Y/Pz9GA0Y/Pz9GA0U/Pz8ARgNFPz8/AEYDRT8/PwFFA0U/Pz8BRQNFPz8/AUUDRT8/PwFFA0U/Pz8BRQJGPz8/AUUCRj8/PwFFAkU/Pz8CRQJFPz8/AkUCRT8/PwJFAkU/Pz8CRQJFPz8/AkUCRT8/PwJFAUY/Pz8CRQFGPz8/AkUBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUU/Pz8CRgFFPz8/AkYBRT8/PwJGAUU/Pz8CRgFFPz8/AkYBRT8/PwJGAUU/Pz8CRgFFPz8/AkYBRT8/PwJGAUU/Pz8CRgFFPz8/AkYARj8/PwJGAEY/Pz8CRgBGPz8/AkYARj8/PwJGAEY/Pz8CRgBGPz8/AkYARj8/PwFHAEY/Pz8BRwBGPz8/AUcARj8/PwFHAEY/Pz8BRwBGPz8/AUcARj8/PwFGAkU/Pz8CRQFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAUY/Pz8BRgFGPz8/AUYBRj8/PwFGAA=="},{"id":5,"w":393,"h":284,"x0":37,"y0":148,"ring":"#FA78B9","acc1":"#FF69AF","acc2":"#50B9FF","title":"Wochenende!","rle":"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B0c/PzpFMUU/PwZHPz87RTJDPz8GRj8/PUQyRD8/BEc/Pz5EMkQ/PwNHPz8/RDJDPz8DRz8/PwBEMkM/PwFHJ0I/PxdFMEQ/P0gmRj8/FUYJQSNEPz5HKEk/PxNVH0M/PUgoTD8/EVccRD87SClEAUY/PxJXG0Q/OkgpRAREPz8TVxpEPzpGK0MGQz8/FUoBSBpDPztELEQFRD8/GEMIRhhEPztEK0QFRD8/J0UYRD87RCtDBkM/PylEGEQ/O0QqQwZEPz8pRBdEPzxEKkMFRD8/KkQXRD88RClDBkM/PytEF0Q/PEQpQwVDPzhCMEQXRD88RClDBUM/NkUuRRdEPzxEKUMEQz82Ry1FFkQ/PUQpQwRDPzZHLEUXRD8+QylEA0M/NkcrRhdEPz5DKUQDQz82RypGGEQ/PkMpRgBEPzZHKUYZQz8/QypLPzdFKUYZRD8/RCpLHkM/FEMpRhpEPz9EK0scRT8/AUUbRD8/AEMsTBlHPz9FHEQ/PwBDLUwXSD8/RRxEPz8AQzBKFkg/P0QcRD8/AUMySRVIPz9EHEQ/PwFENEcVRj8/AEQcRD8/AUQ2RRZEPz8BRBxEPz8BRDdEF0I/PwJFG0Q/PwFEN0U/PxxGGkQ/PwFEN0U/Px1HGEM/PwNDN0U/Px5IFUQ/PwNDN0U/Px9HFUQ/PwNDNkU/PyFGFUQ/PwNENUU/PyJFFUQ/PwNENEU/PyZAF0M/PwRENEU/Pz9DPz8ERDNFPz8/RD8/BEQzRT8/P0Q/PwREMkU/Pw5CLkQ/PwREMkU/Pw1ELUQ/PwREMkU/PwtHLEQ/PwVDFEMZRT8/CkgsRD8/BUMTRBpEPz8JSitDPz8GRA9IGUY/PwVGAUMqRD8/BkQNShlIPz8CRQRDKUQ/PwZEDEwZST8+RQZEKEQ/PwZEC0UDQxpKPztFCEMoRD8/BkQLRAVDGko/OUUJQyhEPz8GRAtDBkMcST83RApEKEQ/PwZEDEMGQx5HPzVECkUoRD8/BkQMQwZDH0Y/M0UKRSlDPz8HRA1DBkMgRT8yRApFKUQ/PwdEDUMGRB9FPzJDCUYqRD8/CEQNQwZDIEQ/MkQHRSxEPz8IRA1DB0MfRD8zQwZFLUQ/PwhEDkMGRB5EPzRDBEQvRD8/CEQOQwdEHEU/NEQBRTBEPz8IRA9DB0McRT81SjFEPz8IRA9EBkMcRD83SDFFPz8IRBBDBUQdQj85RTNEPz8JRBFDA0Q/PxtFM0Q/PwlEEUQART8/HkE1RD8/CUQSST8/PxdEPz8JRBNHPz8/GEQ/PwlEFEU/Pz8ZRD8/CUQVQz8/PxpEPz8JRD8/PzREPz8JRD8/PzREPz8JRD8/PzREPz8JRD8/PzREPz8JRD8/PzREPz8JRD8/PzREJ0Q/HEQ/Pz80RCZHPxpEPz8/NEQlTD8WRD8/PzREJFE/EkQ/Pz80RCNWPw5EPz8/NEQjRARRPwlEPz8/NEQiRQdSPwVEPz8/NEQhRQtUPwBEPz8/NUQfRRBZN0Q/Pz81RB5FFGEsRD8/PzVEHUUbYiVEPz8/NUQcRSFeJEQ/Pz81RBtGKFckRD8/PzVEGkY0TSNEPz8/NkQYRj5EI0Q/Pz82RBdGPwBEIUU/Pz82RBZGPwFEIUQ/Pz83RBVGPwNEIEQ/Pz84RBJGPwVEIEQ/Pz84RBFGPwdEH0Q/Pz84RA9HPwhEH0Q/Pz85RA1HPwpEHUQ/Pz86RQpIPwtFHEQ/Pz86RQhIPw5EHEQ/Pz87RwJKPw9FG0Q/Pz88Uz8RRRlFPz8/PFE/FEQZRD8/Pz5OPxZFGEQ/Pz8/AEo/GUUXRD8/Pz8DRD8dRRVEPz8/Pz8nRhNFPz8/Pz8oRhJEPz8/Pz8qRhBFPz8/Pz8rRg9FPz8/Pz8sRg1FPz8/Pz8uRgtFPz8/Pz8wRwdHPz8/Pz8xVT8/Pz8/M1M/Pz8/PzZPPz8/Pz85TT8/Pz8/PUg/Pw4="},{"id":6,"w":335,"h":374,"x0":65,"y0":63,"ring":"#FAD25F","acc1":"#FF8CAF","acc2":"#000000","title":"Wann Feierabend?","rle":"Pz8/Pw9BPz8/Pz9QPz8/Py1hPz8/PyNqPz8/PxN6Pz8/PwZ5CUM/Pz87dxZEPz8/LHQnRD8/PyBzNEQ/Pz8Vbz8DRD8/PwpuPxBDPz8/Am0/GUM/PzdrPyZDPz8vaD8xQz8/Jmc/O0M/PxxmPz8GQz8/E2U/PxBEPz8JZD8/GkQ/PwBkPz8kQz85Yz8/LEM/L2M/PzZDPypiPz88Qz8iYT8/PwVDPxxePz8/DkM/G1c/Pz8WQz8bTT8/PyBDPxtFPz8/KEQ/GkM/Pz8qRD8aQz8/PypEPxpDPz8/KkQ/GkM/Pz8qRD8aRD8/PypDPxpEPz8/KkM/GkQ/Pz8qQz8aRD8/PypDPxpEPz8/KkM/GkQ/Pz8qQz8aRD8/PypDPxtDPz8/KkQ/GkM/Pz8qRD8aQz8/PypEPxpDPz8/K0M/GkQ/Pz8qQz8aRD8/PypDPxpEPz8/KkM/GkQ/Pz8qQz8bQz8/PypDPxtDPz8/KkM/G0M/Pz8qQz8bRD8/PylDPxtEPz8/KUM/G0Q/Pz8pRD8aRD8/PypDPxpEPz8/KkM/G0M/Pz8qQz8bQz8/PypDPxtDPz8/KkM/G0M/Pz8qQz8bQz8/PypDPxtEPz8/KUM/G0Q/Pz8pQz8bRD8/PylDJUEzRD8/PylDI0QzQz8/PylEIUYyQz8/PylEIEcyQz8/PypDH0czQz8/PypDHkcUQxtDPz8/KkMdRxRFGkM/Pz8qQxxHFUcYRD8/PylDG0cXRxhDPz8/KUMaRxhIF0M/Pz8pQxlHG0gVQz8/PylDGEcdSBRDPz8/KUMXRx9IE0M/Pz8qQhdGIUgSQz8/PypDFUYkRxFDPz8/KkMURiZID0M/Pz8qQxNGKEgOQz8/PypDEkYqSA1EPz8/KUMRRi1HDEQ/Pz8pQxBGL0cLRD8/PylDD0YxRwpEPz8/KUMPRTNGC0M/Pz8pQw9ENUULQz8/PylDEEI4QgxDPz8/KkM/G0M/Pz8qQz8bQz8/PypDPxtDPz8/KkM/G0M/Pz8qQz8bQz8/PypDPxtDPz8/KkM/HEM/Pz8pQz8cQz8/PylEKUUrQz8/PylEJkkqQz8/PypDIU4qQz8/PypDHFMqQz8/PypDGFcqQz8/PypDFVctQz8/PypDFFQxQz8/PypDFE43Qz8/PypDFEk8Qz8/PypEE0UrQBNDPz8/K0M/A0QSQz8/PypDPwFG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Pz8/G0U/I0c/Pz8dRT8iRj8/Px9FPyJFPz8/IEU/IUQ/Pz8hRT8hRD8/PyJEPyJEPz8/IUQ/IkQ/Pz8hRD8iRD8/PyFDPyRDPz8/IEQ/JEQ/Pz8fRD8kRD8/Px5EPyVEPz8/HkQ/JkQ/Pz8dRD8mRD8/PxxEPydEPz8/HEQ/KEM/Pz8cRD8oRD8/PxtDPylEPz8/GkQ/KUQ/Pz8aRD8qQz8/PxpEPypEPz8/GUM/K0Q/Pz8YRD8sQz8/PxhEPyxDPz8/GEQ/LEQ/Pz8XQz8tRD8/PxZEPy1EPz8/FkQ/LkM/Pz8WQz8vQz8/PxZDPy9EPz8/FUM/L0Q/Pz8URD8vRD8/PxREPzBDPz8/FEM/MUM/Pz8UQz8xQz8/PxRDPzFEPz8/EkQ/MUQ/Pz8SRD8yQz8/PxJEPzJDPz8/EkM/M0Q/Pz8RQz8zRD8/PxFDPzNEPz8/EUM/M0Q/Pz8RQz80Qz8/PxBEPzRDPz8/EEQ/NEM/Pz8QQz81RD8/Pw9DPzVEPz8/D0M/NUQ/Pz8PQz82Qz8/Pw9DPzZDPz8/D0M/NkQ/Pz8NRD82RD8/Pw1EPzZEPz8/DUQ/NkQ/Pz8NRD82RD8/Pw1EPzdDPz8/DUQ/N0M/Pz8NRD83RD8/PwxEPzdEPz8/DEQ/N0Q/Pz8MQz84RD8/PwxDPzhEPz8/DEM/OEQ/Pz8MQz85Qz8/PwxDPzlDPz8/DEM/OUM/Pz8MQz85RD8/PwtDPzlEPz8/C0M/OUQ/Pz8LQz85RD8/PwtDPzlEPz8/C0M/OUQ/Pz8LQz86Qz8/PwtDPzpDPz8/C0M/OkM/Pz8LQz86RD8/PwpDPzpEPz8/CkQ/OUQ/Pz8KRD85RD8/PwpEPzlEPz8/CkQ/OUQ/Pz8KRD85RD8/PwpEPzlEPz8/CkQ/OUQ/Pz8KRD85RD8/PwpEPzlEPz8/CkQ/OUQ/Pz8KRD85RD8/PwtDPzlEPz8/C0M/OkM/Pz8LQylBPw5DPz8/C0MnRz8KQz8/PwtEJUw/BkM/Pz8LRCRXEkchQz8/PwxDJHMgQz8/PwxDI0UBbR9DPz8/DEMiRQdpHUQ/Pz8MQyFFDWQdRD8/PwxEH0UvRBxEPz8/DEQeRTFEG0Q/Pz8MRB5FMUUaRD8/Pw1DHEYzRRlEPz8/DUMcRTVFGEQ/Pz8NRBlGN0QYRD8/Pw5DGUU4RRdEPz8/DkQWRjpFFkM/Pz8PRBVGPEUURD8/PxBEE0Y+RRNEPz8/EEQSRj8ARhFEPz8/EUQPRj8DRg9EPz8/EkUMRz8FRg5EPz8/E0UJSD8HRwtFPz8/FEYFST8KRwlEPz8/FlM/DUgFRj8/PxdQPxBTPz8/GU4/E1A/Pz8cSD8ZTT8/Pz8/Akk/Pz8/PwdEPyw="},{"id":7,"w":259,"h":260,"x0":122,"y0":161,"ring":"#73E6D7","acc1":"#FF8CAF","acc2":"#EB3237","title":"Soziale Batterie","rle":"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"},{"id":8,"w":179,"h":275,"x0":144,"y0":180,"ring":"#4B91FA","acc1":"#4B91FA","acc2":"#6ECDFF","title":"Im Fokus","rle":"PxBSPz8YYD8/DGo/PwNyPzx4PzZ+PzF/Qj8sWhJaPydVIFU/I1IqUj8fUTBRPxtPOE8/F04+Tj8UTT8CTT8RTD8ITD8NTT8KTT8KTD8OTD8ISj8USj8GSidMIUo/BEohWhtKPwFKHmQYSj5KG2wVSjxJGXMUSTpJF1cKVhJJOEkWUhhREUk2SRRPI08PSTRJE00rTQ5JM0gSTDFMDUgySBBMN0oNSDBIEEo9SQxILkgPSj8BSQtILUcOST8GSAtHLEcOSD8ISgpHKkcNST8GTgpHKUcMTT8ASgBGCUcoRwtSOkwCRwhHJkcLVzJPBUYIRyVHCkYDUCxQCEYHRyRHCkYHUCZQDEYHRyJHCUYMUCBQEUUHRh5LCEYQTxxPFUUGSRlMCEYVTBpMGkUETBZOBkUaShhKHkQDThRQBEUeRhpGIkQBUBJSAkUiQhxCJlcQVAFEPy1YDkqATz8vTIBKDEiGTBxAMEAgSIZIC0eIShpGKkYdR4hHCkeKSBpIKEgbR4pHCUaMRhtIKEgbRoxGCEaORhpIKEgaRo5GB0aORhlKJkoZRo5GB0WQRRpIKEgaRZBFBkaQRhlIKEgZRpBGBUWSRRlIKEgZRZJFBUWSRRpGKkYaRZJFBEaSRhxAMEAcRpJGA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFAkWWRT8qRZZFAkWURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURT8sRZRFA0WURSZeJkWURQNFlEUlYCVFlEUDRZRFJGIkRZRFA0aSRiVgJUaSRgRFkkUnXidFkkUFRZJFPy5FkkUFRpBGPy5GkEYGRZBFPzBFkEUHRo5GPzBGjkYHRo5GPzBGjkYIRoxGPzJGjEYJR4pHPzJHikcKR4hHPzRHiEcLSIZIPzRIhkgMSoBKPzZKgEoOVT83VBBVPzdSElQ/OFAUTgBFPzdOFkwBSj8zTBlIBEs/MUofQAlLPzBEAEAvSz8vRDNKPy5EOUU/LUQ6RD8uRDlEPy5EOUQ/LkQ5RD8uRDlEPy5EOUQ/LkQ5RD8uRDhEPy9EOEQ/L0Q4RD8vRDdFPy9EN0Q/MEQ3RD8wRTZEPzFENUQ/MkQ1RD8yRDRFPzJENEQ/M0Q0RD8zRDNFPzNEM0Q/NEQzRD80RDJEPzVEMn9vCkQxf3EJRDF/cglEMH9yCUQvf3MJRC9FPyhECUQvRj8mRApELkc/JkQKRC5HPyZECkQuRwP/3gNECkQtSAP/3gNECkQtSAP/3gNECkQsSgL/3gJFCkQsRABEAv/eAkQLRStEAEQC/94CRAxEKkUARAP/3ANEDEQqRAFEA//cA0QMRCpEAUQD/9wDRAxEKUQCRQL/3AJFDEQpRANEAv/cAkQNRClEA0QC/9wCRA1EKEUDRAL/3AJEDUQoRAREA//aA0QNRChEBEQD/9oDRA1EJ0UERAP/2gNEDUUmRAZEAv/aAkQPRCZEBkQC/9oCRA9EJUUGRALsAOwCRA9EJUQHRAPoBugDRA9EJUQHRAPnCOcDRA9EJUQHRAPmCuYDRA9EJEUHRQLlDOUCRQ9EJEQJRALlDOUCRBBEJEQJRALlDOUCRBBEIEACRAlEA+MO4wNEEUQeQgBFCUQD5AzkA0QQRR1JCkQD5AzkA0QPRhxKCkUC5AzkAkUPRhxEAEQLRALlCuUCRBFFG0QBRAtEAuYI5gJEEkQaRQBEDEQD5gbmA0QSRRlEAUQMRAPpAOkDRBJFGEQCRAxEA//UA0QSRhdEAkQMRAP/1ANEE0UWRAJFDUQC/9QCRBRGFEUCRA5EAv/UAkQURxNEA0QORAL/1AJEFEcSRAREDkQD/9IDRBRIEEUERA5EA//SA0QUSQ9EBEQPRAP/0gNEFEkORQRED0UC/9ICRRRKDUQFRBBEAv/SAkQWSQxEBkQQRAL/0gJEFkQARApFBkQQRAP/0ANEFkQARQlEBkQRRAP/0ANEFkQBRAhEB0QRRAP/0ANEFkQCRAdEB0QRRQL/0AJFFkQCRAZECEQSRAL/0AJEF0QDRARFCEQSRAL/0AJEGEQCRQNECEUSRD8WRBhEA0QCRAlEE0Q/FkQYRAREAEcHRBNEPxZEGEQCUwNEE0Q/FkQYTwBNAEQURD8URBlOAlIUf14WUAVRE39eE1EKUgF/egFSEX9/XRd/f1oYf39RAkQXRAF/f0gFRBdEBX9/QAlEF0QEf39CCEQXRAN/f0QIRBZEAn9/RgdEFUUCf39GB0QVRAJ/f0gGRBVEAX9/SgVEFUQBf39KBUQVRAB/f0wERBVEPz8SRBREPz8URBNEPz8URBNEPz8URBNEPz8URBNEPz8URBJFPz8URBJEPz8VRBJEPz8VRBJEPz8VRRFEPz8WRBFEPz8WRBBFPz8WRBBEPz8XRBBEPz8XRBBEPz8XRBBEPz8XRBBEPz8XRA9FPz8XRA9EPz8YRA9EPz8ZRA5EPz8ZRA5EPz8ZRA5EPz8ZRA1EPz8aRA1EPz8aRA1EPz8aRA1EPz8aRA1EPz8aRA1EPz8aRAxEPz8bRAxEPz8bRAxEPz8bRQtEPz8cRAtEPz8cRAtEPz8cRApFPz8cRApEPz8dRApEPz8dRApEPz8dRApEPz8dRApEPz8dRApEPz8dRAlFPz8dRAlEPz8eRAlEPz8eRAlEPz8eRAlEPz8eRQhEPz8fRAdFPz8fRAdEPz8gRAdEPz8gRAdEPz8gRAdEPz8gRAdEPz8gRAdEPz8gRAZFPz8gRAZEPz8hRAZEPz8hRAZEPz8hRAZEPz8hRAZEPz8hRAVFPz8hRAVEPz8iRAVEPz8iRQREPz8jRAREPz8jRAREPz8jRAREPz8jRANEPz8kRANEPz8kRANEPz8kRANEPz8kRARCPz8mQgZAPz8oQAQ="},{"id":9,"w":265,"h":307,"x0":101,"y0":148,"ring":"#F5C332","acc1":"#F5C332","acc2":"#FF78A5","title":"Laeuft bei mir","rle":"Pz8DQD8/Pz8GQj8/Pz8ERD8/Pz8CRj8/Pz8ASD8/Pz9IPz8/Pko/Pz88RYBFPz8/O0SCRD8/PzpEhEQ/Pz84RYRFPz8/N0SGRD8/PzZEiEQ/Pz80RYhFPz8/BEEsRIpELEE/PxRDKkSMRCpDPz8SRShFjEUoRT8/EUYnRI5EJ0Y/PxFIJESQRCRIPz8RSSJFkEUiST8/EkkhRJJEIUk/PxNKH0SURB9KPz8TRIBGHESWRBxGgEQ/PxNEgUYaRZZFGkaBRD8/E0SCRhlEmEQZRoJEPz8TRIRGFkSaRBZGhEQ/PxREhEYURZpFFEaERD8/FUSFRhNEnEQTRoVEPz8VRIZHEESeRBBHhkQ/PxVEiEYORZ5FDkaIRD8/FUSJRg1EoEQNRolEPz8VRIpGC0SiRAtGikQ/PxZEi0YIRaJFCEaLRD8/F0SMRgdEpEQHRoxEPz8XRI1GBUSmRAVGjUQ/PxdEj0YCRaZFAkaPRC+APyZEkEYARahFAEaQRC6CPyVEkUuqS5FELYQ/JEWRSqpKkUUthD8lRJNHrEeTRC6EPyVElEWuRZRELoQzgDBElUOwQ5VELoQygi9ElkGYwJhBlkQuhDGELkSuxq5ELoQxhC5FrMisRS6EMYQvRKzIrEQvhDGEL0SsyKxEL4QxhC9ElsCTypPAlkQvhDGEL0STxpHIkcaTRCSaJoQvRJLIkMiQyJJEI5wlhC9EksiQyJDIkkQiniSEMESRyJHGkciRRCScJYQwRJDKk8CTypBEJZomhDBEkciqyJFEMIQmmiVEkciqyJFEMIQlnCREkciqyJFEMIQkniNEksasxpJEMIQlnCVElMCywJREMYQmmiZEv55EMYQxhDFEv55EMYQxhDFEv55EMYQxhDFEv55EMYQxhDFEv55EMYQxhDFFv5xFMYQxhDJ/ZjOCMoQyf2Y0gDOEMn9mPymEM39kPyqENH9iPyuEP0o9ST8xgj5KPwFJPzCAPUk/Bkg/Py1IPwpIPz8pSD8ORz8/J0c/EkY/PyRIPxRHPz8hRz8YRj8/H0Y/G0Y/Px1GPx1GPz8aRj8hRT8/GEY/I0U/PxZGPyVFPz8URT8oRD8/E0U/KkQ/PxFFPyxEPz8QRD8tRT8/DkQ/L0Q/Pw1FPzBEPz8LRT8xRT8/CUU/M0Q/PwlEPzRFPz8HRCJALEAkRD8/B0QfRiZGIUQ/PwZEH0gkSCBEPz8FRR9IJEggRD8/BUQgSCRIIEQ/PwRFH0oiSh9EPz8ERCFIJEggRT8/A0QhSCRIIUQ/PwJEIkgkSCFEPz8CRCNGJkYiRD8/AkQmQCxAJUQ/PwFFPztEPz8BRD88RD8/AUQpQSZBJ0Q/PwFEFcARQyRDEcATRD8/AUQPzApFIkUKzA1FPz8ARA3QCUUgRQnQDEQ/PwBEDNIIRh5GCNILRD8/AEQM0glHGkcJ0gtEPz8ARAvUCUkUSQnUCkQ/PwBEDNIMTApMDNILRD8/AEQM0g1iDdILRD8/AEQN0BBeENAMRD8/AEQPzBRaFMwORD8/AEQVwBxWHMAURD8/AEU3TDhEPz8ARD89RD8/AEQ/PUQ/PwBEPz1EPz8BRD88RD8/AUQ/PEQ/PwFEPzxEPydAGUQ/O0QWQD8NRBdEPztEFEQ/C0QXRD87RBREKUEeRhdEPztEEkYeQQZDHUYXRD87RBJGHUMERRtGGUQ/OkQTRhtFBEUaRhlEPzpEE0YaRQZGF0YbRT84RBRGF0YIRhZGG0o/M0QURhZGCkYURxxLPzFEFEcURgxGE0YeSz8wRBVGE0YORhJGH0s/L0QVRhJGEUUQRyFKPy5EFUcQRRRFD0YoRT8tRBZGD0UWQw9HKUQ/LkQVRw9DGEEQRipEPy5EFkYQQSxGKkQ/LkQWRj5HKkQ/LkQWRz1GK0Q/LkQXRj1GK0Q/LkQXRjxGLEQ/LkQYRjZLK0Q/L0QYSy9OKkQ/L0QXThhCEFApRD8vRBZQEEICSApSJ0U/L0QVUgpIAEwGRQNKJkQ/MEQUSgNFBkwATAREB0ADRCVEPzBFEkQDQAdEBEwCTANDDkMlRD8xRBJDDkMDTAZIBEMOQyREPzJEEkMOQwRIDkIEQxBDI0Q/MkQRQxBDBEIcQw5DI0U/MkQSQw5DJUMOQyNEPzNEEkMOQyVEDEQjRD8zRBJEDEQmRQhFI0U/M0QTRQhFKEgASCREPzREFEgASCpQJUQ/NEQVUCxOJUQ/NUQWTi9LJkQ/NUQXSzZAAEUkRT81RBZFAEA+RSNEPzdEFEU/AkUiRD83RBNFPwREIUU/N0QTRD8GRCBEPzhEEkQ/CEQfRD84RBFEPwpEHUU/OEQQRD8LRRxEPzlED0U/DEUbRD85RA5FPw5FGUQ/OkQNRT8QRRhEPzpEDEU/EkUWRT86RAtFPxRFFUQ/O0UJRT8WRBVEPzxECUQ/GEQTRT88RAhEPxpEEkQ/PUQHRD8bRRFEPz1EBkU/HEUPRD8+RAVFPx5FDkQ/PkQERT8gRQ1EPz5EA0U/IkULRT8+RAJFPyRFCkQ/P0QBRT8mRApEPz9EAUQ/KEQIRT8/Sj8qRAdEPz8BSD8sRAZEPz8BRz8tRQRFPz8BRz8uRQNEPz8CRj8wRQJEPz8CRT8yRQFEPz8BRT80Sz8/AEY/NUk/PwFGPzZIPz8ARz83Rz8/ST83Rj8/AEIARD84RD8/AkABRD84RD8/BUQ/OEQ/PwVEPzhEPz8FRD83RD8/BkQ/N0Q/PwZEPzdEPz8GRD83RD8/B0Q/NUU/PwdEPzVEPz8IRD81RD8/CEQ/NUQ/PwhEPzVEPz8IRD80RT8/CEQ/NEQ/PwlFPzNEPz8KRD8zRD8/CkQ/M0Q/PwpEPzJFPz8KRD8yRD8/C0Q/MkQ/PwtEPzJEPz8LRD8yRD8/C0U/MEU/PwxEPzBEPz8NRD8wRD8/DUQ/MEQ/Pw1EPzBEPz8NRD8wRD8/DUQ/L0Q/Pw5EPy9EPz8PRD8uRD8/D0Q/LkQ/Pw9EPy5EPz8PRD8tRT8/D0Q/LUQ/PxBEPy1EPz8QRD8tRD8/EEU/LEQ/PxFEPyxEPz8RRD8rRD8/EkQ/K0Q/PxJEPytEPz8SRD8rRD8/EkQ/K0Q/PxJEPypFPz8SRT8pRD8/FEQ/KUQ/PxREPylEPz8URD8pRD8/FEQ/KUQ/PxREPyhEPz8VRD8oRD8/FUQ/KEQ/PxVEPyhEPz8WRD8nRD8/FkQ/JkQ/PxdEPyZEPz8XRD8mRD8/F0Q/JkQ/PxdEPyZEPz8XRD8lRT8/F0Q/JUQ/PxhEPyVEPz8YRT8kRD8/GUQ/JEQ/PxlEPyREPz8ZRD8jRD8/GkQ/I0Q/PxpEPyNEPz8aRD8jRD8/GkQ/I0Q/PxpEPyJFPz8aRD8iRD8/G0Q/IkQ/PxtFPyFEPz8cRD8hRD8/HEQ/IUQ/PxxEPyBEPz8dRD8gRD8/HUQ/IEQ/Px1EPyBEPz8dRD8gRD8/HUQ/H0U/Px1EPx9EPz8eRD8fRD8/HkQ/H0Q/Px5EPx9EPz8eRT8eRD8/H0Q/HUQ/PyBEPx1EPz8gRD8dRD8/IEQ/HUQ/PyBEPx1EPz8gRD8cRT8/IEQ/HEQ/PyFEPxxEPz8hRD8cRD8/IUQ/HEQ/PyFEPxxEPz8hRD8bRD8/IkQ/G0Q/PyJEPxtEPz8jRD8aRD8/I0Q/GkQ/PyNEPxlFPz8jRD8ZRD8/JEQ/GUQ/PyREPxlEPz8kRD8aQj8/JkI/HEA/PyhALw=="},{"id":10,"w":239,"h":303,"x0":138,"y0":152,"ring":"#7D73E1","acc1":"#7D73E1","acc2":"#000000","title":"Zu muede","rle":"Pz8/C6A/Pz8Moj8/PwqkPz8/CqI/Pz8MoD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyigPz8/DKI/PyqYBqQ/PyiaBqI/PyicBqA/PyqaPz8/FJg/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8/KIQ/Pz8ohD8/PyiEPz8TTD8HhD8/DVo/hD8/CWQ5hD8/Bmw0hD8/A3MwhD8/AVcKViyEPz8AUhhRKYQ/Pk8jTyWEPz1NK00imD8oTDFMH5o/JEw3Sh2cPyJKPUkcmj8hSj8BSRuYPyBJPwZIPz8TSD8KSD8/D0g/Dkc/Pw1HPxJGPz8KSD8URz8/B0c/GEY/PwVGPxtGPz8DRj8dRj8/AEY/IUU/PkY/I0U/PEY/JUU/OkU/KEQ/OUU/KkQ/N0U/LEQ/NkQ/LUU/NEQ/L0Q/M0U/MEQ/MUU/MUU/L0U/M0Q/L0Q/NEU/LUQ/NkQ/LUQSQRhBFEEYQRREPyxEEkMWQxJDFkMTRD8rRRFFFEUQRRRFEkQ/K0QTRRJFEkUSRRNEPypFE0cORxJHDkcTRD8qRBVJCEkUSQhJFEU/KUQWWhZaFkQ/KEQYWBhYF0Q/KEQaVBxUGUQ/KEQcUCBQG0Q/J0UfSiZKHkQ/J0Q/PEQ/J0Q/PEQ/J0Q/PEQ/J0Q/PEU/JkQ/PUQ/JkQ/PUQ/JkQ/PUQ/JkQ/PUQ/JkQ/PUQ/JkQ+QD1EPyZEO0Y6RD8mRDpIOUQ/JkQ5SjhEPyZFN0UARThEPyZEN0MEQzhEPyZENkQERDdEPyZENkMGQzdEPydENUMGQzdEPydENUMGQzdEPydENEMIQzZEPyhENEMGQzdEPyhENEMGQzdEPyhENEMGQzdEPylFMkQERDhEPyhGMkMEQzlEPylGMUUARTlEPylFM0o6RD8oRzNIO0Q/J00vRjxEPyZQMEA/RD8lRQBLPzBEPyRFAks/L0Q/I0UFSj8uRD8iRQxFPy1EPyFFDkQ/LkQ/H0UPRD8uRD8eRRBEPy5EPx1FEUQ/LkQ/HEUSRD8uRD8bRRNEPy5EPxpFFEQ/LkQ/GEYURD8vRD8XRRZEPy9EPxZFF0Q/L0Q/FUUXRT8vRD8URRhEPzBEPxNFGUQ/MEU/EUUaRD8xRD8QRRpEPzJEPw9FG0Q/MkQ/DkUbRT8yRD8NRRxEPzNEPwxFHUQ/M0Q/C0UdRT8zRD8KRR5EPzREPwlFH0Q/NEQ/CEUfRD81RD8HRSBEPzVEPwhEH0U/NUQ/CEUeRD83RD8IRR1EPzdEPwlFG0U/N0Q/CkQbRD84RD8LRBpEPzhEPwtFGEU/OEQ/DEUXRD85RD8NRRZEPzlEPw5EFUQ/OkQ/D0QURD86RD8QRBJFPzpEPxBFEUQ/O0U/EEUQRD88RD8RRA9FPzxEPxJEDkQ/PUQ/E0QNRD89RD8TRQtEPz5EPxRFCkQ/PkQ/FUQKRD8+RD8WRAhFPz5EPxdEB0Q/P0Q/F0UGRD8/RD8YRQRFPz9FPxhFA0Q/PwFEPxlEA0Q/PwFEPxpEAUU/PwFEPxpFAEQ/PwJEPxtKPz8CRD8cST8/AkQ/HUg/PwJEPx5GPz8DRD8fRT8/A0Q/IEQ/PwREPx5FPz8ERD8eRD8/BUQ/HkQ/PwVEPx5EPz8FRD8eRD8/BUQ/HUQ/PwZEPx1EPz8GRD8dRD8/BkU/HEQ/PwdEPxtFPz8HRD8bRD8/CEQ/G0Q/PwhEPxtEPz8IRD8bRD8/CEQ/GkU/PwhEPxpEPz8JRT8ZRD8/CkQ/GUQ/PwpEPxlEPz8KRD8YRT8/CkQ/GEQ/PwtEPxhEPz8LRD8YRD8/C0Q/GEQ/PwtFPxZFPz8MRD8WRD8/DUQ/FkQ/Pw1EPxZEPz8NRD8WRD8/DUQ/FUU/Pw1EPxVEPz8ORT8URD8/D0Q/FEQ/Pw9EPxREPz8PRD8URD8/D0Q/E0U/Pw9EPxNEPz8QRD8TRD8/EEQ/E0Q/PxBFPxJEPz8RRD8SRD8/EUQ/EUQ/PxJEPxFEPz8SRD8RRD8/EkQ/EUQ/PxJEPxFEPz8SRD8QRT8/EkU/D0Q/PxREPw9EPz8URD8PRD8/FEQ/D0Q/PxREPw9EPz8URD8ORD8/FUQ/DkQ/PxVEPw5EPz8VRT8NRD8/FkQ/DUQ/PxZEPwxFPz8WRD8MRD8/F0Q/DEQ/PxdEPwxEPz8XRD8MRD8/F0Q/DEQ/PxdEPwtEPz8YRD8LRD8/GEU/CkQ/PxlEPwpEPz8ZRD8KRD8/GUQ/CUU/PxlEPwlEPz8aRD8JRD8/GkQ/CUQ/PxpEPwlEPz8aRD8JRD8/GkQ/CEQ/PxtEPwhEPz8bRD8IRD8/G0U/B0Q/PxxEPwdEPz8cRD8HRD8/HEQ/BkU/PxxEPwZEPz8dRD8GRD8/HUQ/BkQ/Px1EPwZEPz8dRD8GRD8/HUQ/BUU/Px1EPwVEPz8eRD8FRD8/HkQ/BUQ/Px5EPwVEPz8eRT8ERD8/H0Q/A0U/Px9EPwNEPz8gRD8DRD8/IEQ/A0Q/PyBEPwNEPz8gRD8DRD8/IEQ/AkU/PyBEPwJEPz8hRD8CRD8/IUQ/AkQ/PyFEPwJEPz8hRD8CRD8/IUQ/AUU/PyFEPwFEPz8iRD8BRD8/I0Q/AEQ/PyNEPwBEPz8jRD8ARD8/I0Q/RT8/I0Q/RD8/JEQ/RD8/JEQ/RD8/JEQ/AEI/PyZCPwJAPz8oQDo="},{"id":11,"w":240,"h":291,"x0":132,"y0":164,"ring":"#788CA5","acc1":"#8296AF","acc2":"#55B4FF","title":"Kein Bock","rle":"Pz8/BYA/Pz8ojD8/Px+SPz8/GpY/Pz8Wmj8/PxOcPz8/EZ4/Pz8PoD8/Pw2iPz8/C6Q/Pz8Jpj8/PweoPz8/Bqg/Pz8Fqj8/PwSqPz8/A6w/Pz8CrD8/PwKsPz8/Aa4/Pz8Arj8/P68/Pzq1Pz82vT8/ML+BPz8rv4Q/Pym/hj8/J7+JPz8kv4o/PyS/iz8/Ir+NPz8gv48/Px+/jz8/H7+PPz8ev5E/Px2/kT8/Hb+RPz8dv5E/Px2/kT8/HL+TPz8cv5E/Fkw5v5E/D1oyv5E/CmQtv5E/Bmwpv5E/AnMnv48/AFcKViS/jz5SGFEiv487TyNPIL+NOk0rTR+/izlMMUwdv4o3TDdKHb+JNko9SRy/hjZKPwFJG7+ENUk/Bkgcv4E1SD8KSBu9Nkg/DkcdtzhHPxJGH7Q2SD8URz8/CEcCQz8IQwRGPz8GRgNLOksERj8/BEYDUyxTBEY/PwFGBlkeWQdFPz9GCFwWXAlFPz1GDVkUWQ5FPztFFlMSUxZEPwXAM0UeSxRLHkQ/A8IxRSZDFkMmRB/AIMQwRD8tRR3CH8QvRD8vRBzEHcUuRR9ALkAfRBvEHcQuRR1GKEYcRRnFHcQtRR1IJkgcRBnEHcUtRB5IJkgcRRjEHcQtRB9IJkgdRBfFHcQtRB5KJEocRBfEHcUsRCBIJkgdRBfEHcQsRSBIJkgdRBbFEMALxCxEIUgmSB1EFsQQwgnFK0UiRihGHkQWxA/ECMQsRCZALkAhRRTFD8QIxCxEPzpEFMQPxQfFK0Q/O0QUxA/ECMQsRD87RBPFD8QIxCxEPztEE8QPxQnCLEU/O0QTxA/EC8AtRD88RBTCEMQ6RD88RBXAEMU6RD88RCfEO0Q/PEUmxDtEPz1EJcU7RD89RCXEPEQ/PUQlxDxEPz1EJMU8RD89RCTEPUQ/PUQkxD1EPz1EJcI+RD89RCbAP0Q/PUQ/J0U/PUQ/J0Q/PUQ/J0Q/PUQ/J0Q/PUQ/KEQ/PEQ/KEQ/PEQ/KEQ3TjVEPylEMlYxRD8pRC5eLUQ/KUQsYitEPypEKmQrRD8pRChNDE0pRD8qRCZJFkkoRD8qRCVHHEcnRD8rRSJGIEYmRD8rSh1FIkUmRD8sSxxCJkInRD8tSxxAKEAoRD8uSz8vRD8wSj8uRD82RT8tRD83RD8uRD82RD8uRD82RD8uRD82RD8uRD82RD8uRD82RD8uRD82RD8uRD81RD8vRD81RD8vRD81RD8vRD80RT8vRD80RD8wRD80RD8wRT8zRD8xRD8yRD8yRD8yRD8yRD8xRT8yRD8xRD8zRD8xRD8zRD8wRT8zRD8wRD80RD8wRD80RD8vRD81RD8vRD81RD8uRT81RD8uRD83RD8tRD83RD8sRT83RD8sRD84RD8sRD84RD8rRT84RD8rRD85RD8rRD85RD8qRD86RD8qRD86RD8pRT86RD8pRD87RT8oRD88RD8nRT88RD8nRD89RD8nRD89RD8mRD8+RD8mRD8+RD8mRD8+RD8lRT8+RD8lRD8/RD8lRD8/RD8kRT8/RT8jRD8/AUQ/I0Q/PwFEPyJFPz8BRD8iRD8/AkQ/IkQ/PwJEPyBGPz8ARj8fRz88Sj8eTD80Tj8fTz8sUj8gUz8iWD8fVz8aVQFEPx9EAVQ/ElQGRD8fRAVUPwpUCkQ/H0QJVD8CVA5EPx9EDVQ6VBJEPx5EElUwVRZEPx5EFlUoVRpEPx5EG1QgVB9EPx5EH1QYVCREPxxFI1QQVChEPxxEKFUGVSxEPxxELGowRD8cRDFgNUQ/HEQ1WDlEPxtFNVg5RD8bRDJgNUU/GkQtajFEPxpEK1MGUy9EPxpEKk8QTy5EPxlFKUwYTC1EPxlEK0cgRy5EPxlELEIoQi9EPxlEPz8LRD8ZRD8/C0U/F0U/PwxEPxdEPz8NRD8XRD8/DUQ/F0Q/Pw1EPxdEPz8NRD8XRD8/DUQ/FkQ/Pw5EPxZEPz8PRD8VRD8/D0Q/FUQ/Pw9EPxVEPz8PRD8URT8/D0Q/FEQ/PxBEPxREPz8QRD8URD8/EEU/E0Q/PxFEPxNEPz8RRD8SRD8/EkQ/EkQ/PxJEPxJEPz8SRD8SRD8/EkQ/EkQ/PxJEPxFFPz8SRT8QRD8/FEQ/EEQ/PxREPxBEPz8URD8QRD8/FEQ/EEQ/PxREPw9EPz8VRD8PRD8/FUQ/D0Q/PxVFPw5EPz8WRD8ORD8/FkQ/DUQ/PxdEPw1EPz8XRD8NRD8/F0Q/DUQ/PxdEPw1EPz8XRD8NRD8/F0Q/DEQ/PxhEPwxEPz8YRT8LRD8/GUQ/C0Q/PxlEPwtEPz8ZRD8KRT8/GUQ/CkQ/PxpEPwpEPz8aRD8KRD8/GkQ/CkQ/PxpEPwlFPz8aRD8JRD8/G0Q/CUQ/PxtEPwlEPz8cRD8IRD8/HEQ/CEQ/PxxEPwdFPz8cRD8HRD8/HUQ/B0Q/Px1EPwdEPz8dRD8HRD8/HUQ/B0Q/Px1EPwZEPz8eRD8GRD8/HkQ/BkQ/Px5EPwZEPz8eRD8GRD8/HkQ/BkQ/Px9EPwRFPz8fRD8ERD8/IEQ/BEQ/PyBEPwREPz8gRD8ERD8/IEQ/BEQ/PyBEPwNEPz8hRD8DRD8/IUQ/A0Q/PyFEPwNEPz8hRD8DRD8/IUQ/AkU/PyFEPwJEPz8iRD8CRD8/IkU/AUQ/PyNEPwFEPz8jRD8BRD8/I0Q/AEU/PyNEPwBEPz8kRD8ARD8/JEQ/AEQ/PyREPwFCPz8mQj8DQD8/KEA/Ag=="},{"id":12,"w":403,"h":286,"x0":41,"y0":180,"ring":"#F582A8","acc1":"#FF78A5","acc2":"#000000","title":"Selbstfuersorge","rle":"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SD8/DUgMUD8/BUgsRxBHPz8OSAxPPz8GSCxIDkg/Pw5IDU4/PwZHLkgNSD8/D0cOTT8/BUcvSAxIPz8QRw9LPz8GRzBIC0g/PxBID0o/PwZHMEkKRz8/EkcRRz8/B0cwSQlIPz8RSBVBPz8JRzFICEk/PxFIPz8hRzFIB0g/PxNHPz8iRzFJBUk/PxRHPz8hRzJJBEg/PxVHPz8hRzJJBEg/PxVHPz8hRzNJAkk/PxVIPz8fRzVJAUg/PxZIPz8fRzZTPz8XSD8/Hkc2Uj8/GEg/Px5HN1E/PxhIPz8eRzdQPz8YST8/Hkc4Tj8/GUg/Px9HN1A/PxhJPz8eRzdQPz8YST8/Hkg2UD8/GEk/Px5INlA/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px5HN1A/PxhJPz8eRzdQPz8YST8/Hkc3UD8/GEk/Px5HN1A/PxhJPz8eRzdQPz8YST8/Hkc3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8eRzdQPz8YST8/Hkc3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px5HN1A/PxhJPz8dSDdQPz8YST8/HEk3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8eRzdQPz8YST8/Hkc3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px1IN1A/PxhJPz8dSDdQPz8YST8/HUg3UD8/GEk/Px5HPz8/Pz8/Ckc/Pz8/Pz8KRz8/Pz8/PwtGPz8/Pz8/Ckc/Pz8/Pz8JSD8/Pz8/PwlIPz8/Pz8/Ckc/Pz8/Pz8KRz8/Pz8/PwtGPz8/Pz8/C0Y/Pz8/Pz8LRz8/Pz8/PwpHPz8/Pz8i"},{"id":13,"w":414,"h":298,"x0":38,"y0":168,"ring":"#919BE6","acc1":"#D2D8E2","acc2":"#000000","title":"Ich geb auf.","rle":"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"},{"id":14,"w":353,"h":264,"x0":56,"y0":202,"ring":"#FA6E78","acc1":"#F56482","acc2":"#E63246","title":"Bin top fit.","rle":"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"},{"id":15,"w":311,"h":340,"x0":93,"y0":126,"ring":"#A882F5","acc1":"#A882F5","acc2":"#000000","title":"Raus","rle":"JkECQT8/Pz8oUT8/Pz8jVT8/Pz8eWT8/Pz8ZXj8/Pz8VYT8/Pz8SZT8/Pz8PZz8/Pz8MUgZQPz8/PwtND08/Pz8/Bk0UTT8/Pz8FTRZMPz8/PwNNGEs/Pz8/AkwbSz8/Pz8BSx1KPz8/PwBKIEo/Pz8+SiJJPz8/PkkkST8/PzxJJUk/Pz88SA5BFkk/Pz87Rw1GE0k/Pz86SAxIE0k/Pz85Rw1JE0g/Pz84SAxLEkk/Pz83SAxMEkg/Pz83SAxNEUg/Pz83Rw1OEEg/Pz83Rw1PEEg/Pz82RwxRD0g/Pz82RwxSDkg/Pz82RwxTDUg/Pz82RwxIAEoNSD8/PzVIC0cCSgxIPz8/NUgLRwJLDEc/Pz81SAtHA0sLRz8/PzVIC0YGSgtGPz8/NkcKRwdKCkc/Pz81RwpHB0sJSD8/PzRICUcISwhIPz8/NUcJRwlLB0g/Pz81RwlHCksHRz8/PzVICEcLSwdHPz8/NUgHRwxNBEg/Pz81SAdHDUwERz8/PzVJBkYPTANIPz8/NUgGRhBMAkg/Pz81SAVHEUwCSD8/PzRIBUcSTAFIPz8/NUgERxNWPz8/NUgERxRWPz8/NUgDRxVVPz8/NUkCRxZUPz8/NkgBSBdTPz8/NkgBRxlTPz8/NUkARxtRPz8/NkgARxxQPz8/NlEdTz8/PzdQHk4/Pz83UB9OPz8/N08gTT8/PzdPIUw/Pz84TiJLPz8/OE4kSj8/PzhRIUk/Pz84UiFJPz8/N1MhSD8/PzhSIUg/Pz84UiJHPz8/OFIiSD8/PzdTIUg/Pz82VCFIPz8/NVcfSD8/PzRZH0c/Pz80Wh9IPz8/MVwfRz8/PzJcHkc/Pz8xXR5HPz8/MV0fRj8/PzBdIEc/Pz8vXSBHPz8/L18eRz8mSj88YB1HPxRoPzFhHEc/DXUFQD8kYRxHPwh+AEU/IGEcRz8Hf0s/G2EbSD8Bf1Y/FmAbSD5/Xj8SYBtIO39kPw9gGkk4f2o/DF8aSTVzCnMCQD8EXhpKMmMobz8CXhhKMVs5RAFjPwBeF0ovXD1BBGQ9YBNLLl0/CmE8YA5PLFs/E147YgdSLFc/HVs5UwFOBFIsVD8jWzdSA2MsVD8oWjRRBmErUz8uWTJPCV4rUj80QAJTMEwOWytRPz1TLkwQVytRPz8BUixKFFQrUT8/BlIpSRhML08/Pw1QJkkcSC5QPz8QUCRJPxNRPz8STyJKPxNRPz8TTyBLPxFRPz8WTyBKPxBPPz8bTh9JPw9PPz8eTh1JPw9PPz8hTRxJPw5PPz8jTBtJPw1PPz8mTBpJPwxPPz8pSxlIPwxNKkY/O0sXST8MTClJPzpLF0k/Ck0pSj87SxZIPwpNKko/PEsUST8KSyxKPz1KFEg/CkstSj8+SRRIPwlLLko/I0EZSRJIPwlLL0o/IUYWSRJIPwhLMEk/IEkWSBFJPwdLMkc/IUkWSRBJPwZLM0Y/IUoXSBBIPwZLN0I/IkoYSA9IPwZKPz8eShhIDkk/BUo/Px9KGEgOST8ESj8/IEoYSQ1IPwRKPz8hShhJDUg/A0o/PyNIGkgNSD8CSz8/JEYbSA1IPwFLPz8/CEgMST8ASz8/PwlIDEk/Sz8/PwpJC0g/Sz8/PwxIC0g+Sz8/Pw1IC0g+Sj8/Pw5IC0g9Sz8/Pw1JC0g9SypEPz8dSQxIO0sqRj8/HEkMSDtLKUk/PxlJDUg6SypLPz8WSgxJOkorTj8/E0kNSTlKLFE/Pw5LDUg5Si1UPz8KSw5IOEsuVj8/B0sOSDhKMFg/PwNLD0g3SjJfPzpLEEg2SjZiPzFNEUg1SjpkPylPEkg1STxlPyVQE0g0Sj9nPxxTFEgzSj8DawJDPwhXFkgySj8HdzdeGEgxSj8Ndy9fGkkwSj8OegtDGWEaSS9LPxFBAn99G0kuSz8df3UeSC5KPyN/ayNILkk/KH9kJkgtSj8rf14pSC1JPzJ/VSxILEk/PwJ5AkksSCtKPz8NbARJLEgrST8/EUkEVwdJLEkpSj8/PwBJLEkoST8/PwNILUgoST8/PwNILUgoSD8/PwRILUgnST8/PwRILUgnST8/PwRILkgmST8/PwRIL0gkST8/PwRJL0kjST8/PwRJL0kiST8/PwVJMEghSj8/PwVJMEghST8/PwZJMEkgST8/PwZJMEkfST8/PwdIMUkeSj8/PwdIMkgeST8/PwhIMkgdSj8/PwhIMkkcST8/PwlIMkkbSj8/PwlIM0gbST8/PwlJM0gaSj8/PwlJM0kZST8/PwpJNEgZST8/PwpJNUgXST8/PwtJNUgWSj8/PwtINkkVST8/PwxIN0gUSj8/PwxIN0gUST8/Pw1IN0kSST8/Pw5IOEkRST8/Pw5IOEkRST8/Pw1JOEoPST8/Pw5JOUkPST8/Pw5JOUoNST8/Pw9KOUkNST8/Pw9KOUoLST8/PxFIO0kLST8/PxFIPEkJSj8/PxFIPUwGST8/PxFIPksGST8/PxFIP0sEST8/PxFJP0wCSj8/PxFJPwBMAUk/Pz8SST8BVj8/PxNJPwJVPz8/E0o/AVU/Pz8TSz8BUz8/PxpGPwFSPz8/Gkc/AVE/Pz8aSD8BUD8/PxpJPwFQPz8/GUo/AlERQj8/PwFLPwJUCEk/PzdABkw/AVcESj8/N0EDTz8AaD8/NkIBUD9pPz82Vj5pPz82SAJLPWk/PzZIA0s7SQFdPz83SARLOkkCWz8/OEgFSzlJBlY/PzlIBks3SQpMPz8/AEgHSzZIPz8/GUgISzRJPz8/GUgITDNJPz8/GEkJTTFIPz8/GUkLTS5JPz8/IkANTC1IPz8/I0ANTC1IPz8/IkEOTCtJPz8/G0gPTCtIPz8/G0gQTCpIPz8/G0gRTClIPz8/G0gSTCdIPz8/HEgTSydIPz8/HEgUSyVJPz8/HEgVSyNJPz8/HEkVTCJJPz8/HEgXTCFIPz8/HUgXTCBJPz8/HUgaSh9IPz8/HkgbSh5IPz8/HkgbSh1JPz8/HkgcShxIPz8/H0gcShtJPz8/H0ceShpJPz8/HkgfSRpJPz8/HkgfSRlJPz8/H0ggSRhJPz8/H0chSRdJPz8/IEchSRdJPz8/IEchSRZJPz8/IEghSRZJPz8/IEghSRZJPz8/IEghSRVJPz8/IUggShVJPz8/IEkfShZJPz8/IEkeSxVJPz8/IUgeTRRJPz8/IkgdTBVJPz8/IkgcTBVJPz8/I0gbTBZIPz8/JEgaTRVJPz8/JEgaTBdJPz8/I0gZTBhJPz8/IkkYTBhJPz8/I0kWTBpJPz8/I0kVTBtIPz8/JEgUTRtJPz8/JEgTTRxJPz8/JEgRTh1JPz8/JEgQTR5JPz8/JUgPTR9JPz8/JUgNTiBJPz8/JEkMTiBJPz8/JUkLTiFJPz8/JUkIUCFKPz8/JUkHTyNJPz8/JkgHTiVJPz8/JkgFUCRJPz8/J0gETyZJPz8/J0gCUCdIPz8/KEgBTyhJPz8/KFgqST8/PydYK0k/Pz8nVytJPz8/KFUtST8/PyhVLUk/Pz8oVSxJPz8/KVcqSD8/PypYKEk/Pz8rWSZJPz8/K1olST8/PytbI0k/Pz8rXCNJPz8/K10jSD8/PytdI0g/Pz8rXSJJPz8/K10iST8/PyteIUk/Pz8rXiBJPz8/LF4gST8/PytfIEk/Pz8rXyBIPz8/LF8fST8/PyxfH0k/Pz8rXx9JPz8/LF8fST8/PyxfH0g/Pz8tXh9JPz8/LV0gST8/Py1cIUg/Pz8uWyFJPz8/LkgBTyJJPz8/LUkDTCNIPz8/LkkFRyZIPz8/LkkIQCpIPz8/LkkzST8/Py5JM0g/Pz8vSDRIPz8/L0gzST8/Py9IM0g/Pz8wSDJJPz8/MEgyST8/PzBJMUg/Pz8xSTBJPz8/MUkwST8/PzFJMEk/Pz8xSTBJPz8/MUgySD8/PzFIMUk/Pz8xSDFIPz8/MkgxSD8/PzJIMUg/Pz8xSTE="},{"id":16,"w":345,"h":288,"x0":49,"y0":178,"ring":"#FAC34B","acc1":"#FAB932","acc2":"#000000","title":"Passt!","rle":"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Wz8/PyVHJUkeVT8/PytIJUgeUAFAPz8/LUglSR1IAkA/Pz80SCRKHUg/Pz84SCVIHUk/Pz85RyRJHUk/Pz84SCRJHUk/Pz84SCRJHEk/Pz85RyVJHEk/Pz85SCJLHEk/Pz85SCFLHUk/Pz85SCBLHkk/Pz86Rx9LH0k/Pz85SR5KIEk/Pz85SB5LH0k/Pz86Rx5LIEg/Pz87SB1KIUg/Pz87SBpMIkg/Pz87SBlMI0g/Pz88SBdMJEg/Pz88SBdLJUg/Pz87SRZMJEk/Pz87SBZMJUg/Pz88SBVMJkg/Pz88SBRLKEg/Pz88SRFMKUg/Pz88SRBMKkg/Pz89SA9MK0g/Pz88SQ9MKkk/Pz88SQ5MK0k/Pz88SA5MLEg/Pz89SAxNLUg/Pz89SQlNL0g/Pz8+SAhNMEg/Pz8+SAdNMUg/Pz8+SAdMMkg/Pz8+SAZMMkk/Pz89SAZNMkg/Pz8+SQFONUg/Pz8/SAFNNkg/Pz8/VzdIPz8/P1Y4SD8/Pz9YNkg/Pz8/WjNJPz8/Pl0xSD8/Pz8AXi9IPz8/PwBfLkg/Pz8/AF8uSD8/Pz8AYC1IPz8/PwBgLUg/Pz8/AGErST8/Pz8AYStJPz8/PwBiKkg/Pz8/AWIqSD8/Pz8BYipIPz8/PwFiKkg/Pz8/AWIqSD8/Pz8BYitHPz8/PwFiK0c/Pz8/AWIqRz8/Pz8CYipHPz8/PwJhK0c/Pz8/AmErRz8/Pz8CYStHPz8/PwJhK0g/Pz8/AWErSD8/Pz8BYCtIPz8/PwJgK0g/Pz8/Al4tSD8/Pz8CXS5IPz8/PwJJAFEvSD8/Pz8DSANNMUc/Pz8/A0gGRQBBM0c/Pz8/Akk/Akg/Pz8/Akk/Akg/Pz8/Akg/A0g/Pz8/Akk/Akg/Pz8/Akk/Akg/Pz8/A0g/Akg/Pz8/A0g/Akg/Pz8/A0g/Akg/Pz8/A0g/Akg/Pz8/Akk/Akc/Pz8/A0k/Akc/Pz8/A0k/Akc/Pz8/BEg/Akg/Pz8/A0g/Akg/Pz8/A0g/Akg/Pz8/A0k/AEk/Pz8/Akk/AUk/Pz8/Akk/AUg/Pz8/A0k/Akc/Pz8/BEg/Akc/Pz8/BEg/Akc/Pz8/BEg/Akg/Pz8/A0k/AEk/Pz8/A0k/AEk/Pz8/Ako/AEg/Pz8/BEg/AUg/Pz8/BEg/AUg/Pz8/BEg/Akc/Pz8/BEg/Akc/Pz8/BEks"},{"id":17,"w":275,"h":295,"x0":95,"y0":151,"ring":"#68B5FA","acc1":"#91a0b4","acc2":"#000000","title":"Gehirn laedt...","rle":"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"},{"id":18,"w":251,"h":295,"x0":107,"y0":151,"ring":"#F26D7D","acc1":"#eb3741","acc2":"#ff96a5","title":"Unschuldig...","rle":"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PxNdOUUDRQpFJ0U/E105RQNFCkUnRT8TXTlFA0UKRSdHPxNbOUUFRQhFJ0c/E1s5RQVFCEUpRT8TWzlFBUUIRSlFPxNbOUUFRQhFKUU/E1s5RQVFCEUpRT8TWzlFBUUIRSlHPxFZO0UFRwZFKUc/EVk7RQVHBkUrRT8RRQNPOUcHRQZFK0U/EUUDTzlHB0UGRStFPw9HA085RQlFBkUrRT8PRwNPOUUJRQZFK0c/DUcDTzlFCUUGRStHPw1HA085RQlFBkUtRT8NRQdFAUU5RQlHBEUtRT8NRQdFAUU5RQlHBEUtRT8LRw9HN0ULRQRFLUU/C0cPRzdFC0UERS1HPwlFE0U3RQtFBEUtRz8JRRNFN0ULRQRFL0U/CUUTRzVFC0UERS9FPwlFE0c1RQtFBEUvRT8HRxVFM0UNRQRFL0U/B0cVRTNFDUUERS9HPwVFF0UzRQ1HAkUvRz8FRRdFM0UNRwJFMUU/BUUXRzFFD0UCRTFFPwVFF0cxRQ9FAkUxRT8DRRtFMUUPRQJFMUU/A0UbRTFFD0UCRTFHPwFFG0cvRQ9FAkUxRz8BRRtHL0UPRQJFM0U/Rx1FLUcPRQJFM0U/Rx1FLUcPRQJFM0U/RR9FLUURRQJFM0U/RR9FLUURRQJFM0c9RSFFK0URRQJFM0c9RSFFK0URRQJFNUU7RyFFK0URRQJFNUU7RyFFK0URRQJFNUU7RSNHKUURRwBFNUU7RSNHKUURRwBFN0U3RyVFKUUTRQBFN0U3RyVFKUUTRQBFN0U3RSdFJ0UVRQBFN0U3RSdFJ0UVRQBFN0c1RSdHJUUVRQBFN0c1RSdHJUUVRQBFOUUzRylFJUUVRQBFOUUzRylFJUUVRQBFOUUzRStHI0UVRQBFOUUzRStHI0UVRQBHOUUvRy1FIUcVRQBHOUUvRy1FIUcVRQBHOUUvRS9HH0UXRQBHOUUvRS9HH0UXRQJFOUctRTFFH0UXRQJFOUctRTFFH0UXRQJFO0UrRTNFH0UXRQJFO0UrRTNFH0UXRQJFO0UrRTVFHUUXRQJFO0UrRTVFHUUXRQJFPUUnRTdFG0UZRQJFPUUnRTdFG0UZRQJFPUUnRTlFGUUZRQJFPUUnRTlFGUUZRQJFPUcjRzlFGUUZRQJFPUcjRzlFGUUZRQJFP0UjRT1FFUUbRQJFP0UjRT1FFUUbRQJFP0cfRz1HE0UbRQJFP0cfRz1HE0UbRQJFPwFFH0U/AUUTRRtFAkU/AUUfRT8BRRNFG0UCRT8DRRtFPwNHD0UdRQJFPwNFG0U/A0cPRR1FAkU/A0cXRz8FRQ9FHUUCRT8DRxdHPwVFD0UdRQJFPwVFF0U/B0cLRx1FAkU/BUUXRT8HRwtHHUUCRz8DRxNHPwlHCUUfRgFHPwNHE0c/CUcJRR9GAUc/BUcPRz8NRwVHH0UCRz8FRw9HPw1HBUcfRQRFPwdHC0c/EVEjQwRFPwdHC0c/EVEjQwRFPwlHB0c/FU0uRT8JRwdHPxVNLkU/C1M/GUkwRT8LUz8ZSTBFPw1PPz8WRT8NTz8/FkU/D0k/PxpFPw9JPz8aRT8/PzRFPz8/NEU/Pz80RT8/PzRFPz8/NEU/Pz80RT8/PzA="},{"id":19,"w":300,"h":245,"x0":83,"y0":201,"ring":"#5AD2F4","acc1":"#000000","acc2":"#000000","title":"Cool bleiben","rle":"Pz82az8/Pz9rPz8/P2s/Pz8vf0g/Pz8if0g/Pz8if0g/Pz8Vf2A/Pz8Kf2A/Pz8Df28/Pzt/bz8/O39vPz8waTZePz8raTZePz8raTZePz8mXj8TVj8/IV4/E1Y/PxlcPyVRPz8WXD8lUT8/Flw/JVE/PxFZPzJRPz8MWT8yUT8/B1Y/P08/PwRWPz9PPz8EVj8/Tz8+VD8/DEw/PFQ/PwxMPzxUPz8MTD83VD8/FEw/NFQ/PxRMPy9UPz8bTD8tVD8/G0w/LVQ/PxtMPyhUPz8jUT8gVD8/I1E/HVE/PxdmPxpRPz8XZj8aUT8/F2Y/FVE/PwJ/QD8VUT8/An9APxVRPz8Cf0A/ElI/In9kPxBSPyJ/ZD8OTj8Lf38/EE4/C39/PxBOPwt/fz8NTxt/f3E/DU8bf39xPwtMEX9/BkUEbj8LTBF/fwZFBG4/C0wRf38GRQRuPwVPDH9qDEwJRQRuPwVPDH9qDEwJRQRuPwVPDH9qDEwJRQRuPwNODH9tDEwPRAJrPwNODH9tDEwPRAJrPwBPDmcGRwRxD1EHRARpPwBPDmcGRwRxD1EHRARpPwBPDmcGRwRxD1EHRARpPU0WZAlHAXEPUQdzPU0WZAlHAXEPUQdzO0wuUQpGBWgSVgdHBF4+TC5RCkYFaBJWB0cEXj5MLlEKRgVoElYHRwReO0wzUglKAWYUVwRrO0wzUglKAWYUVwRrO0wzUglKAWYUVwRrO0o4VAdHBGMXf0U7SjhUB0cEYxd/RTlJO1QJTAJcG39DOUk7VAlMAlwbf0M5STtUCUwCXBt/QzZJPwFWCkYCWSF+OEk/AVYKRgJZIX41TD8DVwRmKV4KSThMPwNXBGYpXgpJOEw/A1cEZileCkk2TD8Ifj8PTzZMPwh+Pw9PNkw/CH4/D082ST8Qcz8TTjlJPxBzPxNONko/FWs/E047Sj8Vaz8TTjtKPxVrPxNOOUw/HVs/E1Q7TD8dWz8TVDtMPx1bPxNUOEw/Pz8IVj5MPz8/CFY+ST8/PwBcPwNJPz8/AFw/A0k/Pz8AXD8ASj8/NWQ/BUo/PzVkPwVKPyxSG3Y/DUo/LFIbdj8NSj8sUht2PwtJPy9/YD8QST8vf2A/EEk/L39gPxBJPy9/TgZKPxBJPy9/TgZKPw1KPzlzGUo/DUo/OXMZSj8NSj85cxlKPwtJPz8/Cko/C0k/Pz8KSj8LST8/PwpKPwtJPz8/Cko/C0k/Pz8KSj8IST8/Pw1KPwhJPz8/DUo/CEk/Pz8NSj8IST8/Pw1KPwhJPz8/DUo/BUo/Pz8PSj8FSj8/Pw9KPwVKPz8/D0o/BUo/Pz8PRz8ISj8/Pw9HPwhHPz8/Ekc/CEc/Pz8SRz8IRz8/PxJHPwZJPz8/Ekc/Bkk/Pz8SRz8GST8/PxJHPwZJPz8/Ekc/Bkk/Pz8SRz8DSj8/PxRHPwNKPz8/FEc/A0o/Pz8URz8DSj8/PxRHPwNKPz8/FEc/A0c/Pz8XRz8DRz8/PxdHPwNHPz8/F0c/AUk/Pz8XRz8BST8/PxdHPwFJPz8/F0c/AUk/Pz8XRz8BST8/PxdHPwFGPz8/Gkc/AUY/Pz8aRz8BRj8/PxpHPkk/Pz8aRz5JPz8/Gkc+ST8/PxhJPkk/Pz8YST5JPz8/GEk+ST8/PxhJPkk/Pz8YST5JPz8/GEk+Rz8/PxpJPkc/Pz8aSTtKPz8/Gkk7Sj8/PxpJO0o/Pz8aSTtKPz8/Gkc9Sj8/PxpHPUo/Pz8aSTtKPz8/Gkk7Sj8/PxpJO0c/Pz8dWStHPz8/HVkrRz8/Px1ZKUk/Pz8dXiRJPz8/HV4kST8/Px1hIUk/Pz8dYSFJPz8/HWEhSStHPz8pRwxOH0krRz8/KUcMTh9JK0c/PylHDE4fRy1NPz8gShFMHEctTT8/IEoRTBxHLU8/Px5KFEwZRy1PPz8eShRMGUctTz8/HkoUTBlHM0w/PxtKFkoZRzNMPz8bShZKFko1TD8/GUccSRRKNUw/PxlHHEkUSjVMPz8ZRxxJFEo4TD8/DFQbRxRKOEw/PwxUG0cUSjhMPz8MVBtHFEo7Tj83ZhlHFEo7Tj83ZhlHFEc/A0w/LG4ZShFHPwNMPyxuGUoRRz8DTD8sbhlKEUc/BUw/I3MbShFHPwVMPyNzG0oRRz8ITz8XWTtKEUc/CE8/F1k7ShFHPwhPPxdZO0oRRz8NTCRRGVQ/BUcURz8NTCRRGVQ/BUcURz8NTCRRGVQ/BUcRSj8QThRpB1Q/CkcRSj8QThRpB1Q/CkcRSj8STwx/Rj8NSRFKPxJPDH9GPw1JEUo/Ek8Mf0Y/DUkRSj8VUQR/Qz8QShNKPxVRBH9DPxBKE0o/Gl8eXD8ITBNKPxpfHlw/CEwTSj8aXx5cPwhME0o/HVQmYz5MFko/HVQmYz5MFko/HVQmYz5MFko/IlcbTARfLk4ZSj8iVxtMBF8uThlKPydhB08OZBlUG0o/J2EHTw5kGVQbSj8nYQdPDmQZVBtKPyxxGX9GIEo/LHEZf0YgSj80ZCl1Jko/NGQpdSZKPzRkKXUmSj8/BFE2ZitKPz8EUTZmK0o/PwRRNmYrSj8/AU8/FUcwSj8/AU8/FUcwSj8IRC5RPxhHMEo/CEQuUT8YRzBKPwhELlE/GEcwSj8FTCRRPx1KLUo/BUwkUT8dSi1KPwhPE1o/H0otSj8ITxNaPx9KLUo/CE8TWj8fSi1KPwh4PyhHLUo/CHg/KEctSj8IeD8oRy1KPw1uPy1JK0o/DW4/LUkrSj8VXj83RytKPxVePzdHK0o/FV4/N0cuRD8/Py9FMEQ/Pz8vRS0="},{"id":20,"w":300,"h":235,"x0":83,"y0":211,"ring":"#FAD25F","acc1":"#000000","acc2":"#000000","title":"Haha!","rle":"Pz8/NUM/Pz8/J0M/Pz8/J0M/Pz8/JUU/Pz8/JUU/Pz8/JUc/Pz8/I0c/Pz8/I0U/Pz8/JUU/G0I/Pz8ERxZDPwBCPz8/BEcWQz5GPz8/AkcUSDtGPz8/AkcUSDtGPz8/AkcSRz5GPz8/AkcSRz5GPz8/AkUSST5GPz8/AkUSST5IPz8/AEUQST8ASD8/PwBFEEknQxRIPz8+Rw5JKUMUSD8/PkcOSSlFFEY/Pz5HDEkrRRRGPz8+RwxJK0UURj8/PkcMSStIEUY/Pz5FDkctSBFGPz8+RQ5HLUoPRj8/PkUMRy9KD0Y/Pz5FDEcxSg1GPz8+RQxFM0oNRj8/PkUMRTVKDkM/Pz8TQTdKDkM/Pz8TQTlKDEM/Pz8/D0oMQz8/Pz8SRz8/Pz8jRz8/Pz8lRz8qVj8/IUc/KlY/PyVBPx10Pz8WQT8ddD8/Pyx/Rj8/PyR/Rj8/Px5/Uz8/Pxd/Uz8/Pxd/Uz8/PxBhHl8/Pz8KYR5fPz8/BFo4Vj8NRT8sWjhWPw1FPyhWPwhSPwdJPyZWPwhSPwdJPyBTPxhPOlY/HFM/GE86Vj8XUj8iUDNaPxVSPyJQM1oQRTpSPypOMVwORTpSPypOMVwMSTZOPzRML1wMSTZOPzRML1wMTAFHJU4/PEwrXAxMAUclTj88TCtcBlwjSz8/A0orXAZcI0s/PwNKK1wEYB9LPy5EFEkpXARgH0s/LkQUSSlcBGAfSz8uRBRJKVwEYBpMPzBIFEkpXAJgGkw/MEgUSSl/QBhMPzJIFkknWgFjGEw/MkgWSSdaAWMWTCVBPwxIGEknWAFjFkwlQT8MSBhJJ1gEXhZKJEg/CkgaRylUBl4WSiRIPwpIGkcpVAZeFkgmSj8uRydQCl4WSCZKPy5HJ1AMWhZHKUo/LkcnRhZaFkcpSj8uRydGGFYWRytIPzJFJUgYVhZHK0g/MkUlSBpQGEktRD80SCJIGlAYSS1EPzRIIkggShhHPz8pSCJGIkoYRz8/KUgiRiZGGEc/PwxBGkggSCZGGEc/PwxBGkggSCZGGEc/PwxBGkggSCZIFEc/PwhJGkYgSCZIFEc/PwhJGkYgSCZIFEc/PwFQGkYeRylIFEc/PwFQGkYeRytGFEU/O1gaSBxHK0YURT87WBpIHEcrSBBHPzBfHkgcRS1IEEc/MF8eSBxFLUgQRylSJWckRhxHLUgQRylSJWckRhxHMEUQRyl/VQFIJEYcRzBFEEcpf1UBSCRGHEcwRw5HKX9NCUgkRhpHMkcORyl/TQlIJEYaRzJHDkcpRwF4FEgiSBpHMkcORylHAXgUSCJIGkc0RRBFKUcUUiVHJUgYRzZFEEUpRxRSJUclSBhHNkcORylFPw1HJUgYRzZHDkcpRT8NRyVIGEc2Rw5HKUU/DUclSBhHNkcORylHPwlHJ0UZRzhHDkcpRz8JRydFGUc6RwxHKUc/B0klRxlHOkcMRylHPwdJJUcZRzpHDkcpSD8ERydHF0c8Rw5HKUg/BEcnRxdHPkcMSSdIPwJHKUUZRz5HDEknSD8CRylFGUc+Rw5HKUg+SSdHFkg/AEcORylIPkknRxZIPwJHDEkpSDpJKUUWSD8ERwxJKUg6SSlFFkg/BEcKTiZKM0wpRxRKPwRHCk4mSjNMKUcUSj8GRwhQJkovTClHFkg/CEcIUCZKL0wpRxZIPwhHBkcBSidLJ04pSRRIPwpHBkcBSidLJ04pSRRIPwxIA0cDSidNHVAtRxRKPwxIA0cDSidNHVAtRxRKPw5IAUUHSilSDVQuSRJJPxFIAUUHSilSDVQuSRJJPxFIAUUHSilSDVQuSRJJPxFQCkkpbzRJDkk/E1AKSSlvNEkOST8VTgxHLWc6Rw5HPxdODEctZzpHDkc/GUwOQzVbPwBHDEc/G0wOQzVbPwBHDEc/G0o/F0E/D0UKRz8dSj8XQT8PRQpHPyBJPz8nRQhJPyBJPz8nRQhJPyJJPz8lRQVKPyRJPz8lRQVKPyJNPz8jRQNKPyRNPz8jRQNKPyRPPz8hRQFKPyZPPz8hRQFKPyZRPz8fUD8oUT8/H1A/KEUDSj8/HE4/KkUDSj8/HE4/KkUDSj8/HE4/KkUFSj8/Gks/LUUFSj8/Gks/KkgFTD8/GEk/LEgFTD8/GEk/LEgJSj8/GEc/LEgJSj8/GEc/LEgLSj8/FkU/LkgLSj8/FkU/LkgORz8/FkU/LkgORz8/FkU/LkYUQT8/GEU/LkYUQT8/GEU/LkY/Py9FPy5GPz8vRT8uRj8/L0c/LEY/Py9HPyxGPz8vRz8sRj8/L0c/Kkg/Py9HPypIPz8vRz8qSD8/L0c/Kkg/Py9HPypIPz8vRz8qSD8/L0c/Kkg/Py9HPypIPz8vRz8qSD8/L0c/Kkg/Py9HPypIPz8vRz8qSD8/L0c/Kkg/Py9HPypGPz8xRz8qRj8/MUc/KkY/PzFHPypGPz8xRz8qRj8/MUc/KkY/PzFHPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/KkY/PzNFPypGPz8zRT8qRj8/M0U/LEQ/PzNDPy5EPz8zQz8E"},{"id":21,"w":240,"h":295,"x0":113,"y0":151,"ring":"#A882F5","acc1":"#000000","acc2":"#000000","title":"Pssst!","rle":"Pz8gbj8/PwBuPz8/AG4/PzV/RD8/Kn9EPz8qf0Q/PyJ/UT8/HX9RPz8df1E/PxVgIls/Pw9gIls/PwddOFI/PwVdOFI/PwVdOFI/P1g/C00/PFg/C00/PFg/C00/N1U/Fk0/NFU/Fk0/NFU/Fk0/LFc/H0o/LFc/H0o/Jlg/J0k/JFg/J0k/JFg/J0k/H1U/MUc/H1U/MUc/H1U/MUc/HFI/N0c/HFI/N0c/HFI/N0c/F1I/PEc/F1I/PEc/EVA/PwJJPxFQPz8CST8RUD8/Akk/D08/PwVJPw9PPz8FST8PTz8/BUk/DE8/PwVKPw5PPz8FSj8IUD8/B0o/C1A/PwdKPwtQPz8HSj8JTxVHPylNPwlPFUc/KU0/CU8VRz8pTT8GTRdKPyRPPwlNF0o/JE8/CU0XSj8kTz8GTR1HPx5QPwtNHUc/HlA/CE0/PwJSPwtNPz8CUj8LTT8/AlI/CUw/PwBSPw5MPz8AUj8OTD8/AFI/C0o/PFg/Dko/PFg/Dko/PFg/C0o/Olo/Dko/Olo/DEk/GUUVVwJKPwlJPxlFFVcCSj8JST8ZRRVXAko/Bko/GUcNWgpHPwZKPxlHDVoKRz8GSj8ZRw1aCkc/A0o/HEcEWxJHPwNKPxxHBFsSRz8DSj8cRwRbEkc/AE0/HGIYRz8ATT8cYhhHPkw/HF0gSjtMPxxdIEo7TD8cXSBKO0o/Fl0qSDtKPxZdKkg7Sj8WXSpIOEoqSBRmMkg4SipIFGYySDVKK39GMkg1Sit/RjJINUorf0YySDVHLnUFSjJINUcudQVKMkg1Ry51BUoySDJKMGYSSjJIMkowZhJKMkgySjBmEkoySDBKPyxKMkgwSj8sSjJIMEc/L0oBQi1IMEc/L0oBQi1IMEc/L0oBQi1ILUo/L1UnSC1KPy9VJ0gtSj8vVSdIKko/MlUnSCpKPzJVJ0gqSj8yVSdIKko/MlUnSCpKPzJVJ0goST81VyVIKEk/NVclSChJPzVXJUgoRz83VyVIKEc/N1clSChHPzdXJUglSj83VyVIJUo/N1clSCVHPzpVJ0glRz86VSdIJUc/OlUnSCJKPzdYJ0giSj83WCdIIko/N1gnSCJHPzpSLUgiRz86Ui1IIkc/OlItSB9KPzpSLUgfSj86Ui1IH0o/N1IwSB9KPzdSMEgfSj83UjBIH0g/OUo4SB9IPzlKOEgfSD85SjhIHUo/OUc7SB1KPzlHO0gdSj85RztIHUo/N0k7SB1KPzdJO0gdRz86STtIHUc/Okk7SB1HPzpJO0gdRz83Sj1IHUc/N0o9SB1HPzdKPUgaSj83Sj1IGko/N0o9SBpKPzdKPUgaRz86Rz8ASBpHPzpHPwBIGkczRztKPwBIGkczRztKPwBIGkczRztKPwBIGkczTTVKPwBIGkczTTVKPwBIGkczTTVKPwBIF0ozTzBKPwNIF0ozTzBKPwNIF0o2UipKPwFKF0o2UipKPwFKF0o2UipKPwFKF0c+TyhIPwNKF0c+TyhIPwNKF0c+TyhIPwNKF0c/AVUdSj8DShdHPwFVHUo/A0oXRz8BVR1KPwNKF0c/BlIbRz8GShdHPwZSG0c/BkoXRz8MVQ9KPwZKF0c/DFUPSj8GShdHPwxVD0o/BkoXRz8RVQpKPwZHGkc/EVUKSj8GRxpHPxFVCko/BkcaRz8XVAJKPwlHGkc/F1QCSj8JRxpHPxdUAko/CUcaRz8cXT8JRxpHPxxdPwlHF0o/IlQ/DEcXSj8iVD8MRxdKPyJUPwxHF0g/KU0/DkcXSD8pTT8ORxdIPylNPw5HF0g/MUI/EUcXSD8xQj8RRxdIPzFCPxFHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxdIPz8/BkcXSD8/PwZHF0g/Pz8GRxpHPz8/BEcaRz8/PwRHGkc/Pz8ERxpHPz8/BEcaRz8/PwRHGkc/Pz8ERxpHPz8/BkgXRz8/PwZIF0c/Pz8GSBdHPz8/BkgXRz8/PwZIF0c/Pz8GSBdHPz8/BkgXRz8/PwZIF0c/Pz8GSBdHPz8/BkgXRz8/PwZIF0o/Pz8DSBdKPz8/A0gaRz8/PwNIGkc/Pz8DSBpHPz8/A0gaRz8/PwNKGEc/Pz8DShhHPz8/A0oYRz8/PwZHGEc/Pz8GRxhHPz8/BkcYRz8/PwZHGEc/Pz8GRxhKPz8/A0cYSj8/PwNHGEo/Pz8DRxtHPz8/A0cbRz8/PwNHG0c/Pz8DRxtHPz8/BkcYRz8/PwZHGEc/Pz8GRxhHPz8/BkcYRz8/PwZHGkg/Pz8DRxpIPz8/A0caSD8/PwNHGkg/Pz8DShdIPz8/A0oXSD8/PwNKF0g/Pz8DShdIPz8/A0oXSD8/PwZHF0g/Pz8GRxdIPz8/BkcaRz8/PwRKF0c/Pz8EShdHPz8/BEoXRz8/PwZIF0c/Pz8GSBdHPz8/BkgXRz8/PwZIF0c/Pz8GSBpHPz8/A0oYRz8/PwNKGEc/Pz8DShhHPz8/BkcYRz8/PwZHGEc/Pz8GRz8/PydHPz8/J0cH"},{"id":22,"w":248,"h":295,"x0":109,"y0":151,"ring":"#FA78B9","acc1":"#ff9bb4","acc2":"#000000","title":"Hab dich lieb","rle":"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"},{"id":23,"w":300,"h":222,"x0":83,"y0":224,"ring":"#FAC35A","acc1":"#000000","acc2":"#000000","title":"Ueberfordert","rle":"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"},{"id":24,"w":255,"h":295,"x0":105,"y0":151,"ring":"#8CE191","acc1":"#000000","acc2":"#000000","title":"Rock'n'Roll!","rle":"Pz8/EUI/Pz87Qj8/PztCPz8/JEQORz8/PyJEDkc/Pz8iRA5HPz8/IkcLRT8/PyRHC0U/Pz8kRwtFPz8/J0QLRT8/PydEC0U/Pz8nRAtFPz8/J1Y/Pz8nVj8/PydWPz8/KVE/Pz8sUT8/PyxRPz8/LFQ/Pz8pVD8/PylUPz8/KVQ/Pz8pVD8/PylRPz8/LFE/Pz8sUT8/Py9OPz8/L04/Pz8vTj8/PzJIPz8/NUg/Pz81SD8/PzVIPz8/NUg/Pz81SD8dRT8/FEU/HUU/PxRFPx1FPz8URT8dRT8/FEU/HUU/PxRFPx1FPz8URT8aSD8/FEU/Gkg/PxRFPwZCE0U/PxRFPwZCE0U/PxRFPwZCE0U/PxRFPwRHDUg/PxRFPwRHDUg/PxRFPwRHDUg/PxRFPwZICEo/PxRFPwZICEo/PxRFPwZICEo/PxRFPwlIAk0/PxRFPwlIAk0/PxRFPwlIAk0/PxRFPwxWPz8URT8MVj8/FEU/DFY/PxRFPw9TPz8USD8MUz8/FEg/DFM/PxRIPwxTPz8USD8MUz8/FEg/DFM/PxRIPwxTPz8USD8MUz8/FEg/D00/PxdIPw9NPz8XSD8PTT8/F0g/F0U/PxdIPxdFPz8XSD8XRT8/F0g/F0U/PxdIPxdFPz8XSD8XRT8/F0g/F0U/PxpFPxdFPz8aRT8XRT8/GkU/F0U/HmEZRT8XRT8eYRlFPxdFPx5hGUU/F0g/DHwNRT8XSD8MfA1FPxdIPwx8DUU/F0g/AWETXAJFPxdIPwFhE1wCRT8XSDZbM1Y/F0g2WzNWPxdINlszVj8aRSpZPwlWPxJFKlk/CVY/EkUqWT8JVj8SRSFWPyFQPwxFIVY/IVA/DEUhVj8hUD8MRRxQPzROPwZFHFA/NE4/BkUcUD80Tj8GRRZQPz8ASz8DRRZQPz8ASz8DRRZQPz8ASz8DSA1OPz8OSj5IDU4/Pw5KPkgNTj8/Dko+SApLPz8XSjtICks/PxdKPkUFSj8/BkIYSDtFBUo/PwZCGEg7RQVKPz8GQhhIO0UCSj8/BkgYSDhFAko/PwZIGEg4RQJKPz8GSBhIOE4/PzBINU4/PzBINU4/PzBINUs/PzZIMks/PzZIMks/PzZIL0s/GkU/G0UvSz8aRT8bRS9LPxpFPxtFLE4/GkU/G0cqTj8aRT8bRypOPxpFPxtHKEcCRT8/P0QoRwJFPz8/RChHAkU/Pz9EJUcFRT8/P0QlRwVFPz8/RCJHCEU/PzlKIkcIRT8/OUoiRwhFPz85SiJFCkU/Py5TJEUKRT8/LlMkRQpFPz8uUyFICkU/PxRnJ0gKRT8/FGcnSApFPz8UZyRIDUg/OnUtSA1IPzp1LUgNSD86dS1FE0U/CX9PPwRFE0U/CX9PPwRFE0U/CX9PPwFIE0Uqf1U/GkgTRSp/VT8aSBNFKn9VPxdIFkUnbRtIPx1IFkUnbRtIPx1FGUU/NEU/HUUZRT80RT8dRRlFPzRFPxtHGUU/NEU/G0cZRT80RT8bRxlFPzRFPxtEHEU/NEg/GEQcRT80SD8YRBxFPzRIPxVHHEg/NEU/FUccSD80RT8VRxxIPzRFPxVEH0g/NEg/EkQfSD80SD8SRB9IPzRIPw9HIkU/N0U/D0ciRT83RT8PRyJFPzdFPw9FJEU/N0c/DUUkRT83Rz8KSCRFPzpEPwpIJEU/OkQ/CkgkRT86RD8KRSdFPzpEPwpFJ0U/OkQ/CkUnRT86RD8KRSdFPzpHPwdFJ0U/Okc/B0UnRT86Rz8ESCdFPz1EPwRIJ0U/PUQ/BEgnRT89RD8ERSpHPztHPwFFKkc/O0c/AUUqRz87Rz8BRSpHPztHPwFFKkc/O0c/AUUqRz87Rz8BRSpHPz1FPwFFKkc/PUU/AUUqRz89RT8BRSpHPz1FPwFFKkc/PUU+SCpHPz1IO0gqRz89SDtIKkc/PUg7SCpHPz8ARTtIKkc/PwBFO0gqRz8/AEU7RS1FPz8CRTtFLUU/PwJFO0UtRT8/AkU7RS1FPz8CSDhFLUU/PwJIOEUtRT8/Akg4RT8/OUU4RT8/OUU4RT8/OUU4RT8/OUU4RT8/OUU4RT8/OUU4RT8/OUU4RT8/OUU1SD8/OUgySD8/OUgySD8/OUgySD8/PEUySD8/PEUySD8/PEUySD8/PEUySD8/PEUySD8/PEUyRT8/P0UyRT8/P0UyRT8/P0UyRT8/P0gvRT8/P0gvRT8/P0gvRT8/PwJFL0U/Pz8CRS9FPz8/AkUvRT8/PwJFL0U/Pz8CRS9FPz8/AkUvRT8/PwJFL0U/Pz8CRS9FPz8/AkUvRT8/PwJFL0U/Pz8CRS9FPz8/AkgsRT8/PwJILEU/Pz8CSClIPz8/AkgpSD8/PwJIKUg/Pz8CSClIPz8/AkgpSD8/PwJIKUg/Pz8CSClIPz8/BUUpSD8/PwVFKUg/Pz8FRSlIPz8/BUUpSD8/PwVFKUg/Pz8FRSlIPz8/BUUpSD8/PwVFKUg/Pz8FRSlIPz8/BUUpSD8/PwVFKUU/Pz8IRSlFPz8/CEUpRT8/PwhFKUU/Pz8IRSlFPz8/CEUpRT8/PwhFKUU/Pz8IRydFPz8/CEcnRT8/PwhHJ0U/Pz8IRydFPz8/CEcnRT8/PwhHJ0U/Pz8IRydFPz8/CEcnRT8/PwhHJ0U/Pz8IRydFPz8/CEcnRT8/PwtEJ0U/Pz8LRCdFPz8/C0QnSD8/PwhEJ0g/Pz8IRCdIPz8/CEQnSD8/PwhEJ0g/Pz8IRCdIPz8/CEQnSD8/PwhEJ0g/Pz8IRCdIPz8/CEQnSD8/PwhEJ0g/Pz8IRCdIPz8/CEQnSD8/PzVIPz8/NUg/Pz81SD8/PzVIPz8/NQ=="},{"id":25,"w":282,"h":295,"x0":92,"y0":151,"ring":"#F582B9","acc1":"#f891af","acc2":"#000000","title":"Baeaeae!","rle":"Pz8kbT8/PyttPz8/K20/Pz8ef0U/Pz8Tf0U/Pz8Lf1U/Pz8Df1U/PzxZL1k/PzVZL1k/PzFQPwdUPz8rUD8HVD8/JFE/FVM/Px1RPxVTPz8dUT8VUz8/GU4/I1A/PxVOPyNQPz8RTj8tTz8/DE4/LU8/PwdOPzlMPz8DTj85TD8/AUw/PwFMPz1MPz8BTD85TD8/Ckk/N0w/PwpJPzJMPz8TSD8vTD8/E0g/L0w/PxNIPy1KPz8ZSD8rSj8/GUg/J0w/Px1IPyVMPz8dSD8jSj8/I0g/IUo/PyNIPxxKGUQ/J0ccRT8cShlEPydHHEU/GkoZSD8lShtFPxhKGUg/JUobRT8WShtKPyNKG0U/FkobSj8jShtFPxZKG0o/I0obRT8USB9IPydFHkU/FEgfSD8nRR5FPxJHIkg/Pw5FPxBHIkg/Pw5FPw5HPz88RT8ORz8/PEU/C0g/Pz5FPwtIPz8+RT8JSD8/PwBFPwlIPz8/AEU/B0g/Pz8ART8JSD8/PwBFPwlIPz8/AEU/B0g/Pz8CRT8HSD8/PwJFPwVHPz8/A0c/BUc/Pz8DRz8DRz8/PwJIPwVHPz8/Akg/BUU/Pz8CSD8HRT8/PwJIPwRIPz86Tj8GSD8/Ok4/BEg/PyhgPwZIPz8oYD8GSD8/KGA/BkYmQT8af0I/C0YmQT8af0I/CUgkf39WPxRIJH9/Vj8SSCZ/f0EMRT8USCZ/f0EMRT8URS1/QIFMgUaQRBtFPxRFLX9AgUyBRpBEG0U/Ekc/JUaSRpBGGUU/Ekc/JUaSRpBGGUU/EkU/J0aVQ5BGGUU/EkU/J0aVQ5BGGUU/EkU/J0aVQ5BGGUU/EEc/J0aVQ5BGG0M/EEc/J0aVQ5BGG0M/DUg/KUaVRY5GG0M/DUg/KUaVRY5GG0M/DUY/K0aVRY5GG0U/C0Y/K0aVRY5GG0U/CUg/LkWTRY5GG0U/CUg/LkWTRY5GG0U/CUY/MEWTRY5GG0U/CUY/MEWTRY5GG0U/B0g/MEWoRhtFPwdIPzBFqEYbRT8HSD8wRahGG0U/B0Y/NEWmRhtFPwdGPzRFpkYbRT8FSD80RaZGG0U/BUg/NEWmRhtFPwVFPzlFokYdRT8FRT85RaJGHUU/A0c/OUidSB1FPwNHPzlInUgdRT8DRT89SJtFIEU/A0U/PUibRSBFPwFHPz9Il0cgRT8BRz8/SJdHIEU/AUc/P0iXRyBFPwFFPz8DSJBKIkU/AUU/PwNIkEoiRT8BRT8/Bl8mQz8BRT8/Bl8mQz5GPz8KWSpGO0Y/PwpZKkY7Rj8/DlAvRjtGPz8OUC9GOUY/Pz8RRjlGPz8/EUY5Rj8/PxFGOUY/Pz8RRjlGPz8/EUY3Sj8/Pw9GN0o/Pz8PRjdKPz8/D0Y3Sj8/Pw9GN0w/Pz8NRjdMPz8/DUY1RQJFPz8/DUY1RQJFPz8/DUY1RQRFPz8/C0Y1RQRFPz8/C0YzRQZFPz8/C0YzRQZFPz8/C0YzRQZFPz8/C0YzRQZHPz8/CUYzRQZHPz8/CUYzRQhFPz8/CUYzRQhFPz8/CUYxRQpFPz8/B0gxRQpFPz8/B0gxRQxGPz8/BEovRQxGPz8/BEovRQxGPz8/AkwvRQxGPz8/AkwsRhBGPz8/AEwsRhBGPz8/AEwsRhBGPz8/AEwsRhBGPz8+TixGEEY/Pz5OLEYQSD8/PEUBRixGEEg/PzxFAUYqRhRGPz85SAFGKkYURj8/OUgBRipGFEg/PzdGA0YqRhRIPz83RgNGKkYXRT8/NUgDRipGF0U/PzVIA0YqRhdFPz81SANGKkQZRT8/NUYFRipEGUU/PzVGBUYoRhtFPz8zRgVGKEYbRT8/M0YFRihGG0U/PzFGB0YoRhtFPz8xRgdGKEYdRT8/L0YHRihGHUU/Py9GB0YoRh1FPz8tRQxEKEYdRT8/LUUMRCZFIkY/PypFDEYkRSJGPz8qRQxGJEUiRj8/KkUMRiRFIkY/PyhFDkYkRSJGPz8oRQ5GJEUkRj8/JkUORiRFJEY/PyZFDkYkRSRGPz8kRRBGJEUkRj8/JEUQRiRFJkY/PyJFEEYkRSZGPz8iRRBGIkUoRj8/H0gQRiJFKEY/Px9IEEYiRStFPz8dRhJGIkUrRT8/HUYSRiJFK0U/Px1GEkYiRStFPz8bSBJGIkUrRT8/G0gSRiJFLUU/PxlGFEYiRS1FPz8ZRhRGIkUtRT8/F0gURiJFLUU/PxdIFEYiQzFFPz8VRhZGIkMxRT8/FUYWRiBFMUU/PxVGFkYgRTFFPz8VRhZGIEUzRj8/EEUZRiBFM0Y/PxBFGUYgRTNGPz8QRRlGIEUzSD8/DkUcQyBFM0g/Pw5FHEMgRTVGPz8MRR5DIEU1Rj8/DEUeQyBFNUg/PwpFHkUeRTVIPz8KRR5FHkU3Rj8/CEUgRR5FN0Y/PwhFIEUbRjlIPz8GRSBFG0Y5SD8/BkUgRRtGPEU/PwNIIEUbRjxFPz8DSCBFG0Y8RT8/A0ggRRtGPEc/PwFGIkUbRjxHPz8BRiJFG0Y+RT8/SCJFG0Y+RT8/SCJFG0Y/AEU/PUYkRRtGPwBFPz1GJEUbRj8ASD86RiRFG0Y/AEg/OkYkRRtGPwJGPzhGJkUbRj8CRj84RiZFGUY/BEg/NkYmRRlGPwRIPzZGJkUZRj8ESD82RiZFGUY/BkY/NEUpRRlGPwZGPzRFKUUZRj8GSD8yRSlFGUY/Bkg/MkUpRRlGPwhGPzBHKUUZRj8IRj8wRylFGUY/C0U/LkUrRRlGPwtFPy5FK0UZRj8LRz8sRStFGUY/C0c/LEUrRRlGPw1FPypFLUUZRj8NRT8qRS1FGUY/DUU/KkUtRRlGPw1HPyhFL0MZRj8NRz8oRS9DF0Y/EUU/JUYxQxdGPxFFPyVGMUMXRj8TRj8iRjFDF0Y/E0Y/IkYxQxdGPxNIPx5IMUMXRj8TSD8eSDFDF0Y/FUY/HkYzRRVGPxVGPx5GM0UVRj8VSD8cRjNFFUY/FUg/HEYzRRVGPxVIPxxGM0UVRj8XRj8aRjVFFUY/F0Y/GkY1RRVGPxdGPxpGNUUVRj8XRj8aRjVFFUY/HEE/GEU4RRVGPxxBPxhFOEUVRj8/N0U4RRVGPz83RThFE0U/PzpDOkUTRT8/OkM6RRNFPz8/OUUTRT8/PzlFE0U/Pz85RRNFPz8/OUUTRT8/PzlFE0U/Pz85RRNFPz8/OUUTRT8/PzlFE0U/Pz85RRNFPz8/OUUTRT8/PzlFE0U/Pz85RRNFPz8/OUUTRT8/PzlFE0U/Pz85RRNFPz8/OUURRz8/PzlFEUc/Pz85RRFFPz8/O0URRT8/PztFEUU/Pz87RRFFPz8/O0URRT8/PztFEUU/Pz87RRFFPz8/O0URRT8/PztFEUU/Pz87RRFFPz8/O0URRT8/PztFEUU/Pz87RRFFPz8/O0URRT8/PztFEUU/Pz87RQ5IPz8/O0UOSD8/PztFDkY/Pz89QxBGPz8/PUMQRj8/Pz1DEEY/Pz89QxA="},{"id":26,"w":236,"h":295,"x0":115,"y0":151,"ring":"#E879F9","acc1":"#f546b4","acc2":"#5ac86e","title":"Blumen fuer dich","rle":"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PwVIPEk/E0E/BUg8ST8TQT8FSDxJPxNBPwVIPEk/E0E/BUg8Rz8VQT8FSDxHPxVBPwVIOkk/FUM/A0o4ST8VQz8DSjhJPxVDPwNKOEk/FUM/A0o4ST8VQz8FSDhJPxVDPwVIOEk/FUM/BUg4ST8VQz8FSDhJPxVDPwVIOEk/FUM/BUo2ST8VQz8FSjZJPxVDPwVKNkk/FUM/BUo2ST8VQz8HSDZJPxVDPwdINkk/FUM/B0g2ST8VQz8HSDZJPxVDPwdINkk/FUM/B0g2ST8XQT8HSDZJPxdBPwdINkk/F0E/B0g2ST8/IUo0ST8/IUo0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0g0ST8/I0oyST8/I0oyST8/I0oyST8/I0oyST8/I0oyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUgyST8/JUowST8/JUowST8/JUowST8/JUowST8/JUowST8/JUowST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkwST8/JkkyRz8/JkkyRz8/Jkk/Pz8hST8/PyFJPz8/IUkw"},{"id":27,"w":285,"h":295,"x0":90,"y0":151,"ring":"#73E6D7","acc1":"#000000","acc2":"#000000","title":"Umarmung","rle":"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JEQHTBVHAUcbRD8/DEwfRARKGEYERxtEPz8MTB9EBEoYRgRHGEc/CEECQT8BSR1RG0YERxhHPwhBAkE/AUkdURtGBEcYRz8IQQJBPwFJHVEbRgRHGEc/CEk/AUsYTB1HBkcYRz8IST8BSxhMHUcGRxhHPwhJPwFLGEwdRwZHGEQ/C0s/BEsOTCBGCUcYRD8LSz8ESw5MIEYJRxZGPwtRPwNLBE4gRwtHFkY/C1E/A0sETiBHC0cWRj8LUT8DSwROIEcLRxZGPwhUPwhYIEYORxZGPwhUPwhYIEYORxZEPw1RPwpWHUcQRxZEPw1RPwpWHUcQRxZEPw1RPwpWHUcQRxZEPxJTPGQRSRNHFkQ/ElM8ZBFJE0cWRD8ZWSVVCWgVRBlEPxlZJVUJaBVEGUQ/GVklVQloFUQWRz8hf0YQRwFZGkQWRz8hf0YQRwFZGkQWRz8rdBhHNkQWRz8rdBhHNkQWRz8rdBhHNkQWRD8/PEc2RBZEPz88RzZEFkQ/PzxHNkQWRD8/PEc2RBZEPz88RzZEFkQ/PzxHNkQWRD8/PEc2RBRGPz88RDlEFEY/PzxEOUQURj8/PEQ5RBRGPz88RDlEFEY/PzxEOUQURD8/PkQ5RBREPz8+RDlEFEQ/Pz5EOUQURD8/PkQ5RBREPz8+RDlEFEQ/Pz5EOUQURD8/PkQ5RBREPz8+RDlEEUc/Pz5EOUQRRz8/PkQ5RBFHPz8+RDlEEUc/Pz5EOUQRRz8/PkQ5RBFHPz8+RDlHDkc/Pz5EOUcORz8/PkQ5Rw5HPz8+RDlHDkc/Pz5EOUcORD8/PwFEOUcORD8/PwFEOUcORD8/PwFEOUcORD8/PwFEOUcORD8/PwFEOUcORD8/PwFHNkcORD8/PwFHNkcORD8/PwFHNkcORD8/PwFHNkcORD8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRj8/PwFHNkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcMRD8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRz8/PwZENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlENkcJRD8/PwlGN0QJRD8/PwlGN0QGRz8/Pz8URz8/Pz8URz8/Pz8XRD8/Pz8XRD8/Pz8U"}]};

const RING_COLORS = ["#F582B9","#78C3F5","#FAC35A","#B491F5","#8CE191","#FA78B9","#FAD25F","#73E6D7","#F5C332","#EF4444"];
const EYE_COLORS  = ["#3CDCFF","#AA6EFF","#5AFF96","#FFAA3C","#FF6EAA"];
const STORAGE_KEY = "deskbuddy_slots_v1";

let bleDev = null, cmdChar = null, stateChar = null;
let buddyState = {
  dev: "deskbuddy", emo: 1, mon: 0, pup: 0,
  xp: 0, lvl: 1, qd: 0, qw: 0, qm: 0, qtot: 0, qstr: 0, qbdg: 0, acc: 0, col: 0, bri: 2, bat: -1
};
const LVL_XP = [0, 20, 60, 110, 170, 240, 320, 410, 510, 620];
const LVL_TITLES = [
  "Neugieriger Funken", "Alltags-Entdecker", "Sonnen-Sammler", "Herzens-Wanderer", "Freude-Schenker",
  "Glücks-Finder", "Licht-Bringer", "Seelen-Freund", "Welten-Lächler", "Buddy-Legende"
];
const Q_BADGES = ["Start", "Woche", "Monat", "5× Licht", "3 Tage", "Herz-Meister"];
const Q_ACCS = [
  { id: 0, name: "Keins", lvl: 1 },
  { id: 1, name: "Krone", lvl: 2 },
  { id: 2, name: "Herzen", lvl: 3 },
  { id: 3, name: "Blume", lvl: 5 },
  { id: 4, name: "Halo", lvl: 7 }
];
const Q_SPEC_COLS = [
  { id: 6, name: "Gold", lvl: 2, bg: "#f5c542" },
  { id: 7, name: "Polarlicht", lvl: 4, bg: "#4be6c8" },
  { id: 8, name: "Regenbogen", lvl: 6, bg: "#f472b6" }
];
let decodedSprites = [];
let curSlot = 0;
let slots = loadLocalSlots();

function loadLocalSlots() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const arr = JSON.parse(raw);
      if (Array.isArray(arr) && arr.length === 6) return arr;
    }
  } catch (e) {}
  return Array.from({ length: 6 }, () => ({ active: false, fig: 6, ring: "#FAD25F", text: "Bin kurz weg!" }));
}

function saveLocalSlots() {
  try { localStorage.setItem(STORAGE_KEY, JSON.stringify(slots)); } catch (e) {}
}

function asciiClean(s, maxLen = 39) {
  return String(s || "")
    .replace(/ä/g,"ae").replace(/ö/g,"oe").replace(/ü/g,"ue")
    .replace(/Ä/g,"Ae").replace(/Ö/g,"Oe").replace(/Ü/g,"Ue").replace(/ß/g,"ss")
    .replace(/[^\x20-\x7E]/g, "").slice(0, maxLen);
}

function showToast(msg) {
  const el = document.getElementById("toast");
  el.textContent = msg;
  el.classList.add("show");
  clearTimeout(showToast._t);
  showToast._t = setTimeout(() => el.classList.remove("show"), 2400);
}

function decodeAllSprites() {
  decodedSprites = DOODLE_DATA.sprites.map(sp => {
    const bin = atob(sp.rle);
    const bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
    const pixels = new Uint8Array(sp.w * sp.h);
    let px = 0;
    for (let i = 0; i < bytes.length && px < pixels.length; i++) {
      const b = bytes[i];
      const ci = (b >> 6) & 3;
      const run = (b & 63) + 1;
      for (let r = 0; r < run && px < pixels.length; r++) pixels[px++] = ci;
    }
    const off = document.createElement("canvas");
    off.width = sp.w;
    off.height = sp.h;
    const octx = off.getContext("2d");
    const img = octx.createImageData(sp.w, sp.h);
    const pal = [[0,0,0,0], hexRgb( "#0f0f12", 255), hexRgb(sp.acc1, 255), hexRgb(sp.acc2, 255)];
    for (let i = 0; i < pixels.length; i++) {
      const c = pal[pixels[i]];
      const o = i * 4;
      img.data[o] = c[0]; img.data[o+1] = c[1]; img.data[o+2] = c[2]; img.data[o+3] = c[3];
    }
    octx.putImageData(img, 0, 0);
    return { ...sp, canvas: off };
  });
}

function hexRgb(hex, a) {
  const v = parseInt(hex.replace("#",""), 16) || 0;
  return [(v >> 16) & 255, (v >> 8) & 255, v & 255, a];
}

function renderBadgeCanvas(ctx, fig, ring, text, footer) {
  const CX = 233, CY = 233;
  ctx.clearRect(0, 0, 466, 466);
  ctx.save();
  ctx.beginPath();
  ctx.arc(CX, CY, 231, 0, Math.PI * 2);
  ctx.clip();

  ctx.fillStyle = "#ffffff";
  ctx.fillRect(0, 0, 466, 466);

  const sp = decodedSprites[fig] || decodedSprites[0];
  ctx.drawImage(sp.canvas, sp.x0, sp.y0);

  const clean = asciiClean(text) || sp.title;
  ctx.fillStyle = "#111318";
  ctx.textAlign = "center";
  ctx.textBaseline = "middle";
  if (fig === 6) {
    // Center wrapped text inside the sign
    const words = clean.split(/\s+/);
    const lines = [];
    let cur = "";
    for (const w of words) {
      if (cur && (cur.length + 1 + w.length > 13)) { lines.push(cur); cur = w; }
      else cur = cur ? cur + " " + w : w;
    }
    if (cur) lines.push(cur);
    const shown = lines.slice(0, 3);
    const fs = shown.length <= 2 ? 25 : 19;
    ctx.font = `900 ${fs}px system-ui,sans-serif`;
    const lh = fs + 5;
    const y0 = DOODLE_DATA.signCy - ((shown.length - 1) * lh) / 2;
    shown.forEach((ln, i) => ctx.fillText(ln, DOODLE_DATA.signCx, y0 + i * lh, DOODLE_DATA.signW));
  } else {
    // Arched header along top rim
    const n = clean.length;
    const fs = n <= 6 ? 34 : (n <= 15 ? 27 : 21);
    ctx.font = `900 ${fs}px system-ui,sans-serif`;
    const rx = 198, ry = 170;
    const maxAngle = Math.min(0.68, n * 0.045);
    for (let i = 0; i < n; i++) {
      const a = n > 1 ? ((i / (n - 1)) * 2 - 1) * maxAngle : 0;
      const x = CX + rx * Math.sin(a);
      const y = CY - ry * Math.cos(a);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a * 0.8);
      ctx.fillText(clean[i], 0, 0);
      ctx.restore();
    }
  }

  // Ring border matching DeskBuddy firmware
  ctx.beginPath();
  ctx.arc(CX, CY, 224, 0, Math.PI * 2);
  ctx.lineWidth = 15;
  ctx.strokeStyle = ring;
  ctx.stroke();

  if (footer) {
    ctx.fillStyle = "rgba(255,255,255,0.9)";
    ctx.beginPath();
    ctx.roundRect(CX - 54, 416, 108, 18, 9);
    ctx.fill();
    ctx.fillStyle = "#5f6976";
    ctx.font = "700 12px system-ui,sans-serif";
    ctx.fillText(footer, CX, 425);
  }
  ctx.restore();
}

function renderPreview() {
  const s = slots[curSlot];
  const ctx = document.getElementById("previewCanvas").getContext("2d");
  const txt = document.getElementById("moodText").value || s.text;
  renderBadgeCanvas(ctx, s.fig, s.ring, txt, `Slot ${curSlot + 1}${s.active ? " *" : ""}`);
}

function buildUI() {
  // Slots 1..6
  const slotRow = document.getElementById("slotRow");
  slotRow.innerHTML = slots.map((s, i) => `
    <button class="slotBtn ${i === curSlot ? "active" : ""}" onclick="selectSlot(${i})">
      Slot ${i + 1}${s.active ? " *" : ""}
      <small>${s.active ? escapeHtml(s.text) : "Leer"}</small>
    </button>
  `).join("");

  // Figure thumbnails
  const figGrid = document.getElementById("figGrid");
  figGrid.innerHTML = "";
  decodedSprites.forEach((sp, i) => {
    const btn = document.createElement("button");
    btn.className = `figBtn ${slots[curSlot].fig === i ? "active" : ""}`;
    btn.onclick = () => {
      slots[curSlot].fig = i;
      if (!slots[curSlot].active && !document.getElementById("moodText").dataset.edited) {
        slots[curSlot].text = sp.title;
        slots[curSlot].ring = sp.ring;
        document.getElementById("moodText").value = sp.title;
      }
      buildUI();
      renderPreview();
    };
    const cv = document.createElement("canvas");
    cv.width = 112; cv.height = 112;
    const c = cv.getContext("2d");
    const scale = Math.min(96 / sp.w, 96 / sp.h);
    const dw = sp.w * scale, dh = sp.h * scale;
    c.drawImage(sp.canvas, (112 - dw) / 2, (112 - dh) / 2, dw, dh);
    const lbl = document.createElement("span");
    lbl.textContent = sp.title;
    btn.appendChild(cv);
    btn.appendChild(lbl);
    figGrid.appendChild(btn);
  });

  // Ring color swatches
  const swEl = document.getElementById("ringSwatches");
  swEl.innerHTML = RING_COLORS.map(c =>
    `<button class="sw ${slots[curSlot].ring.toUpperCase() === c ? "active" : ""}" style="background:${c}" onclick="pickRing('${c}')"></button>`
  ).join("") + `<input type="color" value="${slots[curSlot].ring}" oninput="pickRing(this.value)">`;

  // Sync text input
  const inp = document.getElementById("moodText");
  if (document.activeElement !== inp) inp.value = slots[curSlot].text;

  // Presets list
  const pg = document.getElementById("presetGrid");
  if (!pg.children.length) {
    decodedSprites.forEach((sp, i) => {
      const btn = document.createElement("button");
      btn.className = "presetBtn";
      btn.onclick = () => sendCmd(`mood=${i}`);
      const cv = document.createElement("canvas");
      cv.width = 68; cv.height = 68;
      const c = cv.getContext("2d");
      const scale = Math.min(54 / sp.w, 54 / sp.h);
      c.drawImage(sp.canvas, (68 - sp.w * scale)/2, (68 - sp.h * scale)/2, sp.w * scale, sp.h * scale);
      c.strokeStyle = sp.ring; c.lineWidth = 4;
      c.beginPath(); c.arc(34, 34, 31, 0, Math.PI*2); c.stroke();
      const span = document.createElement("span");
      span.textContent = sp.title;
      btn.appendChild(cv);
      btn.appendChild(span);
      pg.appendChild(btn);
    });
  }

  // Eye colors
  const ew = document.getElementById("eyeSwatches");
  if (!ew.children.length) {
    ew.innerHTML = EYE_COLORS.map((c, i) =>
      `<button class="sw" style="background:${c}" onclick="sendCmd('col=${i}')"></button>`
    ).join("") + `<input type="color" value="#33ccff" onchange="sendCmd('color='+this.value)">`;
  }

  // Morning hour selector (05:00..11:00 Uhr vormittags)
  const hs = document.getElementById("qHourSel");
  if (!hs.children.length) {
    for (let h = 5; h <= 11; h++) {
      const opt = document.createElement("option");
      opt.value = h;
      opt.textContent = `${String(h).padStart(2, "0")}:00 Uhr`;
      if (h === 6) opt.selected = true;
      hs.appendChild(opt);
    }
  }
}

function saveQHour() {
  const h = parseInt(document.getElementById("qHourSel").value, 10) || 6;
  sendCmd(`qhour=${h}`, `Vormittags-Start ${String(h).padStart(2, "0")}:00 gespeichert!`);
}

function escapeHtml(s) {
  return String(s).replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;");
}

function selectSlot(i) {
  curSlot = i;
  delete document.getElementById("moodText").dataset.edited;
  buildUI();
  renderPreview();
}

function pickRing(hex) {
  slots[curSlot].ring = hex.toUpperCase();
  buildUI();
  renderPreview();
}

function onTextEdit() {
  const inp = document.getElementById("moodText");
  inp.dataset.edited = "1";
  slots[curSlot].text = inp.value;
  renderPreview();
}

async function saveSlotToBuddy() {
  const s = slots[curSlot];
  const cleanTxt = asciiClean(document.getElementById("moodText").value || s.text || decodedSprites[s.fig].title);
  s.text = cleanTxt;
  s.active = true;
  saveLocalSlots();
  buildUI();
  renderPreview();
  const cmd = `slot=${curSlot}|${s.fig}|${s.ring}|${cleanTxt}`;
  await sendCmd(cmd, `Slot ${curSlot + 1} gespeichert!`);
}

async function deleteSlotOnBuddy() {
  slots[curSlot].active = false;
  saveLocalSlots();
  buildUI();
  renderPreview();
  await sendCmd(`slot=${curSlot}|`, `Slot ${curSlot + 1} gelöscht`);
}

async function toggleConnect() {
  if (bleDev && bleDev.gatt.connected) {
    bleDev.gatt.disconnect();
    return;
  }
  if (!navigator.bluetooth) {
    showBleWarning("Web Bluetooth ist hier nicht verfügbar. Bitte öffne diese Datei in Chrome/Edge (Android oder Mac) über HTTPS oder localhost.");
    return;
  }
  try {
    bleDev = await navigator.bluetooth.requestDevice({
      filters: [{ namePrefix: "DeskBuddy" }, { namePrefix: "BuddyGo" }, { services: [BLE_SVC_UUID] }],
      optionalServices: [BLE_SVC_UUID]
    });
    bleDev.addEventListener("gattserverdisconnected", onDisconnected);
    const server = await bleDev.gatt.connect();
    const svc = await server.getPrimaryService(BLE_SVC_UUID);
    cmdChar = await svc.getCharacteristic(BLE_CMD_UUID);
    stateChar = await svc.getCharacteristic(BLE_STATE_UUID);
    try {
      await stateChar.startNotifications();
      stateChar.addEventListener("characteristicvaluechanged", e => handleState(e.target.value));
      const v = await stateChar.readValue();
      handleState(v);
    } catch (e) {}
    setConnUI(true);
    updateQuestUI();
    showToast(`Mit ${buddyState.dev === "buddygo" ? "BuddyGo" : "DeskBuddy"} verbunden!`);
  } catch (err) {
    showToast("Verbindung abgebrochen");
  }
}

function onDisconnected() {
  cmdChar = null;
  stateChar = null;
  buddyState.dev = "deskbuddy";
  setConnUI(false);
  updateQuestUI();
}

function setConnUI(on) {
  document.getElementById("btDot").classList.toggle("on", on);
  const devLabel = buddyState.dev === "buddygo" ? "BuddyGo" : "DeskBuddy";
  const batTxt = (on && typeof buddyState.bat === "number" && buddyState.bat >= 0) ? ` • Akku ${buddyState.bat}%` : "";
  document.getElementById("btText").textContent = on ? `Verbunden (${devLabel}${batTxt})` : "Getrennt";
  document.getElementById("btnConn").textContent = on ? "Trennen" : "Mit Buddy verbinden";
}

function handleState(dv) {
  try {
    const txt = new TextDecoder().decode(dv);
    const st = JSON.parse(txt);
    buddyState = { ...buddyState, ...st };
    if (cmdChar) setConnUI(true);
    updateQuestUI();
  } catch (e) {}
}

function updateQuestUI() {
  const isGo = buddyState.dev === "buddygo";
  document.querySelectorAll(".deskOnly").forEach(el => { el.style.display = isGo ? "none" : ""; });
  document.querySelectorAll(".deskOnlyBtn").forEach(el => { el.style.display = isGo ? "none" : ""; });
  const goBan = document.getElementById("buddyGoBanner");
  if (goBan) goBan.style.display = isGo ? "block" : "none";
  [0, 1, 2].forEach(i => {
    const b = document.getElementById("briBtn" + i);
    if (b) b.classList.toggle("active", Number(buddyState.bri) === i);
  });

  const lvl = Math.max(1, Math.min(10, Number(buddyState.lvl || 1)));
  const xp = Math.max(0, Number(buddyState.xp || 0));
  const qd = Number(buddyState.qd || 0) !== 0;
  const qw = Number(buddyState.qw || 0) !== 0;
  const qm = Number(buddyState.qm || 0) !== 0;
  const qtot = Number(buddyState.qtot || 0);
  const qstr = Number(buddyState.qstr || 0);
  const bdg = Number(buddyState.qbdg || 0);
  const acc = Number(buddyState.acc || 0);
  const col = Number(buddyState.col || 0);

  document.getElementById("qLvlPill").textContent = `Lvl ${lvl}`;
  document.getElementById("qTitle").textContent = LVL_TITLES[lvl - 1] || "Entdecker";
  const curBase = LVL_XP[lvl - 1] || 0;
  const nxtBase = lvl < 10 ? LVL_XP[lvl] : LVL_XP[9];
  const pct = lvl >= 10 ? 100 : Math.max(4, Math.min(100, Math.round(((xp - curBase) / Math.max(1, nxtBase - curBase)) * 100)));
  document.getElementById("qXpText").textContent = lvl >= 10 ? `${xp} XP (Max)` : `${xp} / ${nxtBase} XP`;
  document.getElementById("qXpFill").style.width = `${pct}%`;
  document.getElementById("qStats").textContent = `Erledigt: ${qtot} | Aktive Tage: ${qstr} (kein Druck, verfällt nie)`;

  const setQBtn = (id, skipId, label, done) => {
    const btn = document.getElementById(id);
    if (btn) {
      btn.textContent = `${label} — ${done ? "Geschafft!" : "Offen"}`;
      btn.className = done ? "ghost" : "ok";
      btn.disabled = done;
    }
    const sb = document.getElementById(skipId);
    if (sb) sb.disabled = done;
  };
  setQBtn("btnQDaily", "btnSDaily", "Täglich (+20 XP)", qd);
  setQBtn("btnQWeekly", "btnSWeekly", "Wöchentlich (+50 XP)", qw);
  setQBtn("btnQMonthly", "btnSMonthly", "Monatlich (+100 XP)", qm);

  document.getElementById("qBadgeGrid").innerHTML = Q_BADGES.map((n, i) => {
    const on = (bdg & (1 << i)) !== 0;
    return `<div class="badgePill ${on ? "on" : ""}">${on ? "★ " : "🔒 "}${n}</div>`;
  }).join("");

  document.getElementById("qAccBtns").innerHTML = Q_ACCS.map(a => {
    const unl = lvl >= a.lvl;
    const act = acc === a.id;
    const lbl = unl ? a.name : `🔒 ${a.name} (Lvl ${a.lvl})`;
    return `<button class="ghost ${act ? "active" : ""}" ${unl ? "" : "disabled"} onclick="sendCmd('acc=${a.id}','Extra: ${a.name}')">${lbl}</button>`;
  }).join("");

  document.getElementById("qSpecCols").innerHTML = Q_SPEC_COLS.map(c => {
    const unl = lvl >= c.lvl;
    const act = col === c.id;
    const lbl = unl ? c.name : `🔒 ${c.name} (Lvl ${c.lvl})`;
    return `<button class="ghost ${act ? "active" : ""}" ${unl ? "" : "disabled"} onclick="sendCmd('col=${c.id}','Farbe: ${c.name}')">${lbl}</button>`;
  }).join("");
}

async function sendCmd(cmd, okMsg) {
  if (!cmdChar) {
    showToast("Bitte erst DeskBuddy per Bluetooth verbinden");
    return false;
  }
  try {
    const data = new TextEncoder().encode(cmd);
    if (cmdChar.writeValueWithResponse) await cmdChar.writeValueWithResponse(data);
    else await cmdChar.writeValue(data);
    if (okMsg !== "") showToast(okMsg || "Gesendet");
    return true;
  } catch (e) {
    showToast("Fehler beim Senden");
    return false;
  }
}

function toggleOpt(key) {
  const next = buddyState[key] ? 0 : 1;
  buddyState[key] = next;
  sendCmd(`${key}=${next}`);
}

function syncTime() {
  const d = new Date();
  const pad = n => String(n).padStart(2, "0");
  const str = `${d.getFullYear()}-${pad(d.getMonth()+1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
  return sendCmd(`time=${str}`, "Uhrzeit gesendet!");
}

// Einmalig fuer GitHub Pages / eigene Nutzer hier eintragen (OAuth 2.0 Web-Client-ID):
const DEFAULT_GOOGLE_CLIENT_ID = "1086314815063-9vp5k25d7b1nbeuug9571ej6fker9ubo.apps.googleusercontent.com";
const GCAL_CID_KEY   = "deskbuddy_gcal_cid_v1";
const GCAL_TOK_KEY   = "deskbuddy_gcal_tok_v1";
const GCAL_SCOPE     = "https://www.googleapis.com/auth/calendar.readonly";
const GCAL_URL_KEY   = "deskbuddy_gcal_url_v1";
const sleep = ms => new Promise(r => setTimeout(r, ms));
let gcalTimer = null;
let gcalToken = "", gcalTokenExp = 0;
let gcalTokenClient = null, gcalTokenClientCid = "", gcalPendingQuiet = false;

function getGoogleClientId() {
  const def = DEFAULT_GOOGLE_CLIENT_ID.trim();
  if (def) return def;
  const el = document.getElementById("gcalClientId");
  if (el && el.value.trim()) return el.value.trim();
  try { return (localStorage.getItem(GCAL_CID_KEY) || "").trim(); } catch (e) { return ""; }
}

function saveGcalClientId() {
  try {
    const el = document.getElementById("gcalClientId");
    if (el) localStorage.setItem(GCAL_CID_KEY, el.value.trim());
  } catch (e) {}
  gcalTokenClient = null;
  gcalTokenClientCid = "";
}

function saveGcalUrl() {
  try { localStorage.setItem(GCAL_URL_KEY, document.getElementById("gcalUrl").value.trim()); } catch (e) {}
}

function hasValidGcalToken() {
  return Boolean(gcalToken && Date.now() < gcalTokenExp);
}

function setGcalToken(token, expiresInSec) {
  gcalToken = String(token || "");
  const ttl = Math.max(60, Number(expiresInSec || 3500)) * 1000 - 30000;
  gcalTokenExp = Date.now() + ttl;
  try {
    sessionStorage.setItem(GCAL_TOK_KEY, JSON.stringify({ token: gcalToken, exp: gcalTokenExp }));
  } catch (e) {}
  updateGcalUI();
}

function clearGcalToken() {
  gcalToken = "";
  gcalTokenExp = 0;
  try { sessionStorage.removeItem(GCAL_TOK_KEY); } catch (e) {}
  updateGcalUI();
}

function updateGcalUI() {
  const ok = hasValidGcalToken();
  const dot = document.getElementById("gcalDot");
  const st = document.getElementById("gcalStatus");
  const bConn = document.getElementById("btnGcalConn");
  const bSync = document.getElementById("btnGcalSync");
  const bDisc = document.getElementById("btnGcalDisc");
  const warn = document.getElementById("gcalWarn");

  if (dot) dot.classList.toggle("on", ok);
  if (st) st.textContent = ok ? "Verbunden" : "Nicht verbunden";
  if (bConn) bConn.style.display = ok ? "none" : "";
  if (bSync) bSync.style.display = ok ? "block" : "none";
  if (bDisc) bDisc.style.display = ok ? "block" : "none";

  if (warn) {
    if (window.location.protocol === "file:") {
      warn.textContent = "Hinweis: Google-Login benötigt HTTPS (z. B. GitHub Pages) oder http://localhost (nicht file://). Alternativ kannst du unten eine .ics-Datei laden.";
      warn.style.display = "block";
    } else {
      warn.style.display = "none";
    }
  }
}

function loadGcalConfig() {
  try {
    const u = localStorage.getItem(GCAL_URL_KEY) || "";
    const urlEl = document.getElementById("gcalUrl");
    if (urlEl) urlEl.value = u;

    const cidEl = document.getElementById("gcalClientId");
    const wrap = document.getElementById("gcalCidWrap");
    if (DEFAULT_GOOGLE_CLIENT_ID.trim()) {
      if (wrap) wrap.style.display = "none";
    } else if (cidEl) {
      cidEl.value = localStorage.getItem(GCAL_CID_KEY) || "";
    }

    const rawTok = sessionStorage.getItem(GCAL_TOK_KEY);
    if (rawTok) {
      const obj = JSON.parse(rawTok);
      if (obj && obj.token && obj.exp && Date.now() < obj.exp) {
        gcalToken = obj.token;
        gcalTokenExp = obj.exp;
      } else {
        sessionStorage.removeItem(GCAL_TOK_KEY);
      }
    }
  } catch (e) {}
  updateGcalUI();
}

function ensureTokenClient(cid) {
  if (gcalTokenClient && gcalTokenClientCid === cid) return gcalTokenClient;
  gcalTokenClientCid = cid;
  gcalTokenClient = google.accounts.oauth2.initTokenClient({
    client_id: cid,
    scope: GCAL_SCOPE,
    callback: async (resp) => {
      const quiet = gcalPendingQuiet;
      gcalPendingQuiet = false;
      if (!resp || resp.error) {
        if (!quiet) showToast(resp && resp.error === "access_denied" ? "Google-Anmeldung abgebrochen" : "Google-Anmeldung fehlgeschlagen");
        return;
      }
      setGcalToken(resp.access_token, resp.expires_in || 3500);
      await fetchGoogleApiEvents(quiet);
    }
  });
  return gcalTokenClient;
}

function connectGoogleCalendar(quiet = false) {
  if (window.location.protocol === "file:") {
    updateGcalUI();
    if (!quiet) showToast("Bitte über HTTPS oder localhost öffnen");
    return;
  }
  const cid = getGoogleClientId();
  if (!cid) {
    if (!quiet) {
      const det = document.getElementById("gcalSetupDetails");
      const inp = document.getElementById("gcalClientId");
      if (det) det.open = true;
      if (inp) inp.focus();
      showToast("Bitte zuerst deine Google OAuth Client-ID eintragen");
    }
    return;
  }
  if (!window.google || !google.accounts || !google.accounts.oauth2) {
    if (!quiet) showToast("Google-Login nicht geladen (Internet prüfen)");
    return;
  }
  gcalPendingQuiet = quiet;
  const tc = ensureTokenClient(cid);
  tc.requestAccessToken({ prompt: hasValidGcalToken() ? "" : (quiet ? "" : "consent") });
}

function disconnectGoogleCalendar() {
  const tok = gcalToken;
  clearGcalToken();
  if (tok && window.google && google.accounts && google.accounts.oauth2 && google.accounts.oauth2.revoke) {
    try { google.accounts.oauth2.revoke(tok, () => {}); } catch (e) {}
  }
  showToast("Google Kalender getrennt");
}

function updateEvListUI(dateLabel, events) {
  const box = document.getElementById("evPreview");
  if (!events || !events.length) {
    box.innerHTML = `<div class="sub">Keine anstehenden Termine gefunden.</div>`;
    return;
  }
  const hdr = `<div class="sub" style="margin-top:2px;color:#c8d4e6"><b>${escapeHtml(dateLabel || "Termine")}</b> (${events.length})</div>`;
  const rows = events.map(ev =>
    `<div class="evItem"><span class="evTime">${escapeHtml(ev.time || "")}</span><span>${escapeHtml(ev.title || "Termin")}</span></div>`
  ).join("");
  box.innerHTML = hdr + rows;
}

async function sendDayEventsToBuddy(dateLabel, events, quiet) {
  if (!cmdChar) {
    if (!quiet) showToast("Bitte erst DeskBuddy per Bluetooth verbinden");
    return false;
  }
  const d = new Date();
  const pad = n => String(n).padStart(2, "0");
  const tStr = `${d.getFullYear()}-${pad(d.getMonth()+1)}-${pad(d.getDate())} ${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
  const cmds = [`time=${tStr}`, "evclear=1"];
  if (dateLabel) cmds.push(`evdate=${asciiClean(dateLabel, 17)}`);
  const list = (events || []).slice(0, 6);
  list.forEach((ev, idx) => {
    const tm = asciiClean(ev.time || "", 11);
    const ep = Math.max(0, parseInt(ev.epoch || 0, 10) || 0);
    const tt = asciiClean(ev.title || "Termin", 35);
    cmds.push(`ev=${idx}|${tm}|${ep}|${tt}`);
  });
  for (const c of cmds) {
    const ok = await sendCmd(c, "");
    if (!ok) return false;
    await sleep(90);
  }
  if (!quiet) showToast(list.length ? `${list.length} Termin(e) gesendet!` : "Keine anstehenden Termine");
  return true;
}

async function fetchGoogleApiEvents(quiet) {
  if (!hasValidGcalToken()) {
    connectGoogleCalendar(quiet);
    return;
  }
  try {
    const now = Date.now();
    const tMin = new Date(now - 24 * 3600 * 1000).toISOString();
    const tMax = new Date(now + 30 * 24 * 3600 * 1000).toISOString();
    const apiUrl = `https://www.googleapis.com/calendar/v3/calendars/primary/events?singleEvents=true&orderBy=startTime&timeMin=${encodeURIComponent(tMin)}&timeMax=${encodeURIComponent(tMax)}&maxResults=60`;
    const resp = await fetch(apiUrl, { headers: { Authorization: `Bearer ${gcalToken}` } });
    if (resp.status === 401) {
      clearGcalToken();
      if (!quiet) connectGoogleCalendar(false);
      return;
    }
    if (!resp.ok) throw new Error("HTTP " + resp.status);
    const data = await resp.json();
    const raw = Array.isArray(data.items) ? data.items : [];
    const pad = n => String(n).padStart(2, "0");
    const dayKeyOf = dt => `${dt.getFullYear()}-${pad(dt.getMonth()+1)}-${pad(dt.getDate())}`;
    const todayKey = dayKeyOf(new Date(now));
    const tomKey = dayKeyOf(new Date(now + 86400000));
    const items = [];

    for (const ev of raw) {
      if (!ev || ev.status === "cancelled") continue;
      if (Array.isArray(ev.attendees) && ev.attendees.some(a => a && a.self && a.responseStatus === "declined")) continue;
      if (ev.start && ev.start.date) {
        const sDate = ev.start.date;
        const eDate = (ev.end && ev.end.date) ? ev.end.date : "";
        if (eDate && eDate <= todayKey) continue;
        if (!eDate && sDate < todayKey) continue;
        const dk = sDate < todayKey ? todayKey : sDate;
        const [yy, mm, dd] = dk.split("-").map(Number);
        const dt = new Date(yy, mm - 1, dd, 0, 0, 0);
        items.push({
          dayKey: dk,
          allDay: true,
          ms: dt.getTime(),
          time: "Ganztags",
          title: String(ev.summary || "Termin").trim(),
          epoch: 0
        });
      } else if (ev.start && ev.start.dateTime) {
        const st = new Date(ev.start.dateTime);
        if (isNaN(st.getTime()) || st.getTime() < now - 900000) continue;
        items.push({
          dayKey: dayKeyOf(st),
          allDay: false,
          ms: st.getTime(),
          time: `${pad(st.getHours())}:${pad(st.getMinutes())}`,
          title: String(ev.summary || "Termin").trim(),
          epoch: Math.floor(st.getTime() / 1000)
        });
      }
    }

    items.sort((a, b) => (a.dayKey !== b.dayKey ? (a.dayKey < b.dayKey ? -1 : 1) : (a.allDay !== b.allDay ? (a.allDay ? -1 : 1) : a.ms - b.ms)));
    let dateLabel = "";
    let picked = [];
    if (items.length) {
      const target = items[0].dayKey;
      if (target === todayKey) dateLabel = "Heute";
      else if (target === tomKey) dateLabel = "Morgen";
      else {
        const wds = ["So","Mo","Di","Mi","Do","Fr","Sa"];
        const d0 = new Date(items[0].ms);
        dateLabel = `${wds[d0.getDay()]} ${pad(d0.getDate())}.${pad(d0.getMonth()+1)}.`;
      }
      picked = items.filter(x => x.dayKey === target).slice(0, 6);
    }
    updateEvListUI(dateLabel, picked);
    await sendDayEventsToBuddy(dateLabel, picked, quiet);
  } catch (err) {
    if (!quiet) showToast("Kalender-Abruf fehlgeschlagen");
  }
}

async function syncAppsScriptCalendar(quiet) {
  const url = document.getElementById("gcalUrl").value.trim();
  if (!url) {
    if (!quiet) showToast("Bitte zuerst die Apps-Script-URL eintragen");
    return;
  }
  saveGcalUrl();
  try {
    const sep = url.includes("?") ? "&" : "?";
    const resp = await fetch(url + sep + "t=" + Date.now());
    if (!resp.ok) throw new Error("HTTP " + resp.status);
    const data = await resp.json();
    const dateLabel = data.dateLabel || "";
    const events = Array.isArray(data.events) ? data.events : [];
    updateEvListUI(dateLabel, events);
    await sendDayEventsToBuddy(dateLabel, events, quiet);
  } catch (err) {
    if (!quiet) showToast("Kalender-Abruf fehlgeschlagen (URL prüfen)");
  }
}

async function syncGoogleCalendar(quiet = false) {
  if (hasValidGcalToken()) {
    await fetchGoogleApiEvents(quiet);
    return;
  }
  const cid = getGoogleClientId();
  if (cid) {
    connectGoogleCalendar(quiet);
    return;
  }
  const url = document.getElementById("gcalUrl").value.trim();
  if (url) {
    await syncAppsScriptCalendar(quiet);
    return;
  }
  if (!quiet) {
    const det = document.getElementById("gcalSetupDetails");
    const inp = document.getElementById("gcalClientId");
    if (det) det.open = true;
    if (inp) inp.focus();
    showToast("Bitte zuerst Google Client-ID eintragen");
  }
}

function toggleGcalAuto() {
  if (gcalTimer) { clearInterval(gcalTimer); gcalTimer = null; }
  if (document.getElementById("gcalAuto").checked) {
    gcalTimer = setInterval(() => {
      const hasUrl = Boolean(document.getElementById("gcalUrl").value.trim());
      if (cmdChar && (hasValidGcalToken() || getGoogleClientId() || hasUrl)) syncGoogleCalendar(true);
    }, 15 * 60 * 1000);
    showToast("Auto-Sync aktiv (alle 15 Min)");
  }
}

function parseIcsDate(val) {
  const m = /^(\d{4})(\d{2})(\d{2})(?:T(\d{2})(\d{2})(\d{2})(Z)?)?/.exec(val.trim());
  if (!m) return null;
  const [, y, mo, d, hh, mi, ss, z] = m;
  if (!hh) {
    return { allDay: true, dt: new Date(+y, +mo - 1, +d, 0, 0, 0) };
  }
  const dt = z ? new Date(Date.UTC(+y, +mo - 1, +d, +hh, +mi, +ss))
               : new Date(+y, +mo - 1, +d, +hh, +mi, +ss);
  return { allDay: false, dt };
}

function importIcsFile(ev) {
  const f = ev.target.files && ev.target.files[0];
  if (!f) return;
  const reader = new FileReader();
  reader.onload = async () => {
    const text = String(reader.result || "").replace(/\r\n[ \t]/g, "").replace(/\r/g, "");
    const blocks = text.split("BEGIN:VEVENT").slice(1);
    const now = Date.now();
    const pad = n => String(n).padStart(2, "0");
    const dayKeyOf = dt => `${dt.getFullYear()}-${pad(dt.getMonth()+1)}-${pad(dt.getDate())}`;
    const todayKey = dayKeyOf(new Date(now));
    const tomKey = dayKeyOf(new Date(now + 86400000));
    const items = [];
    for (const blk of blocks) {
      const sumM = /\nSUMMARY[^:]*:([^\n]+)/.exec(blk);
      const dtM = /\nDTSTART[^:]*:([^\n]+)/.exec(blk);
      if (!sumM || !dtM) continue;
      const p = parseIcsDate(dtM[1]);
      if (!p) continue;
      const dk = dayKeyOf(p.dt);
      if (p.allDay ? (dk < todayKey) : (p.dt.getTime() < now - 900000)) continue;
      items.push({
        dayKey: dk,
        allDay: p.allDay,
        ms: p.dt.getTime(),
        time: p.allDay ? "Ganztags" : `${pad(p.dt.getHours())}:${pad(p.dt.getMinutes())}`,
        title: sumM[1].replace(/\\,/g, ",").replace(/\\n/g, " ").trim(),
        epoch: p.allDay ? 0 : Math.floor(p.dt.getTime() / 1000)
      });
    }
    items.sort((a, b) => (a.dayKey !== b.dayKey ? (a.dayKey < b.dayKey ? -1 : 1) : (a.allDay !== b.allDay ? (a.allDay ? -1 : 1) : a.ms - b.ms)));
    let dateLabel = "";
    let picked = [];
    if (items.length) {
      const target = items[0].dayKey;
      if (target === todayKey) dateLabel = "Heute";
      else if (target === tomKey) dateLabel = "Morgen";
      else {
        const wds = ["So","Mo","Di","Mi","Do","Fr","Sa"];
        const d0 = new Date(items[0].ms);
        dateLabel = `${wds[d0.getDay()]} ${pad(d0.getDate())}.${pad(d0.getMonth()+1)}.`;
      }
      picked = items.filter(x => x.dayKey === target).slice(0, 6);
    }
    updateEvListUI(dateLabel, picked);
    await sendDayEventsToBuddy(dateLabel, picked, false);
  };
  reader.readAsText(f);
}

function copyGcalScript() {
  const code = [
    "function doGet(e) {",
    "  var cal = CalendarApp.getDefaultCalendar();",
    "  var tz = cal.getTimeZone() || Session.getScriptTimeZone() || \"Europe/Berlin\";",
    "  var now = new Date(), nowMs = now.getTime();",
    "  var todayKey = Utilities.formatDate(now, tz, \"yyyy-MM-dd\");",
    "  var tomorrowKey = Utilities.formatDate(new Date(nowMs + 86400000), tz, \"yyyy-MM-dd\");",
    "  var start = new Date(nowMs - 86400000);",
    "  var end = new Date(nowMs + 30 * 86400000);",
    "  var raw = cal.getEvents(start, end);",
    "  var up = [];",
    "  for (var i = 0; i < raw.length; i++) {",
    "    var ev = raw[i];",
    "    if (ev.getMyStatus && ev.getMyStatus() === CalendarApp.GuestStatus.NO) continue;",
    "    var allDay = ev.isAllDayEvent(), st = ev.getStartTime();",
    "    var dk = Utilities.formatDate(st, tz, \"yyyy-MM-dd\");",
    "    if (allDay) {",
    "      var ek = Utilities.formatDate(new Date(ev.getEndTime().getTime() - 1000), tz, \"yyyy-MM-dd\");",
    "      if (ek < todayKey) continue; if (dk < todayKey) dk = todayKey;",
    "    } else if (st.getTime() < nowMs - 900000) continue;",
    "    up.push({dayKey:dk,allDay:allDay,ms:st.getTime(),time:allDay?\"Ganztags\":Utilities.formatDate(st,tz,\"HH:mm\"),title:String(ev.getTitle()||\"Termin\").trim(),epoch:allDay?0:Math.floor(st.getTime()/1000)});",
    "  }",
    "  up.sort(function(a,b){return a.dayKey!==b.dayKey?(a.dayKey<b.dayKey?-1:1):(a.allDay!==b.allDay?(a.allDay?-1:1):a.ms-b.ms);});",
    "  var res = {dateLabel:\"\",events:[]};",
    "  if (up.length) {",
    "    var t = up[0].dayKey;",
    "    res.dateLabel = t===todayKey?\"Heute\":(t===tomorrowKey?\"Morgen\":([\"So\",\"Mo\",\"Di\",\"Mi\",\"Do\",\"Fr\",\"Sa\"][Number(Utilities.formatDate(new Date(up[0].ms),tz,\"u\"))%7]+\" \"+Utilities.formatDate(new Date(up[0].ms),tz,\"dd.MM.\")));",
    "    for (var j = 0; j < up.length && res.events.length < 6; j++) if (up[j].dayKey === t) res.events.push({time:up[j].time,title:up[j].title,epoch:up[j].epoch});",
    "  }",
    "  return ContentService.createTextOutput(JSON.stringify(res)).setMimeType(ContentService.MimeType.JSON);",
    "}"
  ].join("\n");
  if (navigator.clipboard && navigator.clipboard.writeText) {
    navigator.clipboard.writeText(code).then(() => showToast("Google Apps Script kopiert!"));
  } else {
    prompt("Script-Code kopieren:", code);
  }
}

function showBleWarning(msg) {
  const w = document.getElementById("btWarn");
  w.textContent = msg;
  w.style.display = "block";
}

window.addEventListener("DOMContentLoaded", () => {
  decodeAllSprites();
  loadGcalConfig();
  buildUI();
  updateQuestUI();
  renderPreview();
  if (!navigator.bluetooth) {
    showBleWarning("Hinweis: Web Bluetooth benötigt Chrome/Edge unter HTTPS oder localhost (auf manchen Systemen funktioniert file:// nicht direkt — die Live-Vorschau funktioniert aber sofort).");
  }
});
</script>
</body>
</html>

#pragma once
#include <Arduino.h>

// Einstellungsseite der eigenstaendigen Cockpit-Weboberflaeche.
// Nutzt dieselben gesicherten API-Endpunkte wie die Bestands-Firmware.
static const char CONFIG_WEB_PAGE[] PROGMEM = R"CFGPAGE(<!doctype html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="theme-color" content="#f2f2f7" media="(prefers-color-scheme: light)"><meta name="theme-color" content="#0b1424" media="(prefers-color-scheme: dark)"><meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>Smart Caravan Konfiguration</title>
<script src="/i18n.js"></script>
<style>
:root{color-scheme:light;--bg:#edf2ed;--panel:#fbfcf9;--panel2:#f0f5ef;--line:#d9e5da;--txt:#19312b;--muted:#64766d;
--cyan:#176a50;--blue:#3474a0;--green:#176a50;--amber:#a76626;--red:#b74d42}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--txt);font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Arial,sans-serif}
.top{background:#123a32;color:#f5fbf5;padding:16px max(18px,calc((100vw - 1080px)/2)) 0;position:sticky;top:0;z-index:5}
.top h1{margin:0;font-size:18px;letter-spacing:-.04em}
.top a{display:inline-block;color:#d0e4d8;font-size:13px;font-weight:650;text-decoration:none;padding:10px 15px;min-height:43px;border-radius:9px 9px 0 0}.top a.active{background:var(--bg);color:var(--txt)}
.wrap{max-width:1080px;margin:0 auto;padding:22px 18px;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));align-items:start;gap:15px}.card:first-child{grid-column:1/-1}
.card{background:var(--panel);border:1px solid var(--line);border-radius:18px;overflow:hidden}
.card>summary{list-style:none;cursor:pointer;padding:15px 16px;font-size:16px;font-weight:600;display:flex;justify-content:space-between;align-items:center}
.card>summary::-webkit-details-marker{display:none}
.card>summary::after{content:"\25be";color:var(--muted)}
.card[open]>summary::after{content:"\25b4"}
.body{padding:0 16px 16px}
.hint{color:var(--muted);font-size:13px;margin:2px 0 10px}
label.f{display:block;font-size:13px;color:var(--muted);margin:10px 0 4px}
input[type=text],input[type=password],input[type=number],select{width:100%;padding:12px;border-radius:10px;
border:1px solid var(--line);background:#fff;color:var(--txt);font-size:16px}
input[type=range]{width:100%}
.btn{appearance:none;border:1px solid var(--line);border-radius:10px;background:var(--panel2);color:var(--txt);font-size:14px;font-weight:700;padding:12px 14px;cursor:pointer;margin-top:10px}
.btn:active{filter:brightness(.96)}.btn.cyan{background:var(--cyan);color:#fff;border-color:var(--cyan)}.btn.sm{padding:9px 12px;font-size:14px;margin-top:0}
.row{display:flex;gap:10px;flex-wrap:wrap}.row>*{flex:1;min-width:120px}
.msg{font-size:13px;margin-top:8px;min-height:16px}.msg.ok{color:var(--green)}.msg.err{color:var(--red)}
.list{margin-top:8px;display:grid;gap:6px}
.item{display:flex;justify-content:space-between;align-items:center;gap:8px;background:var(--panel2);border:1px solid var(--line);border-radius:8px;padding:8px 10px;font-size:14px}
.item small{color:var(--muted)}
.pill{font-size:12px;padding:2px 8px;border-radius:10px;background:var(--panel2);color:var(--muted)}
.pill.on{background:#dceee2;color:var(--green)}.pill.off{background:#f6e2df;color:var(--red)}
.kv{display:flex;justify-content:space-between;gap:12px;font-size:14px;padding:7px 0;border-bottom:1px solid var(--line)}
.sw{display:flex;align-items:center;gap:10px;font-size:15px;margin-top:12px}
.sw input{width:24px;height:24px}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.mods label{display:flex;align-items:center;gap:8px;font-size:14px;padding:6px 0}
.mods input{width:22px;height:22px}
b.val{color:var(--cyan)}
.hist-tools{display:flex;gap:8px;flex-wrap:wrap;margin:4px 0 12px}.hist-tools .btn{margin:0;flex:1;min-width:90px}.hist-tools .selected{background:var(--cyan);border-color:var(--cyan);color:#fff}
.hist-plot{width:100%;height:210px;display:block;background:#f1f6f1;border:1px solid var(--line);border-radius:12px}.hist-legend{color:var(--muted);font-size:12px;margin-top:8px}
@media(max-width:760px){.wrap{grid-template-columns:1fr}.card:first-child{grid-column:auto}.top{padding-left:18px;padding-right:18px}}
/* neuer Look */
:root{color-scheme:light dark;--bg:#f2f2f7;--panel:#fff;--surface:#fff;--panel2:#f2f2f7;--field:#f2f2f7;--line:rgba(60,60,67,.14);--txt:#1c1c1e;--ink:#1c1c1e;--muted:#6c6c70;--cyan:#007aff;--blue:#007aff;--tint:#007aff;--green:#248a3d;--amber:#c93400;--red:#d70015;--soft:rgba(52,199,89,.16);--on:#34c759;--off:#e5e5ea;--glass:rgba(242,242,247,.78)}
@media(prefers-color-scheme:dark){:root{--bg:#0f1012;--panel:#1c1c1e;--surface:#1c1c1e;--panel2:#2c2c2e;--field:#2c2c2e;--line:rgba(255,255,255,.12);--txt:#f5f5f7;--ink:#f5f5f7;--muted:#9a9aa1;--cyan:#0a84ff;--blue:#0a84ff;--tint:#0a84ff;--green:#30d158;--amber:#ff9f0a;--red:#ff453a;--soft:rgba(48,209,88,.18);--on:#30d158;--off:#39393d;--glass:rgba(28,28,30,.72)}}
input[type=checkbox]{-webkit-appearance:none;appearance:none;width:51px;height:31px;border-radius:16px;background:var(--off);position:relative;flex:none;cursor:pointer;transition:background .2s;margin:0;border:0}
input[type=checkbox]::after{content:"";position:absolute;top:2px;left:2px;width:27px;height:27px;border-radius:50%;background:#fff;box-shadow:0 1px 3px rgba(0,0,0,.3);transition:transform .2s}
input[type=checkbox]:checked{background:var(--on)}input[type=checkbox]:checked::after{transform:translateX(20px)}
input[type=checkbox]:focus-visible,.btn:focus-visible,a:focus-visible{outline:2px solid var(--tint);outline-offset:2px}
.top{background:var(--glass);-webkit-backdrop-filter:blur(16px) saturate(1.4);backdrop-filter:blur(16px) saturate(1.4);color:var(--txt);border-bottom:1px solid var(--line);padding-bottom:10px}
.top h1{font-size:20px;letter-spacing:-.02em;margin-bottom:8px}.top nav{display:flex;gap:6px;flex-wrap:wrap}
.top a{color:var(--muted);min-height:48px;display:inline-flex;align-items:center;padding:0 16px;border-radius:12px;transition:background .15s,transform .15s}
.top a.active{background:var(--tint);color:#fff}.top a:active{transform:scale(.97)}
.card{background:var(--panel);border:1px solid var(--line);border-radius:18px}.card>summary{min-height:52px}
input[type=text],input[type=password],input[type=number],select{background:var(--field);border:1px solid var(--line);border-radius:12px;min-height:48px;color:var(--txt)}
input[type=text]:focus,input[type=password]:focus,input[type=number]:focus,select:focus{outline:2px solid var(--tint);outline-offset:1px}
input[type=range]{accent-color:var(--tint);min-height:32px}
.btn{border-radius:12px;min-height:48px;background:var(--panel2);color:var(--txt);transition:transform .12s,filter .12s}
.btn:active{transform:scale(.97);filter:brightness(.92)}.btn.cyan{background:var(--tint);border-color:var(--tint);color:#fff}.btn.sm{min-height:48px}
.hist-tools .selected{background:var(--tint);border-color:var(--tint);color:#fff}
.item{border-radius:12px;background:var(--panel2)}
.pill.on{background:var(--soft);color:var(--green)}.pill.off{background:rgba(255,69,58,.16);color:var(--red)}
.hist-plot{background:var(--field);border-radius:14px}b.val{color:var(--tint)}
.sw input,.mods input{width:51px;height:31px}.mods label,.sw{min-height:48px}
@media(max-width:520px){.mods.grid2{grid-template-columns:1fr;gap:0}.mods label{justify-content:space-between;flex-direction:row-reverse;border-bottom:1px solid var(--line)}.mods label:last-child{border-bottom:0}}
@media(max-width:430px){.top a,.nav a{padding:0 9px;font-size:12px}.top nav,.nav{gap:2px}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}

/* Look 3: Marine-Palette wie am Display, Handy zuerst */
:root{--bg:#eef2f8;--panel:#fff;--surface:#fff;--panel2:#e8eef7;--field:#f1f5fb;--line:rgba(20,40,80,.10);--txt:#0f1b2e;--ink:#0f1b2e;--muted:#5d6f88;--tint:#0a84ff;--cyan:#0a84ff;--blue:#0a84ff;--green:#1f9d46;--amber:#c76a00;--red:#d92d20;--soft:rgba(31,157,70,.14);--on:#30d158;--off:#d5dce8;--glass:rgba(255,255,255,.86);--r:24px}
@media(prefers-color-scheme:dark){:root{--bg:#0b1424;--panel:#1c2433;--surface:#1c2433;--panel2:#2d3543;--field:#0b1424;--line:rgba(255,255,255,.08);--txt:#f4f7fc;--ink:#f4f7fc;--muted:#9fb0c8;--green:#30d158;--amber:#ff9f0a;--red:#ff453a;--soft:rgba(48,209,88,.16);--off:#3a4558;--glass:rgba(17,26,43,.88)}
body{background:radial-gradient(120% 55% at 50% -8%,#17305a 0,#0b1424 62%) fixed}}
body{background-color:var(--bg);padding-bottom:calc(110px + env(safe-area-inset-bottom))}
.top,header{position:static;background:none;border:0;-webkit-backdrop-filter:none;backdrop-filter:none;max-width:1080px;margin:0 auto;padding:calc(env(safe-area-inset-top) + 20px) 18px 6px}
.top h1{font-size:24px;letter-spacing:-.03em;margin:0 0 4px}
header .head{padding-bottom:6px}header .mark{border-radius:14px;width:40px;height:40px}
.status{background:var(--panel);border:1px solid var(--line);border-radius:999px;padding:6px 12px;font-size:12px}
.top nav,.nav{position:fixed;left:50%;transform:translateX(-50%);bottom:max(14px,env(safe-area-inset-bottom));z-index:20;display:flex;gap:4px;padding:6px;width:min(calc(100vw - 24px),480px);background:var(--glass);-webkit-backdrop-filter:blur(22px) saturate(1.5);backdrop-filter:blur(22px) saturate(1.5);border:1px solid var(--line);border-radius:36px;box-shadow:0 12px 34px rgba(0,0,0,.30)}
.top nav a,.nav a{flex:1;min-width:0;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px;min-height:60px;padding:0 4px;border-radius:30px;font-size:11px;font-weight:650;line-height:1.15;text-align:center;color:var(--muted);border:0}
.top nav a svg,.nav a svg{width:24px;height:24px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
.top nav a.active,.nav a.active{background:var(--tint);color:#fff}
.wrap{gap:12px;padding-top:12px}
.card{border-radius:var(--r);background:var(--panel);border:1px solid var(--line)}
.card>summary{min-height:68px;padding:14px 16px;gap:14px;justify-content:flex-start;font-size:17px;font-weight:650}
.card>summary::after{margin-left:auto;font-size:15px}
.card>summary>span{flex:1;min-width:0}
.ico{display:inline-grid;place-items:center;width:42px;height:42px;border-radius:14px;background:var(--b,rgba(10,132,255,.18));color:var(--c,#0a84ff);flex:none}
.ico svg{width:23px;height:23px;stroke:currentColor;fill:none;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}
.card:first-child{background:linear-gradient(160deg,rgba(10,132,255,.20),var(--panel) 62%)}
.body{padding:0 16px 18px}
.kv{padding:13px 0;font-size:15px}
.pill{padding:5px 12px;border-radius:999px;font-weight:650}
.btn{border-radius:16px;min-height:52px;font-size:15px}.btn.sm{min-height:48px}
.btn.cyan{background:var(--tint);color:#fff;border-color:var(--tint)}
input[type=text],input[type=password],input[type=number],select{border-radius:14px;min-height:52px;background:var(--field)}
.item{border-radius:14px;padding:12px 14px}
.hist-plot{border-radius:18px}
.hero{background:linear-gradient(160deg,#1b3a68,#0f1d36)!important;border:0;border-radius:28px;color:#f4f7fc}
.intro h1{font-size:28px;letter-spacing:-.03em}
.value{letter-spacing:-.03em}
@media(min-width:900px){.top nav,.nav{position:static;transform:none;width:auto;display:inline-flex;margin:10px 0 0;box-shadow:none}.top nav a,.nav a{flex:none;flex-direction:row;min-height:44px;padding:0 18px;gap:8px;font-size:13px}.top nav a svg,.nav a svg{width:20px;height:20px}body{padding-bottom:30px}}
</style></head>
<body>
<div class="top"><h1>Smart Caravan · Web-Konsole</h1><nav aria-label="Bereiche"><a href="/"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 4 3 19h18z"/></svg>Wasserwaage</a><a class="active" href="/konfig"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="3"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M4.9 19.1 7 17M17 7l2.1-2.1"/></svg>Einstellungen &amp; Ger&auml;te</a></nav></div>
<div class="wrap">

<details class="card" open><summary><i class="ico" style="--c:#30d158;--b:rgba(48,209,88,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="m8 12 3 3 5-6"/></svg></i><span>Status</span></summary><div class="body">
  <div class="kv"><span>Sensor-Hub</span><span id="stSensor" class="pill">?</span></div>
  <div class="kv"><span>Externes WLAN</span><span id="stWifi" class="pill">?</span></div>
  <div class="kv"><span>Landstrom (Shelly)</span><span id="stShore" class="pill">?</span></div>
  <div class="kv"><span>Firmware Display / Sensor</span><span id="stFw" class="val">?</span></div>
  <div class="kv" style="border:0"><span>Uptime / Heap</span><span id="stSys" class="val">?</span></div>
</div></details>
<details class="card" id="chargeCard"><summary><i class="ico" style="--c:#30d158;--b:rgba(48,209,88,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M13 2 4 14h6l-1 8 9-12h-6z"/></svg></i><span>Ladesteuerung</span></summary><div class="body">
  <p class="hint">Ladegerät über einen eigenen Shelly-Plug schalten. Der Landstrom-Shelly wird nie geschaltet.</p>
  <div class="kv"><span>Plug</span><b class="val" id="chHead">--</b></div>
  <div class="kv" style="border:0"><span>Status</span><b class="val" id="chInfo">--</b></div>
  <div id="chSetup">
    <div class="row"><button class="btn cyan" onclick="chAct('search')">Plug suchen</button></div>
    <div id="chFound"></div>
  </div>
  <div id="chTest">
    <p class="hint">Schalttest: Das Ladegerät geht 8 Sekunden aus und wieder an.</p>
    <div class="row"><button class="btn cyan" onclick="chAct('test')">Schalttest starten</button>
      <button class="btn" id="chOk" onclick="chAct('confirm')">Ja, hat reagiert</button></div>
  </div>
  <div id="chRun">
    <label class="f">Profil</label><select id="chProfile" onchange="chPut({profile:+this.value})">
      <option value="0">Aus</option><option value="1">Standzeit (40-70 %)</option><option value="2">Reisebereit (70-100 %)</option>
      <option value="3">Winter (40-60 %)</option><option value="4">Eigenes</option></select>
    <div id="chOwn"><label class="f">Laden unter (%)</label><input type="number" id="chMin" min="10" max="90">
      <label class="f">Abschalten bei (%)</label><input type="number" id="chMax" min="20" max="100">
      <div class="row"><button class="btn" onclick="chPut({min:+$('chMin').value,max:+$('chMax').value})">Speichern</button></div></div>
    <div class="row"><button class="btn" id="chFullAuto"></button><button class="btn" id="chFullNow"></button></div>
  </div>
  <div class="row"><button class="btn" id="chRemove" onclick="chAct('remove')">Plug entfernen</button></div>
  <div id="chMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#ff9f0a;--b:rgba(255,159,10,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3 2.5 20h19z"/><path d="M12 10v4"/><path d="M12 17.2v.1"/></svg></i><span>Modulstatus</span></summary><div class="body">
  <p class="hint">Zeigt je Modul, ob die Werte stimmen. Bei „Ungültig“ steht der Grund dabei, die Anzeigen zeigen dann „--“.</p>
  <div id="modSt"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#0a84ff;--b:rgba(10,132,255,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="m7 7 10 10-5 5V2l5 5L7 17"/></svg></i><span>Sensor-Hub (BLE)</span></summary><div class="body">
  <p class="hint">Display mit dem Sensor-ESP koppeln.</p>
  <button class="btn cyan" onclick="bleScan()">Ger&auml;te suchen</button>
  <div id="bleList" class="list"></div><div id="bleMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#30d158;--b:rgba(48,209,88,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="2" y="7" width="17" height="10" rx="2"/><path d="M22 11v2"/></svg></i><span>Batterie (JBD-BMS) &amp; Victron</span></summary><div class="body">
  <p class="hint">Geraete am Sensor-ESP koppeln (Suche laeuft dort).</p>
  <div class="row"><button class="btn cyan" onclick="devScan(0)">BMS suchen</button>
    <button class="btn cyan" onclick="devScan(1)">Victron suchen</button></div>
  <div id="devList" class="list"></div>
  <label class="f">Victron Instant-Readout Schl&uuml;ssel (32 Hex)</label>
  <input type="text" id="vicKey" maxlength="32" placeholder="AA11...">
  <button class="btn sm" onclick="saveVicKey()">Schl&uuml;ssel speichern</button>
  <label class="f">Victron-Quelle</label>
  <select id="vicPrio" onchange="saveVicPrio()"><option value="0">Auto</option><option value="1">VE.Direct</option><option value="2">BLE</option></select>
  <div id="devMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#32ade6;--b:rgba(50,173,230,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 6h10M18 6h2M4 12h4M12 12h8M4 18h12M20 18h0"/><circle cx="16" cy="6" r="2"/><circle cx="10" cy="12" r="2"/><circle cx="18" cy="18" r="2"/></svg></i><span>Sensoren / Module</span></summary><div class="body">
  <p class="hint">Nur aktivieren, was verbaut ist. Deaktivierte Module werden nicht abgefragt.</p>
  <div class="mods grid2" id="mods"></div>
  <button class="btn" onclick="saveMods()">Module speichern</button><div id="modMsg" class="msg"></div>
</div></details>
<details class="card"><summary><i class="ico" style="--c:#ff9f0a;--b:rgba(255,159,10,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M14 14.8V5a2 2 0 0 0-4 0v9.8a4 4 0 1 0 4 0z"/></svg></i><span>Innen am Display</span></summary><div class="body">
  <p class="hint">BME280 oder BMP280 am I2C-Anschluss des Displays. Der Baustein wird automatisch erkannt.</p>
  <label class="sw"><input type="checkbox" id="inSw" onchange="saveInside()"> Sensor am Display verwenden</label>
  <label for="inVar">Innen 1 zeigt</label>
  <select id="inVar" onchange="saveInside()"><option value="1">Mittelwert beider</option><option value="2">Nur Display-Sensor</option></select>
  <p class="hint" id="inState">--</p><p class="hint" id="inNow"></p><div id="inMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#32ade6;--b:rgba(50,173,230,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M2 9a15 15 0 0 1 20 0M5 12.500a10 10 0 0 1 14 0M8.500 16a5 5 0 0 1 7 0"/><circle cx="12" cy="19.500" r="1"/></svg></i><span>WLAN</span></summary><div class="body">
  <label class="f">Eigener Access Point &ndash; Name (SSID)</label><input type="text" id="apSsid" maxlength="32">
  <label class="f">AP-Passwort (leer = unver&auml;ndert, sonst 8&ndash;63 Zeichen)</label><input type="password" id="apPass">
  <button class="btn" onclick="saveAp()">Access Point speichern</button>
  <hr style="border:0;border-top:1px solid var(--line);margin:16px 0">
  <label class="f">Externes WLAN</label>
  <button class="btn cyan sm" onclick="wifiScan()">Netze suchen</button>
  <button class="btn sm" onclick="wifiDisconnect()">Externes WLAN trennen</button>
  <div id="wifiList" class="list"></div><div id="apMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#0a84ff;--b:rgba(10,132,255,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3s6 6.500 6 11a6 6 0 0 1-12 0c0-4.500 6-11 6-11z"/></svg></i><span>Frischwassertank</span></summary><div class="body">
  <div class="kv"><span>Aktuell gemessener Abstand</span><b class="val" id="wDist">-- mm</b></div>
  <div class="kv" style="border:0"><span>F&uuml;llstand</span><b class="val" id="wFill">--</b></div>
  <label class="f">Tankvolumen (Liter)</label><input type="number" id="tankCap" min="5" max="1000">
  <div class="row" style="margin-top:10px">
    <button class="btn cyan sm" onclick="capLeer()">Leer messen</button>
    <button class="btn cyan sm" onclick="capVoll()">Voll messen</button></div>
  <div class="kv" style="margin-top:8px"><span>Leerpunkt</span><b class="val" id="tEmpty">-- mm</b></div>
  <div class="kv" style="border:0"><span>Vollpunkt</span><b class="val" id="tFull">-- mm</b></div>
  <button class="btn" onclick="saveTank()">Tank speichern</button><div id="tankMsg" class="msg"></div>
</div></details>

<details class="card" id="level"><summary><i class="ico" style="--c:#ff9f0a;--b:rgba(255,159,10,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 4 3 19h18z"/></svg></i><span>Wasserwaage (Fahrzeugma&szlig;e)</span></summary><div class="body">
  <label class="f">Fahrzeugbreite &ndash; Spurweite (mm)</label><input type="number" id="vWidth" min="1000" max="4000">
  <label class="f">Fahrzeugl&auml;nge &ndash; Achse bis St&uuml;tzrad (mm)</label><input type="number" id="vLen" min="1000" max="20000">
  <button class="btn" onclick="saveLevel()">Ma&szlig;e speichern</button>
  <button class="btn cyan" onclick="zeroLevel()">Aktuelle Position als Nullpunkt</button>
  <div id="lvlMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#ff9f0a;--b:rgba(255,159,10,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 3c1 4 5 5.500 5 10a5 5 0 0 1-10 0c0-2 1-3 2-4 .5 1.500 1.500 2 2 2 0-3-1-5 1-8z"/></svg></i><span>Gas</span></summary><div class="body">
  <div class="kv" style="border:0"><span>Aktuell</span><b class="val" id="gasNow">--</b></div>
  <label class="f">Quelle</label>
  <select id="gasSrc" onchange="gasSource()"><option value="off">Aus</option><option value="hx711">Waage</option><option value="mopeka">Mopeka (Funk)</option><option value="senso4s">Senso4s (Funk)</option></select>
  <div id="rdrBox" style="display:none"><label class="f">Gelesen von</label>
  <select id="gasRdr" onchange="gasReader()"><option value="sensorbox">Sensorbox</option><option value="display">Display</option></select>
  <p class="hint">Wer die Funk-Gassensoren mith&ouml;rt. W&auml;hle das Ger&auml;t mit dem besseren Empfang. Die Senso4s-Einstellungen am Sensor gehen nur mit der Sensorbox.</p></div>
  <div id="mopBox" style="display:none">
    <div class="kv"><span>F&uuml;llh&ouml;he</span><b class="val" id="mopH">--</b></div>
    <div class="kv"><span>Temperatur</span><b class="val" id="mopT">--</b></div>
    <div class="kv"><span>Sensorbatterie</span><b class="val" id="mopB">--</b></div>
    <div class="kv"><span>Qualit&auml;t / Empfang</span><b class="val" id="mopQ">--</b></div>
    <p class="hint">Der Sensor wird am Display ausgew&auml;hlt (Einstellungen &rarr; Gas). Die Messung ist nur auf wenige Prozent genau.</p>
    <label class="f">Flasche</label>
    <button class="btn cyan sm" onclick="mopFlasche(5)">5 kg</button>
    <button class="btn cyan sm" onclick="mopFlasche(11)">11 kg</button>
    <label class="f">F&uuml;llgewicht (kg)</label><input type="number" id="mopFill" step="0.5" placeholder="z.B. 11">
    <label class="f">H&ouml;he leer (mm)</label><input type="number" id="mopEmpty" step="1">
    <label class="f">H&ouml;he voll (mm)</label><input type="number" id="mopFull" step="1">
    <button class="btn cyan sm" onclick="mopMark('empty')">Jetzt als LEER</button>
    <button class="btn cyan sm" onclick="mopMark('full')">Jetzt als VOLL</button>
    <button class="btn" onclick="mopSave()">Speichern</button>
  </div>
  <div id="senBox" style="display:none">
    <div class="kv"><span>F&uuml;llstand</span><b class="val" id="senH">--</b></div>
    <div class="kv"><span>Sensorbatterie</span><b class="val" id="senB">--</b></div>
    <div class="kv"><span>Empfang</span><b class="val" id="senQ">--</b></div>
    <div class="kv"><span>Alter der Messung</span><b class="val" id="senA">--</b></div>
    <div class="kv"><span>Zustand</span><b class="val" id="senS">--</b></div>
    <div class="kv"><span>Warnung des Sensors</span><b class="val" id="senW">--</b></div>
    <p class="hint">Der Sensor wird am Display ausgew&auml;hlt (Einstellungen &rarr; Gas). F&uuml;llstand, Batterie und Zustand sendet er selbst; Leergewicht, Gasmenge und Nutzung werden im Sensor gespeichert.</p>
    <label class="f">Leergewicht der Flasche (kg)</label><input type="number" id="senEmpty" step="0.1" placeholder="z.B. 10">
    <label class="f">Gasmenge (kg)</label><input type="number" id="senCap" step="0.5" placeholder="z.B. 11">
    <label class="f">Nutzung</label>
    <select id="senUse"><option value="1">BBQ</option><option value="2">Camping</option><option value="3" id="senUse3">Caravanning</option><option value="4">Heizung</option><option value="5">Haushalt</option></select>
    <button class="btn" onclick="senDo('read')">Vom Sensor lesen</button>
    <button class="btn" onclick="senDo('write')">Auf Sensor schreiben</button>
    <p class="hint">Nullabgleich: die Flasche von der Waage nehmen, dann abgleichen und die Flasche wieder aufstellen.</p>
    <button class="btn" onclick="senZero()">Nullabgleich</button>
  </div>
  <div id="hxBox">
  <p class="hint">1. Leere Waage &rarr; Tara. 2. Flaschen-Leergewicht eintragen + Gr&ouml;&szlig;e w&auml;hlen &rarr; Speichern.</p>
  <button class="btn cyan sm" onclick="gasTare()">Waage leeren (Tara)</button>
  <label class="f">Flaschen-Leergewicht (kg)</label><input type="number" id="gasTareKg" step="0.1" placeholder="z.B. 11.3">
  <label class="f">Flaschengr&ouml;&szlig;e</label>
  <select id="gasCap"><option value="11">11 kg</option><option value="5">5 kg</option></select>
  <button class="btn" onclick="gasSave()">Gasflasche speichern</button>
  </div>
  <div id="gasMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#30d158;--b:rgba(48,209,88,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M9 3v5M15 3v5M6 8h12v3a6 6 0 0 1-12 0zM12 17v4"/></svg></i><span>Landstrom (Shelly)</span></summary><div class="body">
  <p class="hint">IP/Hostname des Shelly (z.B. 192.168.4.3). Leer = deaktiviert.</p>
  <label class="f">Shelly-Host</label><input type="text" id="shelly" maxlength="40" placeholder="192.168.4.3">
  <div class="row"><button class="btn cyan" onclick="detectShelly()">Automatisch suchen</button>
    <button class="btn" onclick="saveShelly()">Speichern</button></div>
  <div class="kv" style="margin-top:8px"><span>Status</span><span id="shoreP" class="pill">?</span></div>
  <div class="kv" style="border:0"><span>Spannung / Stromstärke</span><b class="val" id="shoreVF">--</b></div>
  <div id="shellyMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#30d158;--b:rgba(48,209,88,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="2" y="7" width="17" height="10" rx="2"/><path d="M22 11v2"/></svg></i><span>Batterie / Restlaufzeit</span></summary><div class="body">
  <div class="kv"><span>SoC / Spannung</span><b class="val" id="batSoc">--</b></div>
  <div class="kv" style="border:0"><span>Restlaufzeit</span><b class="val" id="batRt">--</b></div>
  <label class="f">Nennkapazit&auml;t (Ah) &ndash; nur Fallback, falls das BMS keine liefert</label>
  <input type="number" id="batAh" min="1" max="2000">
  <label class="f">Reserve-Puffer (%) &ndash; Restlaufzeit endet bei diesem Rest-SoC</label>
  <input type="number" id="batRes" min="0" max="80">
  <button class="btn" onclick="saveBatt()">Speichern</button><div id="batMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#ff9f0a;--b:rgba(255,159,10,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M17 6.500A6 6 0 0 0 7 9v6a6 6 0 0 0 10 2.500M4 10h9M4 14h9"/></svg></i><span>Strompreis</span></summary><div class="body">
  <label class="f">Strompreis (EUR/kWh)</label><input type="number" id="price" step="0.01" min="0" max="10">
  <button class="btn" onclick="savePrice()">Speichern</button><div id="priceMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#0a84ff;--b:rgba(10,132,255,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="7" width="18" height="13" rx="2"/><path d="M9 7V5a2 2 0 0 1 2-2h2a2 2 0 0 1 2 2v2"/></svg></i><span>Urlaubsverbrauch</span></summary><div class="body">
  <div class="kv"><span>Status</span><b class="val" id="tripState">--</b></div>
  <div class="kv"><span>Startdatum</span><b class="val" id="tripStart">--</b></div>
  <div class="kv"><span>Enddatum</span><b class="val" id="tripStop">--</b></div>
  <div class="kv"><span>Landstrom seit Start</span><b class="val" id="tripKwh">-- kWh</b></div>
  <div class="kv"><span>Kosten seit Start</span><b class="val" id="tripCost">-- EUR</b></div>
  <div class="kv"><span>Wasser seit Start</span><b class="val" id="tripWater">-- L</b></div>
  <div class="kv"><span>Gas seit Start</span><b class="val" id="tripGas">-- kg</b></div>
  <div class="row"><button class="btn cyan" onclick="startTrip()">Neuen Urlaub starten</button>
    <button class="btn" onclick="stopTrip()">Urlaub stoppen</button></div>
  <div id="tripMsg" class="msg" role="status"></div>
</div></details>

<details class="card" id="historyCard"><summary><i class="ico" style="--c:#32ade6;--b:rgba(50,173,230,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 19V5M4 19h16M8 15l4-4 3 3 5-6"/></svg></i><span>Verlauf</span></summary><div class="body">
  <p class="hint">Messwerte der SD-Karte. Leere Abschnitte bedeuten fehlende Messungen.</p>
  <div class="hist-tools"><button class="btn selected" id="histDay" onclick="histSetDays(1)">24 Stunden</button><button class="btn" id="histWeek" onclick="histSetDays(7)">7 Tage</button></div>
  <div class="hist-tools"><button class="btn selected" data-hist="temperature" onclick="histSetSeries('temperature')">Temperatur</button><button class="btn" data-hist="water" onclick="histSetSeries('water')">Wasser</button><button class="btn" data-hist="solar" onclick="histSetSeries('solar')">Solar</button><button class="btn" data-hist="shore" onclick="histSetSeries('shore')">Landstrom</button><button class="btn" data-hist="battery" onclick="histSetSeries('battery')">Batterie</button><button class="btn" data-hist="pressure" onclick="histSetSeries('pressure')">Luftdruck</button><button class="btn" data-hist="co2" onclick="histSetSeries('co2')">CO2</button></div>
  <svg id="histPlot" class="hist-plot" viewBox="0 0 600 210" role="img" aria-label="Messwertverlauf"></svg>
  <div class="hist-legend" id="histLegend">—</div>
  <div class="kv"><span>Innen 1 min/max</span><b class="val" id="histIn">—</b></div>
  <div class="kv"><span>Innen 2 min/max</span><b class="val" id="histIn2">—</b></div>
  <div class="kv"><span>Außen min/max</span><b class="val" id="histOut">—</b></div>
  <div class="kv"><span>Batterie min/max</span><b class="val" id="histBat">—</b></div>
  <div class="kv"><span>Solar / Landstrom</span><b class="val" id="histEnergy">—</b></div>
  <div class="kv"><span>Wasseränderung</span><b class="val" id="histWater">—</b></div>
  <div class="kv"><span id="histPressLbl">Luftdruck min/max</span><b class="val" id="histPress">—</b></div>
  <div id="histMsg" class="msg" role="status"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#0a84ff;--b:rgba(10,132,255,.18)"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="3" y="4" width="18" height="12" rx="2"/><path d="M8 20h8M12 16v4"/></svg></i><span>Display</span></summary><div class="body">
  <label class="f">Helligkeit: <b class="val" id="brV">--</b>%</label>
  <input type="range" id="br" min="6" max="100" oninput="document.getElementById('brV').textContent=this.value" onchange="saveBr()">
  <label class="sw"><input type="checkbox" id="demo" onchange="saveDemo()"> Demo-Daten (Testwerte, BMS bleibt echt)</label>
  <label class="f">Sprache</label>
  <select id="lang" onchange="saveLang()"><option value="0">Deutsch</option><option value="1">English</option><option value="2">Nederlands</option></select>
  <label class="f">Zweiter Temperaturfühler heißt:</label>
  <select id="awnLbl" data-keep onchange="saveAwnLbl()"><option value="0">Innen 2</option><option value="1">Vorzelt</option></select>
  <p class="hint">Wirkt nach dem Neustart des Displays.</p>
  <div id="dispMsg" class="msg"></div>
</div></details>

<details class="card"><summary><i class="ico" style="--c:#8e9bb0;--b:rgba(142,155,176,.20)"><svg viewBox="0 0 24 24" aria-hidden="true"><rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4"/></svg></i><span>System</span></summary><div class="body">
  <button class="btn cyan" onclick="setTime()">Uhrzeit vom Handy &uuml;bernehmen</button><div id="timeMsg" class="msg"></div>
  <p class="hint">Zuerst am Touchdisplay unter Setup &rarr; Wartung das Funkupdate
  f&uuml;r 15 Minuten freigeben. Dann das signierte Updatepaket (.scu) laden. Ein Sammelpaket aktualisiert erst den Sensor
  und danach das Display. Das Display &uuml;bertr&auml;gt Sensor-Updates per BLE. W&auml;hrenddessen die Stromversorgung nicht trennen.</p>
  <input type="file" id="otaFile" accept=".scu">
  <button class="btn cyan" onclick="uploadOta()">Firmware aktualisieren</button>
  <div id="otaMsg" class="msg"></div>
  <label class="f">Zugriffsschutz</label>
  <p class="hint" id="admState">&nbsp;</p>
  <p class="hint">Das Passwort wird <b>am Display</b> gesetzt und ge&auml;ndert
  (Einstellungen &rarr; Sicherheit). Absichtlich nicht hier: so wandert es nie
  &uuml;ber unverschl&uuml;sseltes HTTP und l&auml;sst sich nicht aus der Ferne
  abschalten. Diese Seite ist ausserdem nur &uuml;ber den Caravan-WLAN-Zugang
  erreichbar, nicht aus einem externen Netz. Die Wasserwaage-Seite bleibt immer
  ohne Anmeldung offen. Benutzername: <b>admin</b>.</p>
</div></details>

</div>
<script>
var $=function(i){return document.getElementById(i)};
function gj(u){return fetch(u,{cache:"no-store"}).then(function(r){if(r.status==401){location.reload();throw new Error("login")}return r.json()})}
function send(u,o,m){return fetch(u,{method:m||"PUT",headers:{"Content-Type":"application/json"},body:JSON.stringify(o)})}
function msg(id,t,ok){var e=$(id);e.className="msg "+(ok?"ok":"err");e.textContent=t}
function pill(el,on,tOn,tOff){el.className="pill "+(on?"on":"off");el.textContent=on?tOn:tOff}
var otaPoll=null;
function uploadOta(){var file=$("otaFile").files[0];
 if(!file)return msg("otaMsg","Bitte eine signierte .scu-Datei waehlen",0);
 var body=new FormData();body.append("firmware",file);
 msg("otaMsg","Datei wird hochgeladen und geprueft ...",1);
 fetch("/api/ota/upload",{method:"POST",body:body}).then(async function(r){
   var d=await r.json();if(!r.ok)throw new Error(d.error||"Upload fehlgeschlagen");
   msg("otaMsg","Paket angenommen; Update laeuft ...",1);
   if(otaPoll)clearInterval(otaPoll);
   otaPoll=setInterval(function(){gj("/api/ota/status").then(function(s){
     var pct=s.total?Math.round(s.progress*100/s.total):0;
     msg("otaMsg",(s.message||"Update")+(s.total?" ("+pct+" %)":""),s.phase!=5);
     if(s.phase==4||s.phase==5){clearInterval(otaPoll);otaPoll=null}
   }).catch(function(){msg("otaMsg","Verbindung unterbrochen; Display startet eventuell neu",1)})},1000);
 }).catch(function(e){msg("otaMsg",e.message||"Upload fehlgeschlagen",0)})}

var MODS=[["Innen 1",1],["Außentemperatur",2],["Innen 2",4],["Frischwassertank",8],
["Wasserwaage",16],["JBD-BMS",32],["Victron",64],["Landstrom",128],["Gaswaage",256]];
var modMask=511;
function buildMods(){var h="";for(var i=0;i<MODS.length;i++){h+='<label><input type="checkbox" data-bit="'+MODS[i][1]+'">'+MODS[i][0]+'</label>'}$("mods").innerHTML=h;syncMods()}
function syncMods(){var c=$("mods").querySelectorAll("input");for(var i=0;i<c.length;i++){c[i].checked=(modMask & +c[i].getAttribute("data-bit"))!=0}}
function saveMods(){var c=$("mods").querySelectorAll("input"),m=0;for(var i=0;i<c.length;i++){if(c[i].checked)m|=+c[i].getAttribute("data-bit")}
 send("/api/config/modules",{mask:m}).then(function(r){modMask=m;msg("modMsg",r.ok?"Gespeichert":"Fehler",r.ok)})}

function saveInside(){var on=$("inSw").checked,m=on?+$("inVar").value:0;
 send("/api/config/inside",{mode:m}).then(function(r){msg("inMsg",r.ok?"Gespeichert":"Fehler",r.ok);if(r.ok)loadTel()})}
function fmt1(v){return (Math.round(v*10)/10).toFixed(1).replace(".",",")}
function showInside(c){var m=c.inside_mode||0,s,n="";
 if(m==0)s="Aus: es wird nur der Sensor der Sensor-Box benutzt";
 else if(c.display_type==2)s="Erkannt: BME280 mit Luftfeuchte";
 else if(c.display_type==1)s="Erkannt: BMP280 ohne Luftfeuchte";
 else s="Kein Sensor gefunden: Kabel, Anschluss und Adresse 0x76 oder 0x77 pr\u00fcfen";
 $("inState").textContent=s;
 $("inVar").disabled=(m==0);
 if(m!=0&&c.display_type&&c.display_addr)$("inState").textContent=s+" (Adresse 0x"+(+c.display_addr).toString(16).toUpperCase()+")";
 if(m!=0){if(c.display_ok){n="Jetzt: Innen 1 "+fmt1(c.inside)+" \u00b0C, Display-Sensor "+fmt1(c.inside_display)+" \u00b0C";
   if(c.display_humidity!=null)n+=", "+Math.round(c.display_humidity)+" %";
   if(c.display_pressure!=null)n+=", "+Math.round(c.display_pressure)+" hPa"}
  else n="Display-Sensor liefert noch keine Werte"}
 $("inNow").textContent=n}

var tEmpty=0,tFull=0;
function loadCfg(){gj("/api/config").then(function(c){
  $("apSsid").value=c.ap_ssid||"";$("shelly").value=c.shelly_host||"";
  $("price").value=(c.energy_price||0).toFixed(2);$("br").value=c.brightness||80;$("lang").value=c.lang||0;$("awnLbl").value=c.awning_label||0;$("brV").textContent=c.brightness||80;
  $("demo").checked=!!c.demo;modMask=c.modules_mask||511;syncMods();
  $("inSw").checked=(c.inside_mode||0)!=0;$("inVar").value=String(c.inside_variant||1);
  $("vicPrio").value=c.victron_prio||0;
  $("tankCap").value=Math.round(c.tank_capacity_l||120);tEmpty=c.tank_empty_mm||0;tFull=c.tank_full_mm||0;
  $("tEmpty").textContent=Math.round(tEmpty)+" mm";$("tFull").textContent=Math.round(tFull)+" mm";
  $("vWidth").value=Math.round(c.vehicle_width_mm||2300);$("vLen").value=Math.round(c.vehicle_length_mm||7600);
  $("batAh").value=Math.round(c.battery_capacity_ah||100);
  $("batRes").value=(c.battery_reserve_pct!=null?c.battery_reserve_pct:20);
  var a=$("admState");
  if(c.auth_enabled){a.textContent="Schutz ist aktiv (Benutzer: admin).";a.style.color="var(--green)"}
  else{a.textContent="Schutz ist AUS - am Display unter Sicherheit ein Passwort setzen.";a.style.color="var(--amber)"}
})}
function dur(h){if(!(h>0)||!isFinite(h))return "--";var m=Math.round(h*60);if(m<60)return m+" min";
 if(h<48)return Math.floor(m/60)+"h "+("0"+(m%60)).slice(-2)+"min";return (Math.round(h/24*10)/10)+" Tage"}
function saveBatt(){send("/api/config/battery",{capacity_ah:+$("batAh").value,reserve_pct:+$("batRes").value}).then(function(r){msg("batMsg",r.ok?"Gespeichert":"Fehler",r.ok)})}
function loadNet(){gj("/api/network").then(function(n){pill($("stWifi"),n.sta_connected,(n.sta_ssid||"verbunden"),"nur AP")})}
function loadSys(){gj("/api/system").then(function(s){
  $("stFw").textContent=(s.firmware||"?")+" / "+(s.sensor_firmware||"?");
  var up=Math.floor((s.uptime_ms||0)/60000);$("stSys").textContent=up+" min, "+Math.round((s.heap_free||0)/1024)+" KB frei";
  pill($("stSensor"),s.sensor_online,"verbunden","offline")})}
function loadModSt(){gj("/api/status").then(function(s){
  var box=$("modSt");if(!box)return;box.textContent="";
  (s.modules||[]).forEach(function(m){
    var row=document.createElement("div");row.className="kv";
    var a=document.createElement("span");a.textContent=m.name;
    var b=document.createElement("span");b.className="pill "+(m.enabled===false?"":(m.severity==="OK"||m.severity==="Info")?"on":"off");
    b.textContent=m.enabled===false?"deaktiviert":m.state;
    var c=document.createElement("span");c.className="val";c.textContent=(m.enabled===false||m.message===m.state)?"":m.message;
    var r=document.createElement("span");r.style.display="flex";r.style.flexDirection="column";r.style.alignItems="flex-end";r.style.gap="3px";
    r.appendChild(b);if(c.textContent)r.appendChild(c);
    row.appendChild(a);row.appendChild(r);box.appendChild(row)})})}
function loadVic(){gj("/api/victron").then(function(v){if(v.key_configured)$("vicKey").placeholder="hinterlegt"})}

var lastDist=NaN,emaA=null;
function loadTel(){gj("/api/telemetry").then(function(t){
  var w=t.water||{},g=t.gas||{},sh=t.shore||{};
  lastDist=+w.distance_mm;
  showInside(t.climate||{});
  $("wDist").textContent=isFinite(lastDist)&&lastDist>0?Math.round(lastDist)+" mm":"-- mm";
  $("wFill").textContent=(w.fresh_liters!=null?Math.round(w.fresh_liters):"--")+" L / "+(w.fresh_percent!=null?Math.round(w.fresh_percent):"--")+" %";
  $("gasNow").textContent=(g.kg_known?(Math.round(g.kg*10)/10+" kg / "+Math.round(g.percent)+" %"):(g.source=="off"?"aus":"kein Messwert"));
  if(g.source){var sel=$("gasSrc");if(document.activeElement!==sel)sel.value=g.source;
   $("rdrBox").style.display=(g.source=="mopeka"||g.source=="senso4s")?"block":"none";if(g.reader){var rs=$("gasRdr");if(document.activeElement!==rs)rs.value=g.reader}
   $("mopBox").style.display=g.source=="mopeka"?"block":"none";$("hxBox").style.display=g.source=="hx711"?"block":"none";$("senBox").style.display=g.source=="senso4s"?"block":"none";
   var s4=g.senso4s;if(s4){$("senH").textContent=s4.valid?Math.round(g.percent)+" %":(s4.paired?(s4.seen?"keine g\u00fcltige Messung":"noch nicht abgefragt"):"kein Sensor gew\u00e4hlt");
    $("senQ").textContent=s4.seen?sig(s4.rssi):"--";$("senA").textContent=(s4.valid&&s4.age_s>=0)?(s4.age_s+" s"):"--";
    $("senB").textContent=(s4.seen&&s4.battery_pct>=0)?(s4.battery_pct+" %"):"--";
    var ST={ok:"in Ordnung",not_ready:"Nullabgleich fehlt",battery_empty:"Batterie leer",setup_error:"Einrichtungsfehler",startup:"startet",unknown:"unbekannt"};
    $("senS").textContent=s4.seen?(ST[s4.status]||"--"):"--";
    var w=$("senW");w.textContent="";if(!s4.seen)w.textContent="--";else{var f=1;[[1,"Temperatur"],[2,"Neigung"],[4,"Bewegung"]].forEach(function(x){if(s4.warn&x[0]){if(!f)w.appendChild(document.createTextNode(", "));var sp=document.createElement("span");sp.textContent=x[1];w.appendChild(sp);f=0}});if(f)w.textContent="keine"}
    $("senUse3").disabled=s4.seen&&!s4.plus;
    if(s4.config_known&&document.activeElement!==$("senEmpty")&&document.activeElement!==$("senCap")&&document.activeElement!==$("senUse")){
     if(!$("senEmpty").value)$("senEmpty").value=s4.empty_kg;if(!$("senCap").value)$("senCap").value=s4.capacity_kg;if(s4.usage)$("senUse").value=s4.usage}
    if(s4.op&&window.senSeq!==undefined&&s4.op.seq!==window.senSeq&&!s4.op.busy){senResult(s4.op.code)}
    if(s4.op)window.senSeq=s4.op.seq}
   var m=g.mopeka;if(m){$("mopH").textContent=m.valid?Math.round(m.height_mm)+" mm":(m.paired?(m.seen?"keine g\u00fcltige Messung":"noch kein Paket"):"kein Sensor gew\u00e4hlt");
    $("mopT").textContent=m.seen?m.temp_c+" \u00b0C":"--";$("mopB").textContent=m.seen?(Math.round(m.battery_v*100)/100+" V"):"--";
    $("mopQ").textContent=m.seen?(m.quality+" von 3 / "+sig(m.rssi)):"--";window.mopProf=m.profiles||[];
    var a=document.activeElement;if(!m._f&&a!==$("mopFill")&&a!==$("mopEmpty")&&a!==$("mopFull")){if(m.fill_kg>0&&!$("mopFill").value)$("mopFill").value=m.fill_kg;
     if(!$("mopEmpty").value)$("mopEmpty").value=Math.round(m.empty_mm);if(!$("mopFull").value)$("mopFull").value=Math.round(m.full_mm)}}}
  pill($("stShore"),!!sh.online,(Math.round(sh.power||0)+" W"),sh.configured?"nicht erreichbar":"aus");
  pill($("shoreP"),!!sh.online,(Math.round(sh.power||0)+" W"),sh.configured?"nicht erreichbar":"kein Host");
  $("shoreVF").textContent=(sh.voltage>1?Math.round(sh.voltage)+" V":"-- V")+" / "+(sh.current!=null?Number(sh.current).toFixed(2).replace(".",",")+" A":"-- A");
  var trip=t.trip||{};
  $("tripState").textContent=trip.active?"Läuft":trip.stop_epoch?"Beendet":"Nicht gestartet";
  $("tripStart").textContent=tripDate(trip.start_epoch);
  $("tripStop").textContent=trip.active===false?tripDate(trip.stop_epoch):"—";
  $("tripKwh").textContent=sh.energy_kwh_trip!=null?Number(sh.energy_kwh_trip).toFixed(2).replace(".",",")+" kWh":"-- kWh";
  $("tripWater").textContent=trip.water_l!=null?Math.round(trip.water_l)+" L":"-- L";
  $("tripGas").textContent=trip.gas_kg!=null?Number(trip.gas_kg).toFixed(1).replace(".",",")+" kg":"-- kg";
  $("tripCost").textContent=sh.energy_kwh_trip!=null?(Number(sh.energy_kwh_trip)*(+($("price").value||0.39))).toFixed(2).replace(".",",")+" EUR":"-- EUR";
  var b=t.battery||{};
  $("batSoc").textContent=(b.soc!=null?Math.round(b.soc)+" %":"--")+" / "+(b.voltage!=null?(Math.round(b.voltage*100)/100)+" V":"--");
  var fullAh=b.full_ah>1?b.full_ah:((+$("batAh").value)||100);
  var remAh=b.full_ah>1?b.remain_ah:fullAh*((b.soc||0)/100);
  var a=b.current||0; emaA=(emaA==null)?a:emaA*0.9+a*0.1;
  var res=(+$("batRes").value||0)/100, usable=remAh-fullAh*res;
  $("batRt").textContent=emaA>0.05?("Voll in "+dur((fullAh-remAh)/emaA)):emaA<-0.05?(usable>0?("Rest "+dur(usable/(-emaA))):"Reserve erreicht"):"Ruhe";
})}
// Die Suche laeuft jetzt im Hintergrundtask des Geraets: POST stoesst nur an
// (202), das Ergebnis wird per GET abgeholt. Vorher hing die Antwort bis zu
// sieben Sekunden - und blockierte dabei die Anzeige des Displays mit.
var shellyT=null;
function detectShelly(){msg("shellyMsg","Suche im Netz (kann ein paar Sekunden dauern)...",1);
 if(shellyT)clearInterval(shellyT);
 fetch("/api/shelly/detect",{method:"POST"}).then(function(){
   var n=0;
   shellyT=setInterval(function(){gj("/api/shelly/detect").then(function(d){
     if(d.scanning){if(++n>30){clearInterval(shellyT);msg("shellyMsg","Zeitueberschreitung",0)}return}
     clearInterval(shellyT);
     if(d.found){$("shelly").value=d.host;msg("shellyMsg","Gefunden: "+d.host+" (gespeichert)",1)}
     else msg("shellyMsg","Kein Shelly gefunden",0)})},700)})
 .catch(function(){msg("shellyMsg","Fehler bei der Suche",0)})}

function capLeer(){if(!(lastDist>0))return msg("tankMsg","Kein Abstand gemessen",0);tEmpty=lastDist;$("tEmpty").textContent=Math.round(tEmpty)+" mm";msg("tankMsg","Leerpunkt uebernommen",1)}
function capVoll(){if(!(lastDist>0))return msg("tankMsg","Kein Abstand gemessen",0);tFull=lastDist;$("tFull").textContent=Math.round(tFull)+" mm";msg("tankMsg","Vollpunkt uebernommen",1)}
function saveTank(){var cap=+$("tankCap").value;if(!(cap>=5))return msg("tankMsg","Tankvolumen fehlt",0);
 if(!(tEmpty>0)||!(tFull>0))return msg("tankMsg","Erst Leer und Voll messen",0);
 send("/api/config/calibration",{tank:{emptyMm:tEmpty,fullMm:tFull,capacityL:cap}}).then(function(r){msg("tankMsg",r.ok?"Gespeichert":"Sensor offline / ungueltig",r.ok)})}
function saveLevel(){var w=+$("vWidth").value,l=+$("vLen").value;
 send("/api/config/calibration",{level:{widthMm:w,lengthMm:l}}).then(function(r){msg("lvlMsg",r.ok?"Gespeichert":"Sensor offline / ungueltig",r.ok)})}
function zeroLevel(){fetch("/api/level/zero",{method:"POST"}).then(function(r){msg("lvlMsg",r.ok?"Nullpunkt gesetzt":"Sensor offline",r.ok)})}

function gasReader(){send("/api/gas/reader",{reader:$("gasRdr").value}).then(function(r){msg("gasMsg",r.ok?"Leseger\u00e4t gespeichert":"Fehlgeschlagen",r.ok)})}
function gasSource(){send("/api/gas/source",{source:$("gasSrc").value}).then(function(r){msg("gasMsg",r.ok?"Quelle gespeichert":"Gespeichert, Sensor offline (wird beim Verbinden \u00fcbernommen)",r.ok)})}
function mopMark(p){send("/api/gas/mark",{point:p},"POST").then(function(r){msg("gasMsg",r.ok?"Aktuelle H\u00f6he gespeichert":"Keine g\u00fcltige Messung oder Sensor offline",r.ok);
 if(r.ok)setTimeout(function(){$("mopEmpty").value="";$("mopFull").value=""},1800)})}
function mopFlasche(kg){var p=(window.mopProf||[]).filter(function(x){return x.kg==kg})[0];
 $("mopFill").value=kg;if(p){$("mopEmpty").value=Math.round(p.empty_mm);$("mopFull").value=Math.round(p.full_mm)}
 msg("gasMsg",p&&p.learned?"Gemerkte Werte dieser Flasche geladen - mit Speichern \u00fcbernehmen":"Grobe Startwerte geladen - mit LEER/VOLL nachstellen und speichern",1)}
function mopSave(){var f=+$("mopFill").value,e=+$("mopEmpty").value,v=+$("mopFull").value;if(!(f>=0.5))return msg("gasMsg","F\u00fcllgewicht eintragen",0);
 if(!(e==0&&v==0)&&!(v>e+1))return msg("gasMsg","Voll muss h\u00f6her als leer liegen",0);
 send("/api/gas/mopeka",{fill_kg:f,empty_mm:e,full_mm:v}).then(function(r){msg("gasMsg",r.ok?"Gespeichert":"Ung\u00fcltig oder Sensor offline",r.ok)})}
function senDo(a){var d={action:a};
 if(a=="write"){d.empty_kg=+$("senEmpty").value;d.capacity_kg=+$("senCap").value;d.usage=+$("senUse").value;
  if(!(d.empty_kg>=3&&d.empty_kg<=45))return msg("gasMsg","Leergewicht 3 bis 45 kg",0);
  if(!(d.capacity_kg>=0.5&&d.capacity_kg<=30))return msg("gasMsg","Gasmenge 0,5 bis 30 kg",0)}
 window.senLast=a;send("/api/gas/senso4s",d).then(function(r){msg("gasMsg",r.ok?"Wird an den Sensor gesendet ...":"Ung\u00fcltig oder Sensor offline",r.ok)})}
function senZero(){if(!confirm("Ist die Flasche von der Waage genommen?"))return;window.senLast="zero";
 send("/api/gas/senso4s",{action:"zero"}).then(function(r){msg("gasMsg",r.ok?"Wird an den Sensor gesendet ...":"Sensor offline",r.ok)})}
function senResult(c){var T={1:"Fertig",2:"Sensor nicht geh\u00f6rt - n\u00e4her heran oder warten",3:"Kein freier Funkplatz - gleich noch mal",
 4:"Verbindung fehlgeschlagen - ist die Hersteller-App noch verbunden?",5:"Sensor antwortet nicht wie ein Senso4s",6:"Sensor hat die \u00c4nderung abgelehnt",
 7:"Keine Antwort vom Nullabgleich",8:"Nullabgleich nicht erfolgreich (Flasche noch auf der Waage?)",9:"Fehlgeschlagen"};
 if(c==1&&window.senLast=="zero")msg("gasMsg","Nullabgleich fertig - Flasche wieder aufstellen",1);
 else if(c==1&&window.senLast=="read"){$("senEmpty").value="";$("senCap").value="";msg("gasMsg","Vom Sensor gelesen",1)}
 else if(c==1)msg("gasMsg","Auf den Sensor geschrieben",1);
 else if(c>1)msg("gasMsg",T[c]||"Fehlgeschlagen",0)}
function gasTare(){fetch("/api/gas/tare",{method:"POST"}).then(function(r){msg("gasMsg",r.ok?"Tara gesetzt":"Sensor offline",r.ok)})}
function gasSave(){var tk=+$("gasTareKg").value,cap=+$("gasCap").value;if(!(tk>0))return msg("gasMsg","Leergewicht eintragen",0);
 send("/api/gas/bottle",{tare_kg:tk,capacity_kg:cap}).then(function(r){msg("gasMsg",r.ok?"Gespeichert":"Sensor offline",r.ok)})}

function saveAp(){send("/api/config/ap",{ssid:$("apSsid").value,password:$("apPass").value}).then(function(r){msg("apMsg",r.ok?"AP gespeichert (Neustart des AP)":"Fehler (SSID 1-32, neues Passwort 8-63 Zeichen)",r.ok)})}
function saveShelly(){send("/api/config/shelly",{host:$("shelly").value.trim()}).then(function(r){msg("shellyMsg",r.ok?"Gespeichert":"Fehler",r.ok)})}
function savePrice(){send("/api/config/energy",{price:+$("price").value}).then(function(r){msg("priceMsg",r.ok?"Gespeichert":"Wert 0-10",r.ok)})}
function tripDate(epoch){return epoch>1700000000?new Date(epoch*1000).toLocaleDateString("de-DE"):"nicht verfügbar"}
function startTrip(){if(!confirm("Neuen Urlaub starten und den bisherigen Urlaubsverbrauch zurücksetzen?"))return;
 fetch("/api/trip/start",{method:"POST"}).then(function(r){msg("tripMsg",r.ok?"Neuer Urlaub gestartet.":"Start fehlgeschlagen.",r.ok);loadTel()})}
function stopTrip(){if(!confirm("Laufenden Urlaub beenden und Gesamtwerte einfrieren?"))return;
 fetch("/api/trip/stop",{method:"POST"}).then(function(r){msg("tripMsg",r.ok?"Urlaub beendet.":"Beenden fehlgeschlagen.",r.ok);loadTel()})}
var histDays=1,histSeries="temperature",histData=null;
function histSetDays(days){histDays=days;$("histDay").classList.toggle("selected",days===1);$("histWeek").classList.toggle("selected",days===7);loadHistory()}
function histSetSeries(series){histSeries=series;document.querySelectorAll("[data-hist]").forEach(function(b){b.classList.toggle("selected",b.dataset.hist===series)});renderHistory()}
function histNum(v,d,u){return typeof v==="number"&&isFinite(v)?v.toFixed(d).replace(".",",")+u:"—"}
function histRange(a,b,unit){var n=unit===" %"||unit===" hPa"?0:1;return histNum(a,n,unit)+" / "+histNum(b,n,unit)}
function histSvg(tag,attrs){var e=document.createElementNS("http://www.w3.org/2000/svg",tag);Object.keys(attrs).forEach(function(k){e.setAttribute(k,attrs[k])});return e}
var histRetry=null;
function loadHistory(){gj("/api/history?days="+histDays).then(function(d){if(histRetry){clearTimeout(histRetry);histRetry=null}histData=d;if(d&&d.loading){histRetry=setTimeout(loadHistory,3000)}renderHistory()}).catch(function(){histData=null;renderHistory();msg("histMsg","Verlauf konnte nicht geladen werden.",false)})}
function renderHistory(){var d=histData,svg=$("histPlot");clear(svg);
 if(!d||!d.available||!d.samples){$("histLegend").textContent="Noch keine Protokolldaten im gewählten Zeitraum";["histIn","histIn2","histOut","histBat","histEnergy","histWater","histPress"].forEach(function(id){$(id).textContent="—"});return}
 $("histIn").textContent=histRange(d.inside_min,d.inside_max," °C");$("histIn2").textContent=histRange(d.awning_min,d.awning_max," °C");
 $("histOut").textContent=histRange(d.outside_min,d.outside_max," °C");$("histBat").textContent=histRange(d.battery_min,d.battery_max," %");
 $("histEnergy").textContent=histNum(d.solar_kwh,2," kWh")+" / "+histNum(d.shore_kwh,2," kWh");$("histWater").textContent=histNum(d.water_delta,0," L");
 $("histPress").textContent=histRange(d.pressure_min,d.pressure_max," hPa");$("histPressLbl").textContent=d.pressure_sealevel?"Luftdruck min/max (Meereshöhe)":"Luftdruck min/max";
 var keys=histSeries==="temperature"?["inside","awning"]:[histSeries],colors=["#ff9f0a","#0a84ff"],values=[];
 keys.forEach(function(k){(d[k]||[]).forEach(function(v){if(typeof v==="number"&&isFinite(v))values.push(v)})});
 if(!values.length){$("histLegend").textContent=histSeries==="battery"?"Noch keine Batteriedaten im Protokoll":histSeries==="pressure"?"Noch keine Luftdruckdaten im Protokoll":histSeries==="co2"?"Noch keine CO2-Daten im Protokoll":"Keine Messwerte für diese Auswahl";return}
 var lo=Math.min.apply(null,values),hi=Math.max.apply(null,values);if(hi<=lo){lo-=1;hi+=1}else{var pad=(hi-lo)*.12;lo-=pad;hi+=pad}
 [0,1,2,3,4].forEach(function(i){svg.appendChild(histSvg("line",{x1:34,y1:16+i*44,x2:588,y2:16+i*44,stroke:"rgba(128,128,128,.28)"}))});
 keys.forEach(function(k,s){var a=d[k]||[],part=[];function flush(){if(part.length>1)svg.appendChild(histSvg("polyline",{points:part.join(" "),fill:"none",stroke:colors[s],"stroke-width":3,"stroke-linecap":"round","stroke-linejoin":"round"}));part=[]}
 a.forEach(function(v,i){if(typeof v!=="number"||!isFinite(v)){flush();return}part.push((34+i*554/Math.max(1,a.length-1)).toFixed(1)+","+(192-(v-lo)*176/(hi-lo)).toFixed(1))});flush()});
 $("histLegend").textContent=(histSeries==="temperature"?"Innen 1 (ocker) · Innen 2 (blau)":"Wertebereich: "+histNum(lo,histSeries==="pressure"||histSeries==="co2"?0:1,"")+" bis "+histNum(hi,histSeries==="pressure"||histSeries==="co2"?0:1,""))+" · "+(histDays===1?"24 Stunden":"7 Tage")+" · "+d.samples+" Messungen"}
function saveLang(){send("/api/config/language",{value:+$("lang").value}).then(function(r){msg("dispMsg",r.ok?"Gespeichert":"Fehler",r.ok);if(r.ok)setTimeout(function(){location.reload()},2500)})}
function saveAwnLbl(){send("/api/config/awning_label",{value:+$("awnLbl").value}).then(function(r){msg("dispMsg",r.ok?"Gespeichert":"Fehler",r.ok);if(r.ok)setTimeout(function(){location.reload()},2500)})}
function saveBr(){send("/api/config/brightness",{value:+$("br").value}).then(function(r){msg("dispMsg",r.ok?"Helligkeit gesetzt":"Fehler",r.ok)})}
function saveDemo(){send("/api/config/demo",{enabled:$("demo").checked}).then(function(r){msg("dispMsg",r.ok?"Demo "+($("demo").checked?"an":"aus"):"Sensor offline",r.ok)})}
function saveVicKey(){var k=$("vicKey").value.trim();if(k.length!=32)return msg("devMsg","Schluessel muss 32 Hex-Zeichen haben",0);
 send("/api/victron",{key:k}).then(function(r){msg("devMsg",r.ok?"Schluessel gespeichert":"Sensor offline / ungueltig",r.ok)})}
function saveVicPrio(){send("/api/config/victron_prio",{prio:+$("vicPrio").value}).then(function(r){msg("devMsg",r.ok?"Victron-Quelle gesetzt":"Fehler",r.ok)})}

// --- Listenaufbau OHNE innerHTML -------------------------------------------
// SSIDs und BLE-Geraetenamen sind Fremdtext aus der Luft. Frueher wurden sie
// per innerHTML eingesetzt; ein Netz namens <img src=x onerror=...> hat dann
// beim Antippen von "Suchen" Code in dieser Seite ausgefuehrt. Deshalb: nur
// textContent, Knoepfe per addEventListener, keine Fremdwerte in onclick.
function el(tag,cls,txt){var e=document.createElement(tag);if(cls)e.className=cls;
 if(txt!==undefined&&txt!==null)e.textContent=String(txt);return e}
function clear(node){while(node.firstChild)node.removeChild(node.firstChild)}
// Empfang wie am Handy: bis zu vier Balken statt einer dBm-Zahl.
function sig(r){var n=r>=-55?4:r>=-67?3:r>=-78?2:r>=-88?1:0;return "\u2582\u2584\u2586\u2588".slice(0,n)+"\u2581".repeat(4-n)}
function listItem(titel,unterzeile,aktiv,knopfText,beiKlick){
 var row=el("div","item"),links=el("span");
 links.appendChild(document.createTextNode(titel));
 links.appendChild(document.createElement("br"));
 links.appendChild(el("small",null,unterzeile));
 row.appendChild(links);
 if(aktiv){row.appendChild(el("span","pill on","gekoppelt"))}
 else{var b=el("button","btn sm",knopfText);b.addEventListener("click",beiKlick);row.appendChild(b)}
 return row}
function fillList(node,rows,leerText){clear(node);
 if(!rows.length){node.appendChild(el("div","hint",leerText));return}
 rows.forEach(function(r){node.appendChild(r)})}

var bleT=null;
function bleScan(){fetch("/api/ble/scan",{method:"POST"});msg("bleMsg","Suche laeuft...",1);if(bleT)clearInterval(bleT);var n=0;
 bleT=setInterval(function(){gj("/api/ble/scan").then(function(d){
   var rows=(d.devices||[]).map(function(v){
     return listItem(v.name||"(ohne Name)", v.mac+" \u00b7 "+sig(v.rssi), !!v.active,
                     "Koppeln", function(){blePick(v.mac)})});
   fillList($("bleList"),rows,"noch nichts gefunden");
   if(!d.scanning&&++n>1){clearInterval(bleT);msg("bleMsg",(d.devices||[]).length?"Fertig":"Kein Sensor gefunden",1)}})},1500)}
function blePick(mac){send("/api/ble/select",{mac:mac}).then(function(r){msg("bleMsg",r.ok?"Gekoppelt: "+mac:"Fehler",r.ok)})}

var devT=null;
function devScan(role){fetch("/api/device/scan",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({role:role})});
 msg("devMsg",(role?"Victron":"BMS")+"-Suche laeuft...",1);if(devT)clearInterval(devT);var n=0;
 devT=setInterval(function(){gj("/api/device/scan").then(function(d){
   var rows=(d.devices||[]).map(function(v){
     var sel=(v.role==0?d.selected_bms:d.selected_victron);
     var aktiv=!!(sel&&String(sel).toLowerCase()==String(v.mac).toLowerCase());
     return listItem(v.name||"(ohne Name)",
                     v.mac+" \u00b7 "+(v.role?"Victron":"BMS")+" \u00b7 "+sig(v.rssi),
                     aktiv,"Koppeln",function(){devPick(v.role,v.mac)})});
   fillList($("devList"),rows,"noch nichts gefunden");
   if(!d.scanning&&++n>1){clearInterval(devT)}})},1500)}
function devPick(role,mac){send("/api/device/select",{role:role,mac:mac}).then(function(r){msg("devMsg",r.ok?"Gekoppelt":"Fehler",r.ok)})}

var wifiT=null;
function wifiScan(){msg("apMsg","Suche laeuft...",1);if(wifiT)clearInterval(wifiT);var n=0;
 wifiT=setInterval(function(){gj("/api/wifi/scan").then(function(d){
   if(d.error){clearInterval(wifiT);msg("apMsg",d.error,0);return}
   if(d.scanning){if(++n>12){clearInterval(wifiT);msg("apMsg","WLAN-Suche dauert zu lange. Bitte erneut versuchen.",0)}return}
   clearInterval(wifiT);
   var rows=(d.networks||[]).map(function(v){
     return listItem(v.ssid, sig(v.rssi)+(v.open?" \u00b7 offen":""), false,
                     "W\u00e4hlen", function(){wifiPick(v.ssid)})});
   fillList($("wifiList"),rows,"keine Netze")})},1200)}
function wifiPick(ssid){var pw=prompt("Passwort fuer "+ssid+" (leer wenn offen):");if(pw===null)return;
 send("/api/wifi/connect",{ssid:ssid,password:pw}).then(function(r){msg("apMsg",r.ok?"Verbinde mit "+ssid+"...":"Fehler",r.ok);setTimeout(loadNet,4000)})}
function wifiDisconnect(){send("/api/wifi/disconnect",{}).then(function(r){msg("apMsg",r.ok?"Externes WLAN entfernt. Eigener AP bleibt aktiv.":"Fehler",r.ok);setTimeout(loadNet,1000)})}

function setTime(){send("/api/time",{epoch:Math.floor(Date.now()/1000)}).then(function(r){msg("timeMsg",r.ok?"Uhr gestellt: "+new Date().toLocaleString():"Fehler",r.ok)})}

$("historyCard").addEventListener("toggle",function(){if(this.open)loadHistory()});
function openAnchor(){var id=location.hash.slice(1);if(id==="historyCard"||id==="level")$(id).open=true}
window.addEventListener("hashchange",openAnchor);openAnchor();
buildMods();loadCfg();loadNet();loadSys();loadModSt();loadVic();loadTel();
var chLast=null;
var CH_GRUND=["Automatik aus","Keine Werte vom BMS - zur Sicherheit wird geladen","Notladung: Batterie fast leer","Lädt voll auf Wunsch","Regelmäßige Vollladung","Lädt bis zum oberen Ziel","Ladestand im Fenster","Ziel erreicht","Solar liefert, Netzladen wartet","Batterie zu kalt zum Laden","Bereit zur Abfahrt"];
var CH_BEFUND=["","","Ladegerät arbeitet","Verbrauch höher als die Ladeleistung","Batterie voll","Ladegerät lädt nicht - bitte prüfen"];
function chShow(d){chLast=d;var run=d.configured&&d.confirmed;
 $("chSetup").style.display=d.configured?"none":"";$("chTest").style.display=d.configured&&!d.confirmed?"":"none";
 $("chRun").style.display=run?"":"none";$("chRemove").style.display=d.configured?"":"none";$("chOk").style.display=d.test_done?"":"none";
 $("chHead").textContent=!d.configured?"Noch kein Plug eingerichtet":d.wrong_device?"Unter der Adresse antwortet ein anderes Gerät":d.auth?"Der Plug ist passwortgeschützt":!d.online?"Plug nicht erreichbar (Landstrom?)":(d.on?"Ein":"Aus")+", "+Math.round(d.power)+" W";
 $("chInfo").textContent=run?[d.soc===null?"--":Math.round(d.soc)+" %",CH_GRUND[d.reason],CH_BEFUND[d.finding]].filter(Boolean).join(" | "):"--";
 var f=$("chFound");f.textContent="";
 (d.found||[]).forEach(function(x){var r=document.createElement("div");r.className="row";var t=document.createElement("span");t.textContent=x.model+" "+x.host;r.appendChild(t);
  var b=document.createElement("button");b.className="btn";b.textContent=!x.switchable?"nicht geeignet":x.shore?"Ist Landstrom":"Als Ladegerät";b.disabled=!x.switchable;
  var l=document.createElement("button");l.className="btn";l.textContent="Als Landstrom";l.onclick=function(){chAct("shore",x.host)};r.appendChild(l);
  b.onclick=function(){if(x.shore&&!confirm("Dieser Shelly ist als Landstrom eingetragen. Als Ladegerät wird er geschaltet und zählt nicht mehr als Landstrom. Fortfahren?"))return;chAct("assign",x.host,x.shore)};r.appendChild(b);f.appendChild(r)});
 if(document.activeElement!==$("chProfile"))$("chProfile").value=d.profile;
 $("chOwn").style.display=d.profile==4?"":"none";
 if(document.activeElement!==$("chMin"))$("chMin").value=d.min;if(document.activeElement!==$("chMax"))$("chMax").value=d.max;
 $("chFullAuto").textContent=d.full_auto?"Vollladung alle 3 Wochen: ein":"Vollladung alle 3 Wochen: aus";
 $("chFullAuto").onclick=function(){chPut({full_auto:!d.full_auto})};
 $("chFullNow").textContent=d.full_now?"Vollladen abbrechen":"Jetzt voll laden";
 $("chFullNow").onclick=function(){chPut({full_now:!d.full_now})}}
function chLoad(){if($("chargeCard").open)gj("/api/charge").then(chShow).catch(function(){})}
function chAnswer(r){return r.json().then(function(d){if(r.ok){msg("chMsg","",1);chShow(d)}else msg("chMsg","Nicht möglich",0)})}
function chPut(o){send("/api/charge",o).then(chAnswer).catch(function(){msg("chMsg","Nicht möglich",0)})}
function chAct(a,h,l){send("/api/charge/action",{action:a,host:h||"",from_shore:!!l},"POST").then(chAnswer).catch(function(){msg("chMsg","Nicht möglich",0)})}
$("chargeCard").addEventListener("toggle",chLoad);setInterval(chLoad,2000);
setInterval(loadTel,2500);setInterval(loadSys,8000);
</script>
</body></html>
)CFGPAGE";

// Anmeldeseite: erscheint statt des Browser-Passwortdialogs (der im Captive-Portal-Fenster
// fehlt). Schickt das Passwort an /api/login und laedt danach die Konfiguration.
static const char LOGIN_PAGE[] PROGMEM = R"LOGINPAGE(<!doctype html>
<html lang="de"><head><meta charset="utf-8"><meta name="theme-color" content="#f2f2f7" media="(prefers-color-scheme: light)"><meta name="theme-color" content="#0b1424" media="(prefers-color-scheme: dark)"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Caravan Anmeldung</title>
<script src="/i18n.js"></script>
<style>
:root{color-scheme:light dark;--bg:#f2f2f7;--panel:#fff;--surface:#fff;--panel2:#f2f2f7;--field:#f2f2f7;--line:rgba(60,60,67,.14);--txt:#1c1c1e;--ink:#1c1c1e;--muted:#6c6c70;--cyan:#007aff;--blue:#007aff;--tint:#007aff;--green:#248a3d;--amber:#c93400;--red:#d70015;--soft:rgba(52,199,89,.16);--on:#34c759;--off:#e5e5ea;--glass:rgba(242,242,247,.78)}
@media(prefers-color-scheme:dark){:root{--bg:#0f1012;--panel:#1c1c1e;--surface:#1c1c1e;--panel2:#2c2c2e;--field:#2c2c2e;--line:rgba(255,255,255,.12);--txt:#f5f5f7;--ink:#f5f5f7;--muted:#9a9aa1;--cyan:#0a84ff;--blue:#0a84ff;--tint:#0a84ff;--green:#30d158;--amber:#ff9f0a;--red:#ff453a;--soft:rgba(48,209,88,.18);--on:#30d158;--off:#39393d;--glass:rgba(28,28,30,.72)}}
*{box-sizing:border-box}body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;background:var(--bg);color:var(--txt);font-family:-apple-system,BlinkMacSystemFont,"SF Pro Display","Segoe UI",Roboto,Arial,sans-serif}
.box{width:min(92vw,360px);background:var(--panel);border:1px solid var(--line);border-radius:18px;padding:24px}
h1{margin:0 0 4px;font-size:22px;letter-spacing:-.02em}p{margin:0 0 16px;color:var(--muted);font-size:14px}
input{width:100%;min-height:48px;padding:12px;border-radius:12px;border:1px solid var(--line);background:var(--field);color:var(--txt);font-size:16px;margin-bottom:12px}
input:focus{outline:2px solid var(--tint);outline-offset:1px}
button{width:100%;min-height:48px;padding:13px;border:0;border-radius:12px;background:var(--tint);color:#fff;font-size:16px;font-weight:700;transition:transform .12s,filter .12s}
button:active{transform:scale(.97);filter:brightness(.92)}button:focus-visible{outline:2px solid var(--tint);outline-offset:2px}
#m{min-height:20px;color:var(--red);font-size:14px;margin-top:10px}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}

/* Look 3 */
:root{--bg:#eef2f8;--panel:#fff;--field:#f1f5fb;--line:rgba(20,40,80,.10);--txt:#0f1b2e;--muted:#5d6f88;--tint:#0a84ff;--red:#d92d20}
@media(prefers-color-scheme:dark){:root{--bg:#0b1424;--panel:#1c2433;--field:#0b1424;--line:rgba(255,255,255,.08);--txt:#f4f7fc;--muted:#9fb0c8;--red:#ff453a}body{background:radial-gradient(120% 55% at 50% -8%,#17305a 0,#0b1424 62%) fixed}}
.box{border-radius:28px;padding:28px 24px}h1{font-size:26px}input,button{border-radius:16px;min-height:54px}
</style></head><body><div class="box">
<h1>Smart Caravan</h1><p>Einstellungen - bitte anmelden</p>
<input id="pw" type="password" placeholder="Passwort" autocomplete="current-password" autofocus>
<button id="go">Anmelden</button><div id="m"></div></div>
<script>
function $(i){return document.getElementById(i)}
function go(){var b=$("go");b.disabled=true;$("m").textContent="";
fetch("/api/login",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({password:$("pw").value})})
.then(function(r){return r.json().then(function(d){return{ok:r.ok,d:d}})})
.then(function(x){if(x.ok){location.href="/konfig"}else{$("m").textContent=x.d.error||"Anmeldung fehlgeschlagen";b.disabled=false}})
.catch(function(){$("m").textContent="Keine Verbindung";b.disabled=false})}
$("go").onclick=go;$("pw").onkeydown=function(e){if(e.key==="Enter")go()};
</script></body></html>)LOGINPAGE";

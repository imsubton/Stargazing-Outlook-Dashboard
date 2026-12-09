#include "location_server.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>

#include "astro_math.h"
#include "config_manager.h"

namespace {
constexpr char kMdnsHostname[] = "stargazer";

WebServer server(80);
AppState *activeState = nullptr;
LocationSavedCallback savedCallback = nullptr;
bool running = false;
bool routesRegistered = false;
bool pendingCallback = false;
bool otaHasError = false;
char otaErrorMsg[96] = "";

struct TargetSummary {
  uint8_t idx;
  float altNow;
  float maxAlt;
  time_t transit;
  bool transitsTonight;
  bool favorite;
  TargetSuitability suitability;
};

// Keep large buffers & JSON pools off the loopTask stack
TargetSummary apiTargetsScratch[kTargetCount];
UpcomingEvent apiEventsScratch[kMaxUpcomingEvents];
JsonDocument apiJsonDoc;

static const char kDashboardHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en" data-theme="0">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Stargazing Outlook Dashboard</title>
<style>
:root,[data-theme="0"]{--bg:#040814;--card:#0c1426;--border:#21314d;--pill:#16233d;--text:#eef3fa;--muted:#8b9bb4;--gold:#ffcc33;--accent:#38cfff;--good:#1fd168;--goodBg:#092a19;--warn:#ffa726;--warnBg:#332208;--bad:#f25449;--badBg:#361212;}
[data-theme="1"]{--bg:#0d0b09;--card:#191511;--border:#403224;--pill:#292017;--text:#fff3de;--muted:#a38f78;--gold:#ffb833;--accent:#ffd066;--good:#74c94b;--goodBg:#1a2b0d;--warn:#ff9800;--warnBg:#331e05;--bad:#e64a38;--badBg:#33110c;}
[data-theme="2"]{--bg:#030d0a;--card:#0a1c16;--border:#1b3d32;--pill:#112e25;--text:#e2faf0;--muted:#76a392;--gold:#5ef2a5;--accent:#3ee0c0;--good:#2fe87f;--goodBg:#092b19;--warn:#d9d445;--warnBg:#2b2b0a;--bad:#e65a4f;--badBg:#331414;}
[data-theme="3"]{--bg:#000000;--card:#180000;--border:#4a0000;--pill:#2e0000;--text:#cc0000;--muted:#780000;--gold:#ee0000;--accent:#e00000;--good:#990000;--goodBg:#260000;--warn:#aa0000;--warnBg:#200000;--bad:#880000;--badBg:#200000;}
*{box-sizing:border-box}
body{margin:0;padding:14px;background:var(--bg);color:var(--text);font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;}
.wrap{max-width:880px;margin:0 auto;}
header{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:8px;margin-bottom:12px;}
h1{margin:0;font-size:1.3rem;color:var(--gold);}
.meta{font-size:.82rem;color:var(--muted);}
.tabs{display:flex;gap:8px;margin-bottom:14px;}
.tab{flex:1;padding:10px;border-radius:9px;border:1px solid var(--border);background:var(--card);color:var(--muted);font-weight:600;cursor:pointer;text-align:center;}
.tab.active{background:var(--pill);border-color:var(--gold);color:var(--gold);}
.card{background:var(--card);border:1px solid var(--border);border-radius:12px;padding:14px;margin-bottom:12px;}
.card h2{margin:0 0 10px;font-size:.98rem;color:var(--gold);display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap;}
.grid2{display:grid;grid-template-columns:1.35fr 1fr;gap:12px;}
@media(max-width:680px){.grid2{grid-template-columns:1fr;}}
.days{display:flex;gap:6px;overflow-x:auto;padding-bottom:6px;margin-bottom:10px;}
.day-btn{flex:0 0 auto;padding:6px 11px;border-radius:8px;border:1px solid var(--border);background:var(--card);color:var(--muted);font-size:.82rem;cursor:pointer;}
.day-btn.active{background:var(--pill);border-color:var(--accent);color:var(--accent);font-weight:600;}
.hero{display:flex;align-items:center;justify-content:space-between;gap:10px;}
.temp{font-size:2.3rem;font-weight:700;line-height:1;}
.badge{display:inline-block;padding:3px 9px;border-radius:999px;font-size:.75rem;font-weight:700;border:1px solid currentColor;}
.b-clear{background:var(--goodBg);color:var(--good);}
.b-partial{background:var(--warnBg);color:var(--warn);}
.b-overcast{background:var(--badBg);color:var(--bad);}
.stats{display:grid;grid-template-columns:repeat(2,1fr);gap:6px 10px;margin-top:10px;font-size:.84rem;}
.stats span{color:var(--muted);}
.prime-bar{background:var(--pill);border:1px solid var(--gold);border-radius:10px;padding:9px 12px;margin-bottom:12px;font-size:.88rem;color:var(--gold);display:flex;justify-content:space-between;align-items:center;gap:8px;flex-wrap:wrap;}
.moon-box{display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;gap:6px;}
.moon-times{display:flex;gap:14px;font-size:.83rem;color:var(--muted);}
.moon-times strong{color:var(--text);}
.legend{display:flex;gap:12px;font-size:.76rem;color:var(--muted);align-items:center;flex-wrap:wrap;}
.leg-dot{display:inline-block;width:10px;height:3px;border-radius:2px;margin-right:4px;vertical-align:middle;}
.chart-svg{width:100%;height:150px;display:block;}
table{width:100%;border-collapse:collapse;font-size:.84rem;}
th,td{padding:7px 5px;border-bottom:1px solid var(--border);text-align:left;vertical-align:middle;}
th{color:var(--muted);font-weight:600;font-size:.76rem;}
tr:last-child td{border-bottom:none;}
tr.dim-row{opacity:.52;}
tr.hi-row td:first-child{color:var(--good);font-weight:600;}
.pill{display:inline-block;padding:2px 6px;border-radius:6px;font-size:.72rem;background:var(--pill);border:1px solid var(--border);color:var(--accent);white-space:nowrap;}
.pill-good{background:var(--goodBg);border-color:var(--good);color:var(--good);}
.pill-warn{background:var(--warnBg);border-color:var(--warn);color:var(--warn);}
.vis-yes{color:var(--good);font-weight:600;}
.vis-no{color:var(--muted);}
label{display:block;font-size:.85rem;color:var(--muted);margin:10px 0 4px;}
input,select{width:100%;padding:9px 11px;border-radius:8px;border:1px solid var(--border);background:var(--bg);color:var(--text);font-size:.95rem;}
input[type="range"]{padding:4px 0;}
input[type="checkbox"]{width:auto;margin-right:8px;transform:scale(1.15);}
.row-inline{display:flex;gap:10px;align-items:center;flex-wrap:wrap;margin-top:10px;}
.btn{width:100%;margin-top:14px;padding:11px;border-radius:8px;border:1px solid var(--accent);background:var(--pill);color:var(--text);font-size:.96rem;font-weight:600;cursor:pointer;}
.btn-sm{padding:6px 12px;border-radius:7px;border:1px solid var(--border);background:var(--pill);color:var(--accent);font-size:.82rem;cursor:pointer;text-decoration:none;display:inline-block;}
.banner{padding:9px 12px;border-radius:8px;margin-bottom:10px;font-size:.86rem;display:none;}
.banner.ok{display:block;background:var(--goodBg);border:1px solid var(--good);color:var(--good);}
.banner.err{display:block;background:var(--badBg);border:1px solid var(--bad);color:var(--bad);}
.hidden{display:none;}
.prog{width:100%;height:10px;background:var(--bg);border:1px solid var(--border);border-radius:99px;overflow:hidden;margin-top:8px;display:none;}
.prog-bar{height:100%;width:0%;background:var(--good);transition:width .15s;}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div>
      <h1>Stargazing Outlook</h1>
      <div class="meta" id="metaLine">Connecting...</div>
    </div>
    <button class="btn-sm" onclick="loadStatus()">Refresh</button>
  </header>

  <div class="tabs">
    <button class="tab active" id="tabDash" onclick="showTab('dash')">Live Dashboard</button>
    <button class="tab" id="tabCfg" onclick="showTab('cfg')">Settings, Backup &amp; OTA</button>
  </div>

  <div id="viewDash">
    <div id="setupHint" class="banner ok hidden">Set your Latitude &amp; Longitude in the Settings tab to load local weather and sky visibility.</div>
    <div class="days" id="dayPills"></div>

    <div class="grid2">
      <div class="card">
        <h2><span id="nightTitle">Tonight</span><span id="skyBadge" class="badge b-partial">--</span></h2>
        <div class="hero">
          <div class="temp" id="heroTemp">--</div>
          <div style="text-align:right;font-size:.84rem">
            <div id="subTemp" style="color:var(--accent)">--</div>
            <div id="subHum" style="color:var(--muted)">--</div>
          </div>
        </div>
        <div class="stats">
          <div><span>Clouds: </span><strong id="stCloud">--</strong></div>
          <div><span>Wind: </span><strong id="stWind">--</strong></div>
          <div><span>Dew Spread: </span><strong id="stDew">--</strong> <span id="dewBadge" class="badge b-overcast hidden">DEW RISK</span></div>
          <div><span>Sun: </span><strong id="stSun">--</strong></div>
          <div style="grid-column:span 2"><span>True Dark (-18&deg;): </span><strong id="stTrueDark" style="color:var(--accent)">--</strong></div>
        </div>
      </div>

      <div class="card moon-box">
        <h2 style="width:100%"><span>Lunar Phase</span><span id="moonPct" style="color:var(--muted);font-size:.85rem">--</span></h2>
        <svg id="moonSvg" width="66" height="66" viewBox="0 0 68 68"></svg>
        <div id="moonName" style="font-weight:600;color:var(--gold)">--</div>
        <div class="moon-times">
          <div>Rise: <strong id="stMoonrise">--</strong></div>
          <div>Set: <strong id="stMoonset">--</strong></div>
        </div>
      </div>
    </div>

    <div id="primeBar" class="prime-bar hidden">
      <span id="primeText">Prime Target Tonight: --</span>
      <span id="bortleTag" class="pill">Bortle 5</span>
    </div>

    <div class="card">
      <h2>
        <span>Nightly Clouds &amp; Sun / Moon Altitude</span>
        <span class="legend">
          <span><i class="leg-dot" style="background:var(--good)"></i>Clouds</span>
          <span><i class="leg-dot" style="background:var(--warn)"></i>Sun Alt</span>
          <span><i class="leg-dot" style="background:var(--accent)"></i>Moon Alt</span>
        </span>
      </h2>
      <svg id="nightChart" class="chart-svg" viewBox="0 0 600 150" preserveAspectRatio="none"></svg>
    </div>

    <div class="grid2">
      <div class="card">
        <h2><span>Top Visible Targets (&ge;15&deg;)</span><span id="tgtCount" style="font-size:.78rem;color:var(--muted)"></span></h2>
        <table>
          <thead><tr><th>Target</th><th>Filter / Gear</th><th>Peak</th><th>Transit</th></tr></thead>
          <tbody id="targetRows"><tr><td colspan="4" style="color:var(--muted)">Loading...</td></tr></tbody>
        </table>
      </div>

      <div class="card">
        <h2><span>Upcoming Celestial Events</span></h2>
        <div id="dynAlert" class="banner ok hidden"></div>
        <table>
          <thead><tr><th>Event</th><th>Date</th><th>Region</th><th>Local</th></tr></thead>
          <tbody id="eventRows"><tr><td colspan="4" style="color:var(--muted)">Loading...</td></tr></tbody>
        </table>
      </div>
    </div>
  </div>

  <div id="viewCfg" class="hidden">
    <div class="card">
      <h2>Location, Sky, Display &amp; Auto-Night Settings</h2>
      <div id="saveBanner" class="banner"></div>
      <form id="cfgForm">
        <div class="grid2">
          <div>
            <label for="lat">Latitude (-90 to 90)</label>
            <input id="lat" name="lat" type="number" step="any" min="-90" max="90" required>
          </div>
          <div>
            <label for="lon">Longitude (-180 to 180)</label>
            <input id="lon" name="lon" type="number" step="any" min="-180" max="180" required>
          </div>
        </div>
        <div class="grid2">
          <div>
            <label for="utc">UTC Offset (hours, -12 to +14)</label>
            <input id="utc" name="utc" type="number" step="0.25" min="-12" max="14" required>
          </div>
          <div>
            <label for="bortle">Bortle Sky Class (1 = Darkest, 9 = Inner City)</label>
            <select id="bortle" name="bortle">
              <option value="1">Bortle 1 — Excellent Dark Sky</option>
              <option value="2">Bortle 2 — Typical Truly Dark</option>
              <option value="3">Bortle 3 — Rural Sky</option>
              <option value="4">Bortle 4 — Rural / Suburban Transition</option>
              <option value="5">Bortle 5 — Suburban Sky</option>
              <option value="6">Bortle 6 — Bright Suburban</option>
              <option value="7">Bortle 7 — Suburban / Urban Transition</option>
              <option value="8">Bortle 8 — City Sky</option>
              <option value="9">Bortle 9 — Inner-City Sky</option>
            </select>
          </div>
        </div>
        <div class="grid2">
          <div>
            <label for="unit">Temperature &amp; Wind Units</label>
            <select id="unit" name="unit">
              <option value="F">Fahrenheit (&deg;F, mph)</option>
              <option value="C">Celsius (&deg;C, km/h)</option>
            </select>
          </div>
          <div>
            <label for="use24h">Time Format</label>
            <select id="use24h" name="use24h">
              <option value="0">12-Hour (e.g., 6:30p)</option>
              <option value="1">24-Hour (e.g., 18:30)</option>
            </select>
          </div>
        </div>
        <label for="themeId">Color Theme</label>
        <select id="themeId" name="themeId" onchange="document.documentElement.setAttribute('data-theme',this.value)">
          <option value="0">Deep Space (Navy / Cyan)</option>
          <option value="1">Astro Amber (Charcoal / Gold)</option>
          <option value="2">Emerald Scope (Slate / Mint)</option>
          <option value="3">Night Vision Red (Dark Adaptation)</option>
        </select>
        <label for="blPct">Backlight Brightness: <strong id="blVal">80%</strong></label>
        <input id="blPct" name="blPct" type="range" min="15" max="100" step="5" value="80" oninput="document.getElementById('blVal').textContent=this.value+'%'">
        <label style="display:flex;align-items:center;margin-top:12px;color:var(--text)">
          <input id="autoNV" name="autoNV" type="checkbox" value="1">
          Auto-Night Vision Red between local Sunset &amp; Sunrise (BOOT button overrides)
        </label>
        <label for="events">Optional Events JSON URL (HTTPS)</label>
        <input id="events" name="events" type="url" placeholder="https://...">
        <button class="btn" type="submit">Save &amp; Apply Immediately</button>
      </form>
    </div>

    <div class="grid2">
      <div class="card">
        <h2>Config Backup &amp; Restore</h2>
        <div id="cfgIoBanner" class="banner"></div>
        <p style="font-size:.84rem;color:var(--muted);margin-top:0">Export or restore all saved coordinates, Bortle class, display settings, and favorite targets as JSON.</p>
        <div class="row-inline">
          <a class="btn-sm" href="/api/config/export" download="stargazer-config.json">Export Config JSON</a>
        </div>
        <label for="importFile">Restore from JSON file</label>
        <input id="importFile" type="file" accept=".json,application/json">
        <button class="btn" type="button" onclick="importConfig()">Restore Backup JSON</button>
      </div>

      <div class="card">
        <h2>OTA Firmware Update (/update)</h2>
        <div id="otaBanner" class="banner"></div>
        <p style="font-size:.84rem;color:var(--muted);margin-top:0">Flash a compiled <code>firmware.bin</code> over Wi-Fi without connecting USB. Do not unplug during upload.</p>
        <label for="otaFile">Select firmware .bin file</label>
        <input id="otaFile" type="file" accept=".bin,application/octet-stream">
        <div class="prog" id="otaProg"><div class="prog-bar" id="otaBar"></div></div>
        <button class="btn" type="button" onclick="uploadOta()">Upload &amp; Flash Firmware</button>
      </div>
    </div>
  </div>
</div>

<script>
let stateData=null,selectedDay=0,formInitialized=false;
function showTab(t){
  document.getElementById('viewDash').classList.toggle('hidden',t!=='dash');
  document.getElementById('viewCfg').classList.toggle('hidden',t!=='cfg');
  document.getElementById('tabDash').classList.toggle('active',t==='dash');
  document.getElementById('tabCfg').classList.toggle('active',t==='cfg');
}
function fmtTemp(c,useF){return (c===null||c===undefined||isNaN(c))?'--':Math.round(useF?(c*9/5+32):c)+'&deg;'+(useF?'F':'C');}
function fmtDelta(c,useF){return (c===null||c===undefined||isNaN(c))?'--':'+'+(useF?(c*9/5):c).toFixed(1)+'&deg;'+(useF?'F':'C');}
function fmtWind(k,useF){return (k===null||k===undefined||isNaN(k))?'--':Math.round(useF?(k*0.621371):k)+' '+(useF?'mph':'km/h');}
function renderMoonSvg(phase,illum){
  const r=26,cx=34,cy=34;
  if(illum<3){
    return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="var(--card)" stroke="var(--muted)" stroke-width="1.5"/>`;
  }
  const cosP=Math.cos(phase*2*Math.PI);
  const rx=Math.max(0.5,Math.abs(cosP)*r);
  const waxing=phase<0.5;
  const outerSweep=waxing?1:0;
  const innerSweep=(waxing?(cosP>0?0:1):(cosP>0?1:0));
  const d=`M ${cx} ${cy-r} A ${r} ${r} 0 0 ${outerSweep} ${cx} ${cy+r} A ${rx.toFixed(2)} ${r} 0 0 ${innerSweep} ${cx} ${cy-r} Z`;
  return `<circle cx="${cx}" cy="${cy}" r="${r}" fill="var(--pill)" stroke="var(--border)" stroke-width="1"/>`+
         `<path d="${d}" fill="var(--gold)"/>`;
}
function renderNightChart(bins,useF){
  const svg=document.getElementById('nightChart');
  if(!bins||!bins.length){svg.innerHTML='';return;}
  const W=600,padL=12,padR=12,topY=10,botY=122,H=botY-topY,n=bins.length;
  const plotW=W-padL-padR,colW=plotW/n;
  const altToY=(deg)=>{const c=Math.max(-60,Math.min(80,deg));return botY-((c+60)/140)*H;};
  const horizonY=altToY(0);
  let out='';
  const sunPts=[],moonPts=[],moonDots=[];
  for(let i=0;i<n;i++){
    const b=bins[i];
    const x=padL+i*colW+2,bw=Math.max(6,colW-4),cx=x+bw/2;
    const bh=Math.max(3,(b.cloud/100)*(H-4));
    const col=b.cloud<=25?'var(--good)':(b.cloud<=65?'var(--warnBg)':'var(--border)');
    const tip=`${b.time}: Cloud ${b.cloud}%, Temp ${b.tempC!==undefined?Math.round(useF?b.tempC*9/5+32:b.tempC)+(useF?'F':'C'):'--'}, Sun ${b.sunAlt}°, Moon ${b.moonAlt}°`;
    out+=`<rect x="${x.toFixed(1)}" y="${(botY-bh).toFixed(1)}" width="${bw.toFixed(1)}" height="${bh.toFixed(1)}" rx="3" fill="${col}" opacity="0.9"><title>${tip}</title></rect>`;
    const sy=altToY(b.sunAlt||0),my=altToY(b.moonAlt||0);
    sunPts.push(`${cx.toFixed(1)},${sy.toFixed(1)}`);
    moonPts.push(`${cx.toFixed(1)},${my.toFixed(1)}`);
    if((b.moonAlt||0)>=0)moonDots.push(`<circle cx="${cx.toFixed(1)}" cy="${my.toFixed(1)}" r="3.2" fill="var(--accent)"/>`);
  }
  out+=`<line x1="${padL}" y1="${botY}" x2="${W-padR}" y2="${botY}" stroke="var(--border)" stroke-width="1"/>`;
  out+=`<line x1="${padL}" y1="${horizonY.toFixed(1)}" x2="${W-padR}" y2="${horizonY.toFixed(1)}" stroke="var(--muted)" stroke-width="1" stroke-dasharray="4 4"/>`;
  out+=`<text x="${W-padR}" y="${(horizonY-3).toFixed(1)}" text-anchor="end" fill="var(--muted)" font-size="10">0&deg; horizon</text>`;
  if(sunPts.length>1){
    out+=`<polyline fill="none" stroke="var(--warn)" stroke-width="2.4" stroke-linejoin="round" points="${sunPts.join(' ')}"/>`;
    out+=`<polyline fill="none" stroke="var(--accent)" stroke-width="2.4" stroke-linejoin="round" points="${moonPts.join(' ')}"/>`;
  }
  out+=moonDots.join('');
  const stride=n>10?2:1;
  for(let i=0;i<n;i+=stride){
    const cx=padL+i*colW+colW/2;
    out+=`<text x="${cx.toFixed(1)}" y="142" text-anchor="middle" fill="var(--muted)" font-size="11">${bins[i].h}</text>`;
  }
  svg.innerHTML=out;
}
function renderDashboard(){
  if(!stateData)return;
  const s=stateData.settings,w=stateData.weather,useF=s.useFahrenheit;
  const effTheme=s.nightVision?3:s.themeId;
  document.documentElement.setAttribute('data-theme',String(effTheme));
  document.getElementById('metaLine').textContent=`${stateData.ssid||'Offline'} • ${stateData.ip||''} • Local ${stateData.date?stateData.date+' ':''}${stateData.time||'--:--:--'} • Bortle ${s.bortleClass}`;
  document.getElementById('setupHint').classList.toggle('hidden',!!stateData.configured);
  document.getElementById('bortleTag').textContent=`Bortle ${s.bortleClass}`;

  const nights=(w&&w.nights)?w.nights:[];
  if(selectedDay>=nights.length)selectedDay=0;
  const pills=document.getElementById('dayPills');
  pills.innerHTML=nights.map((n,i)=>`<button class="day-btn ${i===selectedDay?'active':''}" onclick="selectedDay=${i};renderDashboard()">${i===0?'Tonight':n.date}</button>`).join('');

  const primeBar=document.getElementById('primeBar');
  if(nights.length>0){
    const n=nights[selectedDay];
    document.getElementById('nightTitle').textContent=selectedDay===0?`Tonight (${n.date})`:n.date;
    const badge=document.getElementById('skyBadge');
    badge.textContent=n.rating;
    badge.className='badge '+(n.rating==='CLEAR'?'b-clear':(n.rating==='PARTIAL'?'b-partial':'b-overcast'));
    const heroC=(selectedDay===0&&w.currentTempC!==null)?w.currentTempC:n.lowTempC;
    document.getElementById('heroTemp').innerHTML=fmtTemp(heroC,useF);
    document.getElementById('subTemp').innerHTML=selectedDay===0?`Low ${fmtTemp(n.lowTempC,useF)}`:`Night Low (Avg ${fmtTemp(n.avgTempC,useF)})`;
    document.getElementById('subHum').textContent=(selectedDay===0&&w.humidity!==null)?`Humidity ${Math.round(w.humidity)}%`:`Avg Cloud ${n.avgCloud}%`;
    document.getElementById('stCloud').textContent=n.avgCloud+'%';
    document.getElementById('stWind').textContent=fmtWind(n.avgWindKmh,useF);
    document.getElementById('stDew').innerHTML=fmtDelta(n.minDewSpreadC,useF);
    document.getElementById('dewBadge').classList.toggle('hidden',!n.dewRisk);
    document.getElementById('stSun').textContent=`${n.sunset||'--'} - ${n.sunrise||'--'}`;
    document.getElementById('stTrueDark').textContent=(n.astroDusk&&n.astroDawn&&n.astroDusk!=='--')?`${n.astroDusk} - ${n.astroDawn}`:'No True Dark (-18°)';
    document.getElementById('moonSvg').innerHTML=renderMoonSvg(n.moonPhase,n.moonIllum);
    document.getElementById('moonPct').textContent=Math.round(n.moonIllum)+'%';
    document.getElementById('moonName').textContent=n.moonName;
    document.getElementById('stMoonrise').textContent=n.moonrise||'--';
    document.getElementById('stMoonset').textContent=n.moonset||'--';
    if(n.primeTarget&&n.primeTarget.name){
      const p=n.primeTarget;
      document.getElementById('primeText').textContent=`${p.favorite?'★ ':''}Prime Target: ${p.name} (${p.catalog}) — ${p.altDeg}° alt @ ${p.peak}`;
      primeBar.classList.remove('hidden');
    }else{
      primeBar.classList.add('hidden');
    }
    renderNightChart(n.bins,useF);
  } else {
    primeBar.classList.add('hidden');
    if(stateData.moon){
      document.getElementById('moonSvg').innerHTML=renderMoonSvg(stateData.moon.phase,stateData.moon.illumination);
      document.getElementById('moonPct').textContent=Math.round(stateData.moon.illumination)+'%';
      document.getElementById('moonName').textContent=stateData.moon.name;
    }
  }

  const tgts=stateData.targets||[];
  document.getElementById('tgtCount').textContent=`${tgts.length} shown`;
  document.getElementById('targetRows').innerHTML=tgts.length
    ? tgts.map(t=>{
        const rowCls=t.suitability==='dimmed'?'dim-row':(t.suitability==='highlight'?'hi-row':'');
        const catCls=t.suitability==='dimmed'?'pill pill-warn':(t.suitability==='highlight'?'pill pill-good':'pill');
        return `<tr class="${rowCls}"><td>${t.favorite?'&#9733; ':''}${t.name} <span class="pill">${t.catalog}</span></td><td><span class="${catCls}">${t.category}</span> <span style="font-size:.73rem;color:var(--muted)">B&le;${t.maxBortle}</span></td><td>${t.maxAlt.toFixed(0)}&deg;</td><td>${t.transitsTonight?t.peak:'--'}</td></tr>`;
      }).join('')
    : `<tr><td colspan="4" style="color:var(--muted)">No targets above 15&deg; tonight</td></tr>`;

  const dyn=stateData.dynamicEvent;
  const dynEl=document.getElementById('dynAlert');
  if(dyn&&dyn.valid){dynEl.textContent=`Comet / Alert: ${dyn.name} in ${dyn.days} days`;dynEl.classList.remove('hidden');}
  else{dynEl.classList.add('hidden');}

  const evs=stateData.events||[];
  document.getElementById('eventRows').innerHTML=evs.map(e=>`<tr><td>${e.name}</td><td>${e.date}</td><td><span class="pill">${e.region}</span></td><td class="${e.visible?'vis-yes':'vis-no'}">${e.visible?'Visible':'Not local'}</td></tr>`).join('');
}
async function loadStatus(){
  try{
    const r=await fetch('/api/status',{cache:'no-store'});
    stateData=await r.json();
    if(!formInitialized&&stateData.settings){
      const s=stateData.settings;
      document.getElementById('lat').value=Number(s.lat).toFixed(5);
      document.getElementById('lon').value=Number(s.lon).toFixed(5);
      document.getElementById('utc').value=Number(s.utc).toFixed(2);
      document.getElementById('bortle').value=String(s.bortleClass||5);
      document.getElementById('unit').value=s.useFahrenheit?'F':'C';
      document.getElementById('use24h').value=s.use24Hour?'1':'0';
      document.getElementById('themeId').value=String(s.themeId);
      document.getElementById('blPct').value=String(s.backlightPct||80);
      document.getElementById('blVal').textContent=(s.backlightPct||80)+'%';
      document.getElementById('autoNV').checked=!!s.autoNightMode;
      document.getElementById('events').value=s.eventsUrl||'';
      formInitialized=true;
    }
    renderDashboard();
  }catch(e){
    document.getElementById('metaLine').textContent='Connection lost — retrying...';
  }
}
document.getElementById('cfgForm').addEventListener('submit',async(ev)=>{
  ev.preventDefault();
  const b=document.getElementById('saveBanner');
  b.className='banner';b.textContent='';
  try{
    const fd=new FormData(ev.target);
    fd.set('autoNV',document.getElementById('autoNV').checked?'1':'0');
    const body=new URLSearchParams(fd);
    const r=await fetch('/save',{method:'POST',headers:{'Accept':'application/json'},body});
    const res=await r.json();
    if(r.ok&&res.ok){
      b.className='banner ok';
      b.textContent='Saved! Refreshing weather, astronomy & display...';
      formInitialized=false;
      setTimeout(loadStatus,1800);
    }else{
      b.className='banner err';
      b.textContent=res.error||'Invalid settings.';
    }
  }catch(e){
    b.className='banner err';
    b.textContent='Failed to save settings.';
  }
});
async function importConfig(){
  const inp=document.getElementById('importFile');
  const b=document.getElementById('cfgIoBanner');
  b.className='banner';b.textContent='';
  if(!inp.files||!inp.files.length){b.className='banner err';b.textContent='Select a JSON backup file first.';return;}
  try{
    const txt=await inp.files[0].text();
    const r=await fetch('/api/config/import',{method:'POST',headers:{'Content-Type':'application/json'},body:txt});
    const res=await r.json();
    if(r.ok&&res.ok){
      b.className='banner ok';
      b.textContent='Backup restored! Refreshing dashboard...';
      formInitialized=false;
      setTimeout(loadStatus,1800);
    }else{
      b.className='banner err';
      b.textContent=res.error||'Invalid backup JSON.';
    }
  }catch(e){
    b.className='banner err';
    b.textContent='Failed to import config.';
  }
}
function uploadOta(){
  const inp=document.getElementById('otaFile');
  const b=document.getElementById('otaBanner');
  const prog=document.getElementById('otaProg'),bar=document.getElementById('otaBar');
  b.className='banner';b.textContent='';
  if(!inp.files||!inp.files.length){b.className='banner err';b.textContent='Select a .bin firmware file first.';return;}
  const fd=new FormData();
  fd.append('firmware',inp.files[0]);
  const xhr=new XMLHttpRequest();
  prog.style.display='block';bar.style.width='0%';
  xhr.upload.onprogress=(e)=>{if(e.lengthComputable)bar.style.width=Math.round((e.loaded/e.total)*100)+'%';};
  xhr.onload=()=>{
    if(xhr.status===200){
      bar.style.width='100%';
      b.className='banner ok';
      b.textContent='Firmware flashed! Device is rebooting...';
      setTimeout(()=>location.reload(),8000);
    }else{
      b.className='banner err';
      b.textContent='OTA failed: '+xhr.responseText;
    }
  };
  xhr.onerror=()=>{b.className='banner err';b.textContent='Upload interrupted.';};
  xhr.open('POST','/update',true);
  xhr.send(fd);
}
loadStatus();
setInterval(loadStatus,30000);
</script>
</body>
</html>)rawliteral";

bool parseFloatInRange(const String &raw, float minVal, float maxVal, float &out) {
  String trimmed = raw;
  trimmed.trim();
  if (trimmed.isEmpty()) return false;
  char *end = nullptr;
  const float value = strtof(trimmed.c_str(), &end);
  if (end == trimmed.c_str() || *end != '\0' || !isfinite(value)) return false;
  if (value < minVal || value > maxVal) return false;
  out = value;
  return true;
}

const char *skyRatingStr(uint8_t cloudPct, float minDewSpreadC) {
  if (cloudPct <= 25 && (!isfinite(minDewSpreadC) || minDewSpreadC >= kDewRiskThresholdC)) {
    return "CLEAR";
  }
  if (cloudPct <= 65) return "PARTIAL";
  return "OVERCAST";
}

const char *suitabilityStr(TargetSuitability s) {
  switch (s) {
    case TargetSuitability::Highlight: return "highlight";
    case TargetSuitability::Dimmed:    return "dimmed";
    default:                           return "good";
  }
}

void handleRoot() {
  server.sendHeader("Connection", "close");
  server.send_P(200, "text/html", kDashboardHtml);
}

void handleApiStatus() {
  if (!activeState) {
    server.send(500, "application/json", "{\"error\":\"unavailable\"}");
    return;
  }

  apiJsonDoc.clear();
  const AppState &st = *activeState;
  const time_t now = time(nullptr);
  const bool use24 = st.settings.use24Hour;

  apiJsonDoc["configured"] = st.locationConfigured;
  apiJsonDoc["ssid"] = WiFi.SSID();
  apiJsonDoc["ip"] = WiFi.localIP().toString();
  char timeStr[16];
  char dateStr[16];
  astroFormatClock(now, use24, timeStr, sizeof(timeStr));
  astroFormatLocalTime(now, dateStr, sizeof(dateStr), "%a %b %d");
  apiJsonDoc["time"] = timeStr;
  apiJsonDoc["date"] = dateStr;

  JsonObject cfg = apiJsonDoc["settings"].to<JsonObject>();
  cfg["lat"] = st.settings.latitude;
  cfg["lon"] = st.settings.longitude;
  cfg["utc"] = st.settings.utcOffsetHours;
  cfg["bortleClass"] = st.settings.bortleClass;
  cfg["useFahrenheit"] = st.settings.useFahrenheit;
  cfg["use24Hour"] = use24;
  cfg["themeId"] = st.settings.themeId;
  cfg["backlightPct"] = st.settings.backlightPct;
  cfg["autoNightMode"] = st.settings.autoNightMode;
  cfg["nightVision"] = st.nightVision;
  cfg["eventsUrl"] = st.settings.eventsUrl;

  const double nowPhase = astroMoonPhase(now);
  const float nowMoonIllum = astroMoonIllumination(now);
  JsonObject moon = apiJsonDoc["moon"].to<JsonObject>();
  moon["phase"] = nowPhase;
  moon["illumination"] = nowMoonIllum;
  moon["name"] = astroMoonPhaseName(nowPhase);

  JsonObject wObj = apiJsonDoc["weather"].to<JsonObject>();
  wObj["valid"] = st.weather.valid;
  if (isfinite(st.weather.currentTemperatureC)) {
    wObj["currentTempC"] = st.weather.currentTemperatureC;
  } else {
    wObj["currentTempC"] = nullptr;
  }
  if (isfinite(st.weather.currentFeelsLikeC)) {
    wObj["feelsLikeC"] = st.weather.currentFeelsLikeC;
  } else {
    wObj["feelsLikeC"] = nullptr;
  }
  if (isfinite(st.weather.currentHumidityPercent)) {
    wObj["humidity"] = st.weather.currentHumidityPercent;
  } else {
    wObj["humidity"] = nullptr;
  }

  JsonArray nightsArr = wObj["nights"].to<JsonArray>();
  const uint8_t baseIdx = astroActiveNightIndex(st.weather, now);
  for (uint8_t d = baseIdx; d < st.weather.nightCount && d < kForecastDays; ++d) {
    const NightForecast &n = st.weather.nights[d];
    if (!n.valid) continue;
    JsonObject nObj = nightsArr.add<JsonObject>();
    char dateBuf[16], setBuf[12], riseBuf[12], duskBuf[12], dawnBuf[12], mrBuf[12], msBuf[12];
    astroFormatLocalTime(n.sunset, dateBuf, sizeof(dateBuf), "%a %b %d");
    astroFormatShortTime(n.sunset, use24, setBuf, sizeof(setBuf));
    astroFormatShortTime(n.sunrise, use24, riseBuf, sizeof(riseBuf));
    astroFormatShortTime(n.astroDusk, use24, duskBuf, sizeof(duskBuf));
    astroFormatShortTime(n.astroDawn, use24, dawnBuf, sizeof(dawnBuf));
    astroFormatShortTime(n.moonrise, use24, mrBuf, sizeof(mrBuf));
    astroFormatShortTime(n.moonset, use24, msBuf, sizeof(msBuf));
    nObj["date"] = dateBuf;
    nObj["sunset"] = setBuf;
    nObj["sunrise"] = riseBuf;
    nObj["astroDusk"] = duskBuf;
    nObj["astroDawn"] = dawnBuf;
    nObj["moonrise"] = mrBuf;
    nObj["moonset"] = msBuf;
    if (isfinite(n.lowTempC)) nObj["lowTempC"] = n.lowTempC;
    if (isfinite(n.avgTempC)) nObj["avgTempC"] = n.avgTempC;
    nObj["avgCloud"] = n.avgCloudPercent;
    if (isfinite(n.minDewSpreadC)) {
      nObj["minDewSpreadC"] = n.minDewSpreadC;
      nObj["dewRisk"] = (n.minDewSpreadC < kDewRiskThresholdC);
    } else {
      nObj["dewRisk"] = false;
    }
    if (isfinite(n.avgWindKmh)) nObj["avgWindKmh"] = n.avgWindKmh;
    nObj["rating"] = skyRatingStr(n.avgCloudPercent, n.minDewSpreadC);

    const time_t mTs = n.midpointUtc > 0 ? n.midpointUtc : now;
    const double mPhase = astroMoonPhase(mTs);
    nObj["moonPhase"] = mPhase;
    nObj["moonIllum"] = astroMoonIllumination(mTs);
    nObj["moonName"] = astroMoonPhaseName(mPhase);

    if (n.primeTargetIndex >= 0 && n.primeTargetIndex < kTargetCount) {
      const CelestialTarget &pt = astroTarget(static_cast<uint8_t>(n.primeTargetIndex));
      JsonObject pObj = nObj["primeTarget"].to<JsonObject>();
      char pkBuf[12];
      astroFormatShortTime(n.primeTargetPeakTime, use24, pkBuf, sizeof(pkBuf));
      pObj["name"] = pt.name;
      pObj["catalog"] = pt.catalog;
      pObj["altDeg"] = n.primeTargetAltDeg;
      pObj["peak"] = pkBuf;
      pObj["favorite"] = (st.favoriteMask & (1ULL << n.primeTargetIndex)) != 0;
    }

    JsonArray binsArr = nObj["bins"].to<JsonArray>();
    for (uint8_t b = 0; b < n.binCount && b < kMaxNightHours; ++b) {
      JsonObject bObj = binsArr.add<JsonObject>();
      char hrBuf[8], tBuf[12];
      astroFormatHourAxis(n.binTime[b], use24, hrBuf, sizeof(hrBuf));
      astroFormatShortTime(n.binTime[b], use24, tBuf, sizeof(tBuf));
      bObj["h"] = hrBuf;
      bObj["time"] = tBuf;
      bObj["cloud"] = n.binCloudPercent[b];
      bObj["sunAlt"] = n.binSunAltDeg[b];
      bObj["moonAlt"] = n.binMoonAltDeg[b];
      if (isfinite(n.binTempC[b])) bObj["tempC"] = n.binTempC[b];
      if (isfinite(n.binWindKmh[b])) bObj["windKmh"] = n.binWindKmh[b];
    }
  }

  // Top visible targets (>= 15 deg tonight), tagged with category/Bortle/suitability
  uint8_t visCount = 0;
  const time_t sunset = astroTonightSunset(st.weather, now);
  const time_t sunrise = astroTonightSunrise(st.weather, now);

  for (uint8_t i = 0; i < kTargetCount; ++i) {
    float ra = 0.0f, dec = 0.0f;
    astroTargetCoordinates(i, now, ra, dec);
    const float maxAlt = astroMaxAltitudeTonight(
        st.weather, now, st.settings.latitude, st.settings.longitude, ra, dec);
    if (st.locationConfigured && maxAlt < kMinTargetAltitudeDeg) continue;
    const float altNow =
        astroAltitudeDegrees(now, st.settings.latitude, st.settings.longitude, ra, dec);
    const time_t transitStart = (sunset > 0 && now < sunset) ? sunset : now;
    const time_t transit = astroNextTransit(transitStart, st.settings.longitude, ra);
    const bool transits =
        sunset > 0 && sunrise > sunset && transit >= sunset && transit <= sunrise;
    const bool fav = (st.favoriteMask & (1ULL << i)) != 0;
    const TargetSuitability suit =
        astroTargetSuitability(astroTarget(i), st.settings.bortleClass, nowMoonIllum);
    apiTargetsScratch[visCount++] = {i, altNow, maxAlt, transit, transits, fav, suit};
  }
  for (uint8_t i = 0; i < visCount; ++i) {
    for (uint8_t j = i + 1; j < visCount; ++j) {
      const bool swapNeeded =
          (apiTargetsScratch[j].favorite != apiTargetsScratch[i].favorite)
              ? apiTargetsScratch[j].favorite
              : ((apiTargetsScratch[j].suitability != apiTargetsScratch[i].suitability)
                     ? (static_cast<uint8_t>(apiTargetsScratch[j].suitability) <
                        static_cast<uint8_t>(apiTargetsScratch[i].suitability))
                     : (apiTargetsScratch[j].maxAlt > apiTargetsScratch[i].maxAlt));
      if (swapNeeded) {
        const TargetSummary tmp = apiTargetsScratch[i];
        apiTargetsScratch[i] = apiTargetsScratch[j];
        apiTargetsScratch[j] = tmp;
      }
    }
  }

  JsonArray tgtsArr = apiJsonDoc["targets"].to<JsonArray>();
  const uint8_t maxTgts = min(visCount, static_cast<uint8_t>(14));
  for (uint8_t i = 0; i < maxTgts; ++i) {
    const TargetSummary &ts = apiTargetsScratch[i];
    const CelestialTarget &t = astroTarget(ts.idx);
    JsonObject tObj = tgtsArr.add<JsonObject>();
    tObj["name"] = t.name;
    tObj["catalog"] = t.catalog;
    tObj["category"] = astroCategoryLabel(t.category);
    tObj["maxBortle"] = t.maxBortle;
    tObj["suitability"] = suitabilityStr(ts.suitability);
    tObj["altNow"] = ts.altNow;
    tObj["maxAlt"] = ts.maxAlt;
    char peakBuf[12] = "--";
    if (ts.transitsTonight) {
      astroFormatShortTime(ts.transit, use24, peakBuf, sizeof(peakBuf));
    }
    tObj["peak"] = peakBuf;
    tObj["transitsTonight"] = ts.transitsTonight;
    tObj["favorite"] = ts.favorite;
  }

  // Upcoming celestial events
  const uint8_t evCount = astroBuildUpcomingEvents(
      now, st.settings, st.locationConfigured, apiEventsScratch, kMaxUpcomingEvents);
  JsonArray evArr = apiJsonDoc["events"].to<JsonArray>();
  const uint8_t maxEvs = min(evCount, static_cast<uint8_t>(10));
  for (uint8_t i = 0; i < maxEvs; ++i) {
    const UpcomingEvent &ev = apiEventsScratch[i];
    JsonObject eObj = evArr.add<JsonObject>();
    char dBuf[12];
    astroFormatLocalTime(ev.timestamp, dBuf, sizeof(dBuf), "%b %d");
    eObj["name"] = ev.name;
    eObj["date"] = dBuf;
    eObj["days"] = astroDaysUntil(ev.timestamp, now);
    eObj["shower"] = ev.shower;
    eObj["zhr"] = ev.zhr;
    eObj["region"] = ev.regionTag;
    eObj["visible"] = ev.visibleFromUser;
  }

  JsonObject dynObj = apiJsonDoc["dynamicEvent"].to<JsonObject>();
  dynObj["valid"] = st.dynamicEvent.valid;
  if (st.dynamicEvent.valid) {
    dynObj["name"] = st.dynamicEvent.name;
    dynObj["days"] = astroDaysUntil(st.dynamicEvent.timestamp, now);
  }

  String payload;
  payload.reserve(6144);
  serializeJson(apiJsonDoc, payload);
  apiJsonDoc.clear();
  server.sendHeader("Connection", "close");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", payload);
}

void handleSave() {
  if (!activeState) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings unavailable\"}");
    return;
  }

  float lat = 0.0f;
  float lon = 0.0f;
  float utc = 0.0f;
  const bool validLat = parseFloatInRange(server.arg("lat"), -90.0f, 90.0f, lat);
  const bool validLon = parseFloatInRange(server.arg("lon"), -180.0f, 180.0f, lon);
  const bool validUtc = parseFloatInRange(server.arg("utc"), -12.0f, 14.0f, utc);

  if (!validLat || !validLon || !validUtc) {
    server.sendHeader("Connection", "close");
    server.send(400, "application/json",
                "{\"ok\":false,\"error\":\"Invalid latitude (-90..90), longitude (-180..180), or UTC offset (-12..14).\"}");
    return;
  }

  AppSettings &settings = activeState->settings;
  settings.latitude = lat;
  settings.longitude = lon;
  settings.utcOffsetHours = utc;
  if (server.hasArg("bortle")) {
    const int b = server.arg("bortle").toInt();
    if (b >= 1 && b <= 9) settings.bortleClass = static_cast<uint8_t>(b);
  }
  if (server.hasArg("unit")) {
    settings.useFahrenheit = (server.arg("unit") != "C");
  }
  if (server.hasArg("use24h")) {
    settings.use24Hour = (server.arg("use24h") == "1" || server.arg("use24h") == "true");
  }
  if (server.hasArg("themeId")) {
    const int tid = server.arg("themeId").toInt();
    if (tid >= 0 && tid < kThemeCount) {
      settings.themeId = static_cast<uint8_t>(tid);
    }
  }
  if (server.hasArg("blPct")) {
    const int bl = server.arg("blPct").toInt();
    if (bl >= 15 && bl <= 100) settings.backlightPct = static_cast<uint8_t>(bl);
  }
  if (server.hasArg("autoNV")) {
    settings.autoNightMode = (server.arg("autoNV") == "1" || server.arg("autoNV") == "true");
  }
  if (server.hasArg("events")) {
    String events = server.arg("events");
    events.trim();
    strlcpy(settings.eventsUrl, events.c_str(), sizeof(settings.eventsUrl));
  }

  configManagerSaveLocation(settings);
  Serial.printf("Settings saved via web UI: lat=%.4f lon=%.4f utc=%+.2f B%u %s %s theme=%u BL=%u%% autoNV=%u\n",
                settings.latitude, settings.longitude, settings.utcOffsetHours,
                settings.bortleClass, settings.useFahrenheit ? "F" : "C",
                settings.use24Hour ? "24h" : "12h", settings.themeId,
                settings.backlightPct, settings.autoNightMode ? 1 : 0);

  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "{\"ok\":true}");
  pendingCallback = true;
}

void handleConfigExport() {
  if (!activeState) {
    server.send(500, "application/json", "{\"error\":\"unavailable\"}");
    return;
  }

  apiJsonDoc.clear();
  const AppState &st = *activeState;
  apiJsonDoc["version"] = 1;
  apiJsonDoc["lat"] = st.settings.latitude;
  apiJsonDoc["lon"] = st.settings.longitude;
  apiJsonDoc["utc"] = st.settings.utcOffsetHours;
  apiJsonDoc["bortleClass"] = st.settings.bortleClass;
  apiJsonDoc["useFahrenheit"] = st.settings.useFahrenheit;
  apiJsonDoc["use24Hour"] = st.settings.use24Hour;
  apiJsonDoc["themeId"] = st.settings.themeId;
  apiJsonDoc["backlightPct"] = st.settings.backlightPct;
  apiJsonDoc["autoNightMode"] = st.settings.autoNightMode;
  apiJsonDoc["eventsUrl"] = st.settings.eventsUrl;

  JsonArray favs = apiJsonDoc["favorites"].to<JsonArray>();
  for (uint8_t i = 0; i < kTargetCount; ++i) {
    if ((st.favoriteMask & (1ULL << i)) != 0) {
      favs.add(i);
    }
  }

  String payload;
  payload.reserve(512);
  serializeJsonPretty(apiJsonDoc, payload);
  apiJsonDoc.clear();
  server.sendHeader("Connection", "close");
  server.sendHeader("Content-Disposition", "attachment; filename=\"stargazer-config.json\"");
  server.send(200, "application/json", payload);
}

void handleConfigImport() {
  if (!activeState) {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"Settings unavailable\"}");
    return;
  }

  const String body = server.hasArg("plain") ? server.arg("plain") : server.arg("json");
  if (body.isEmpty()) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Empty JSON body\"}");
    return;
  }

  apiJsonDoc.clear();
  const DeserializationError err = deserializeJson(apiJsonDoc, body);
  if (err) {
    apiJsonDoc.clear();
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Malformed JSON file\"}");
    return;
  }

  AppSettings nextSettings = activeState->settings;
  if (apiJsonDoc["lat"].is<float>() || apiJsonDoc["lat"].is<int>()) {
    const float v = apiJsonDoc["lat"].as<float>();
    if (!isfinite(v) || v < -90.0f || v > 90.0f) {
      apiJsonDoc.clear();
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"Latitude out of range\"}");
      return;
    }
    nextSettings.latitude = v;
  }
  if (apiJsonDoc["lon"].is<float>() || apiJsonDoc["lon"].is<int>()) {
    const float v = apiJsonDoc["lon"].as<float>();
    if (!isfinite(v) || v < -180.0f || v > 180.0f) {
      apiJsonDoc.clear();
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"Longitude out of range\"}");
      return;
    }
    nextSettings.longitude = v;
  }
  if (apiJsonDoc["utc"].is<float>() || apiJsonDoc["utc"].is<int>()) {
    const float v = apiJsonDoc["utc"].as<float>();
    if (!isfinite(v) || v < -12.0f || v > 14.0f) {
      apiJsonDoc.clear();
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"UTC offset out of range\"}");
      return;
    }
    nextSettings.utcOffsetHours = v;
  }
  if (apiJsonDoc["bortleClass"].is<int>()) {
    const int b = apiJsonDoc["bortleClass"].as<int>();
    if (b >= 1 && b <= 9) nextSettings.bortleClass = static_cast<uint8_t>(b);
  }
  if (apiJsonDoc["useFahrenheit"].is<bool>()) {
    nextSettings.useFahrenheit = apiJsonDoc["useFahrenheit"].as<bool>();
  }
  if (apiJsonDoc["use24Hour"].is<bool>()) {
    nextSettings.use24Hour = apiJsonDoc["use24Hour"].as<bool>();
  }
  if (apiJsonDoc["themeId"].is<int>()) {
    const int tid = apiJsonDoc["themeId"].as<int>();
    if (tid >= 0 && tid < kThemeCount) nextSettings.themeId = static_cast<uint8_t>(tid);
  }
  if (apiJsonDoc["backlightPct"].is<int>()) {
    const int bl = apiJsonDoc["backlightPct"].as<int>();
    if (bl >= 15 && bl <= 100) nextSettings.backlightPct = static_cast<uint8_t>(bl);
  }
  if (apiJsonDoc["autoNightMode"].is<bool>()) {
    nextSettings.autoNightMode = apiJsonDoc["autoNightMode"].as<bool>();
  }
  if (apiJsonDoc["eventsUrl"].is<const char *>()) {
    strlcpy(nextSettings.eventsUrl, apiJsonDoc["eventsUrl"].as<const char *>(),
            sizeof(nextSettings.eventsUrl));
  }

  uint64_t nextFavMask = activeState->favoriteMask;
  if (apiJsonDoc["favorites"].is<JsonArray>()) {
    nextFavMask = 0ULL;
    for (JsonVariant v : apiJsonDoc["favorites"].as<JsonArray>()) {
      if (v.is<int>()) {
        const int idx = v.as<int>();
        if (idx >= 0 && idx < kTargetCount) {
          nextFavMask |= (1ULL << idx);
        }
      }
    }
  }
  apiJsonDoc.clear();

  activeState->settings = nextSettings;
  activeState->favoriteMask = nextFavMask;
  configManagerSaveLocation(activeState->settings);
  configManagerSaveFavorites(activeState->favoriteMask);
  Serial.println("Configuration restored via /api/config/import.");

  server.sendHeader("Connection", "close");
  server.send(200, "application/json", "{\"ok\":true}");
  pendingCallback = true;
}

void handleOtaUpload() {
  HTTPUpload &upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    otaHasError = false;
    otaErrorMsg[0] = '\0';
    Serial.printf("[OTA] Start upload: %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      otaHasError = true;
      strlcpy(otaErrorMsg, Update.errorString(), sizeof(otaErrorMsg));
      Serial.printf("[OTA] begin failed: %s\n", otaErrorMsg);
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaHasError && Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      otaHasError = true;
      strlcpy(otaErrorMsg, Update.errorString(), sizeof(otaErrorMsg));
      Serial.printf("[OTA] write failed: %s\n", otaErrorMsg);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!otaHasError) {
      if (Update.end(true)) {
        Serial.printf("[OTA] Success: %u bytes written.\n", upload.totalSize);
      } else {
        otaHasError = true;
        strlcpy(otaErrorMsg, Update.errorString(), sizeof(otaErrorMsg));
        Serial.printf("[OTA] end failed: %s\n", otaErrorMsg);
      }
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaHasError = true;
    strlcpy(otaErrorMsg, "Upload aborted", sizeof(otaErrorMsg));
    Serial.println("[OTA] Upload aborted.");
  }
}

void handleOtaDone() {
  server.sendHeader("Connection", "close");
  if (!otaHasError && !Update.hasError()) {
    server.send(200, "application/json", "{\"ok\":true,\"message\":\"Rebooting...\"}");
    delay(400);
    ESP.restart();
  } else {
    char errResp[140];
    snprintf(errResp, sizeof(errResp), "{\"ok\":false,\"error\":\"%s\"}",
             otaErrorMsg[0] ? otaErrorMsg : Update.errorString());
    server.send(500, "application/json", errResp);
  }
}

void handleNotFound() {
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}
}  // namespace

void locationServerBegin(AppState *state, LocationSavedCallback onSaved) {
  activeState = state;
  savedCallback = onSaved;
  if (running || WiFi.status() != WL_CONNECTED) {
    return;
  }

  MDNS.end();
  if (MDNS.begin(kMdnsHostname)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("Dashboard mDNS started: http://%s.local\n", kMdnsHostname);
  } else {
    Serial.println("mDNS initialization failed (LAN IP still works).");
  }

  if (!routesRegistered) {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/api/status", HTTP_GET, handleApiStatus);
    server.on("/save", HTTP_POST, handleSave);
    server.on("/api/config/export", HTTP_GET, handleConfigExport);
    server.on("/api/config/import", HTTP_POST, handleConfigImport);
    server.on("/update", HTTP_POST, handleOtaDone, handleOtaUpload);
    server.onNotFound(handleNotFound);
    routesRegistered = true;
  }
  server.begin();
  running = true;
  Serial.printf("Live Stargazing web dashboard listening at http://%s/\n",
                WiFi.localIP().toString().c_str());
}

void locationServerStop() {
  if (!running) return;
  server.stop();
  MDNS.end();
  running = false;
  pendingCallback = false;
  Serial.println("Web dashboard server stopped.");
}

void locationServerHandleClient() {
  if (!running) return;
  server.handleClient();
  if (pendingCallback) {
    pendingCallback = false;
    if (savedCallback) {
      savedCallback();
    }
  }
}

bool locationServerRunning() {
  return running;
}

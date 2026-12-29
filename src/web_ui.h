#pragma once
#include <Arduino.h>

#include "version.h"

// Control page served at "/". Polls /api/status every 2 s.
static const char kIndexHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Paradox Bridge</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--mute:#6b7280;--line:#e3e6ea;--ok:#16a34a;--warn:#d97706;--bad:#dc2626;--info:#2563eb}
@media (prefers-color-scheme:dark){:root{--bg:#111418;--card:#1a1f26;--fg:#e6e9ee;--mute:#9aa3af;--line:#2a313b}}
*{box-sizing:border-box}body{margin:0;font:14px/1.4 system-ui,sans-serif;background:var(--bg);color:var(--fg)}
header{display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center;padding:12px 16px;background:var(--card);border-bottom:1px solid var(--line)}
header h1{font-size:17px;margin:0}main{padding:16px;max-width:1100px;margin:auto;display:grid;gap:16px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px}
.card h2{font-size:14px;margin:0 0 10px;text-transform:uppercase;letter-spacing:.04em;color:var(--mute)}
.grid2{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:16px}
.pill{display:inline-block;padding:2px 8px;border-radius:99px;font-size:12px;font-weight:600;background:var(--line)}
[hidden]{display:none!important}
.ok{background:#dcfce7;color:#166534}.warn{background:#fef3c7;color:#92400e}.bad{background:#fee2e2;color:#991b1b}.info{background:#dbeafe;color:#1e40af}
button{font:inherit;padding:6px 10px;border-radius:7px;border:1px solid var(--line);background:var(--bg);color:var(--fg);cursor:pointer}
button:hover{border-color:var(--info)}button.danger{border-color:var(--bad);color:var(--bad)}
.btns{display:flex;flex-wrap:wrap;gap:6px;margin-top:10px}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 12px;margin:0}dt{color:var(--mute)}dd{margin:0}
.tablewrap{overflow-x:auto}table{border-collapse:collapse;width:100%}th,td{text-align:left;padding:6px 8px;border-bottom:1px solid var(--line);white-space:nowrap}
th{color:var(--mute);font-weight:600;font-size:12px}td.flags .pill{margin-right:4px}
#toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:var(--fg);color:var(--bg);padding:8px 14px;border-radius:8px;opacity:0;transition:.3s}
.fold>summary{cursor:pointer;list-style:none;display:flex;align-items:center;gap:8px}.fold>summary::-webkit-details-marker{display:none}.fold>summary::before{content:"\25B8";color:var(--mute);transition:transform .15s}.fold[open]>summary::before{transform:rotate(90deg)}.fold>summary h2{margin:0}.fold[open]>summary{margin-bottom:10px}.mute{color:var(--mute)}.ver{font-size:12px;font-weight:500;color:var(--mute)}
</style></head><body>
<header><h1>Paradox Bridge <span class="ver">v)HTML" FW_VERSION R"HTML(</span></h1><span id="host" class="pill" title="Network name of this bridge (hostname + last number of its IP address)"></span><span id="link" class="pill">…</span><span id="pt" class="pill" hidden></span><span id="ram" class="pill" title="Free memory (RAM). Low values cause crashes; the lowest value since start is in the Panel card.">RAM …</span><span id="alarm"></span>
<span class="mute" id="wifi"></span><span style="flex:1"></span>
<button onclick="post('/api/time')">Sync panel clock</button><button onclick="act('beep')">Beep</button><button id="panelBtn" onclick="panelToggle()">…</button><a href="/manual" target="_blank"><button>Manual</button></a><a href="/settings"><button>Settings</button></a><button class="danger" onclick="if(confirm('Reboot the bridge? The panel connection drops for about 15 seconds.'))post('/api/reboot')">Reboot</button></header>
<main>
<div class="card" id="bwBanner" hidden style="border-color:var(--warn)"><b>BabyWare mode.</b> The bridge's panel connection, MQTT / Home Assistant, HomeKit and Homey updates are stopped while BabyWare uses the panel. The values below are frozen. <b>Reboot the bridge</b> (button at the top) to return to normal operation.</div>
<div class="card" id="pwWarn" hidden style="border-color:var(--bad)"><b>Security:</b> the bridge still uses the factory password. <a href="/settings#pwBox">Change it in Settings</a>.</div>
<div class="grid2" id="parts"></div>
<div class="grid2">
 <div class="card"><h2>Panel</h2><dl id="panel"></dl></div>
 <div class="card"><h2>Troubles</h2><div id="troubles" class="mute">—</div>
  <h2 style="border-top:1px solid var(--line);margin-top:14px;padding-top:12px">Modules</h2><div id="modules" class="mute">—</div></div>
</div>
<div class="card"><h2>Zones</h2><div class="tablewrap"><table><thead><tr><th>#</th><th>Name</th><th>Type / area</th><th>State</th><th>Flags</th><th>Signal</th><th></th></tr></thead><tbody id="zones"></tbody></table></div></div>
<details class="card fold" id="pgmCard"><summary><h2>PGM outputs</h2></summary><div class="tablewrap"><table><thead><tr><th>#</th><th>Name</th><th>State</th><th>Flags</th><th>Signal</th><th></th></tr></thead><tbody id="pgms"></tbody></table></div></details>
<div class="card"><h2>Events</h2><div class="tablewrap"><table><thead><tr><th>Time</th><th>Event</th><th>Group/Sub</th><th>Area</th></tr></thead><tbody id="events"></tbody></table></div></div>
</main><div id="toast"></div>
<script>
const $=id=>document.getElementById(id);
function el(tag,attrs,...kids){const e=document.createElement(tag);for(const k in attrs||{}){if(k==='onclick')e.onclick=attrs[k];else e.setAttribute(k,attrs[k])}for(const c of kids)e.append(c);return e}
const pill=(t,c)=>el('span',{class:'pill '+(c||'')},t);
function toast(t){const x=$('toast');x.textContent=t;x.style.opacity=1;clearTimeout(x._t);x._t=setTimeout(()=>x.style.opacity=0,2500)}
async function post(url,body){try{const r=await fetch(url,{method:'POST',body:new URLSearchParams(body||{})});const j=await r.json();toast(j.message)}catch(e){toast('request failed')}setTimeout(load,600)}
function act(action,extra,ask){if(ask&&!confirm(ask))return;post('/api/action',Object.assign({action},extra||{}))}
function flags(o,list){const td=el('td',{class:'flags'});for(const [k,t,c] of list)if(o[k])td.append(pill(t,c));return td}
const areas=m=>[1,2].filter(a=>m&(1<<(a-1))).map(a=>'A'+a).join('+');
let panelStopped=false;
function panelToggle(){
 if(panelStopped)post('/api/panel/connect');
 else if(confirm('Disconnect from the panel? Status and control stop until you press Connect.'))post('/api/panel/disconnect')}
function render(s){
 $('pwWarn').hidden=!s.defaultPassword;
 panelStopped=s.link.stopped;$('panelBtn').textContent=panelStopped?'Connect panel':'Disconnect panel';
 $('panelBtn').className=panelStopped?'':'danger';
 const ls=s.link.state;$('link').className='pill '+(ls==='online'?'ok':ls==='disconnected'?'bad':'warn');
 $('link').textContent='Panel '+ls+(s.link.error?' – '+s.link.error:'')+(s.link.configReading?' – reading configuration…':'');
 $('alarm').replaceChildren(s.panel.alarm?pill('SYSTEM IN ALARM','bad'):'');
 const M=s.memory||{},kb=v=>Math.round((v||0)/1024)+' KB';
 $('ram').textContent='RAM '+kb(M.heapFree)+' free';
 if(s.hostname)$('host').textContent=s.hostname+'.local';
 {const p=s.passthrough||{};$('pt').hidden=!p.enabled;$('pt').className='pill '+(p.connected?'info':'warn');
  $('pt').textContent=p.connected?('BabyWare connected ('+p.client+')'):('BabyWare mode - waiting ('+Math.ceil(p.secondsLeft/60)+' min)');
  $('bwBanner').hidden=!p.enabled;}
 $('ram').className='pill '+(M.heapMin<25000?'bad':M.heapMin<50000?'warn':'ok');
 $('wifi').textContent=(s.wifi.connected?s.wifi.ssid+(s.wifi.second?' (second network) ':' ')+s.wifi.ip+' ('+s.wifi.rssi+' dBm)':'')+(s.wifi.ap?'  AP '+s.wifi.apIp:'');
 $('parts').replaceChildren(...s.partitions.filter(p=>p.inUse).map(p=>{
  const st=p.alarm?pill('ALARM','bad'):p.armed?pill(p.mode.toUpperCase(),'warn'):pill('DISARMED','ok');
  const fl=[];for(const [k,t] of [['ready','ready'],['entryDelay','entry delay'],['exitDelay','exit delay'],['alarmMemory','alarm memory'],['zoneBypassed','bypass active'],['bell','bell'],['stayD','StayD'],['forceArmed','force armed']])if(p[k])fl.push(pill(k==='exitDelay'&&p.targetMode!==p.mode?t+', changing to '+p.targetMode:t,'info'));
  const n={partition:p.id};
  return el('div',{class:'card'},el('h2',{},p.label+' (area '+p.id+')'),el('div',{},st,' ',...fl),
   el('div',{class:'btns'},
    el('button',{onclick:()=>act('arm_full',n,'Full arm '+p.label+'?')},'Full arm'),
    el('button',{onclick:()=>act('arm_stay',n,'Stay arm '+p.label+'?')},'Stay'),
    el('button',{onclick:()=>act('arm_sleep',n,'Sleep arm '+p.label+'?')},'Sleep'),
    el('button',{onclick:()=>act('arm_stay_d',n,'Stay arm with StayD?')},'Stay+StayD'),
    el('button',{class:'danger',onclick:()=>act('disarm',n,'Disarm '+p.label+'?')},'Disarm')))}));
 const pi=s.panel;$('panel').replaceChildren(...[
  ['Model',pi.detected?pi.model+' (0x'+pi.productId.toString(16)+')':'not detected'],['Firmware',pi.firmware],['Panel ID',pi.panelId],['Panel time',pi.time],
  ['AC power',pi.acFailure?'FAILURE':'OK'],['Battery',pi.batteryLow?'LOW / MISSING':'OK'],['AC / DC / battery (raw)',pi.acLevel+' / '+pi.dcLevel+' / '+pi.batteryLevel],['RF noise floor',pi.rfNoise],
  ['Frames rx / tx / bad (last '+Math.floor(s.link.countersAge/60)+' of 10 min)',s.link.framesRx+' / '+s.link.framesTx+' / '+s.link.checksumErrors],['Last action',s.link.lastAction||'—'],['MQTT',s.mqtt],['Firmware (bridge)','v'+s.version],
  ['Memory (RAM)',kb(M.heapFree)+' free of '+kb(M.heapTotal)+' \u00b7 lowest since start '+kb(M.heapMin)+' \u00b7 largest block '+kb(M.heapMaxBlock)],
  ['Settings storage',M.nvsTotal?(M.nvsUsed+' of '+M.nvsTotal+' entries used ('+Math.round(M.nvsUsed*100/M.nvsTotal)+'%)'):'-'],
  ['Firmware',M.firmwareSlot?((M.firmwareSize/1048576).toFixed(2)+' MB of '+(M.firmwareSlot/1048576).toFixed(2)+' MB slot ('+Math.round(M.firmwareSize*100/M.firmwareSlot)+'%)'):'-'],
  ['Uptime',Math.floor(s.uptime/60)+' min']].flatMap(([k,v])=>[el('dt',{},k),el('dd',{},String(v))]));
 $('troubles').replaceChildren(...(s.troubles.length?s.troubles.map(t=>pill(t,'warn')):[document.createTextNode('No troubles')]));
 {const M=s.modules||[],on=s.link.state==='online';$('modules').replaceChildren(...M.map(m=>{const f=[['lost','no contact','bad'],['tamper','tamper','bad'],['acLoss','AC loss','warn'],['battery','low battery','warn']].filter(x=>m[x[0]]);
   return el('div',{style:'display:flex;gap:6px;flex-wrap:wrap;align-items:center;padding:3px 0'},el('span',{style:'min-width:140px;color:var(--fg)'},m.name),...(f.length?f.map(x=>pill(x[1],x[2])):[pill('OK','ok')]),m.signal?'signal '+m.signal+'/10':'')}),
   el('div',{style:'font-size:12px;margin-top:4px'},M.length?'The panel does not list wired modules that work normally.':on?'No module problems. The panel does not list wired modules that work normally.':'Shown once the panel has answered.'))}
 $('zones').replaceChildren(...s.zones.filter(z=>z.enabled).map(z=>el('tr',{},el('td',{},String(z.id)),el('td',{},z.label),el('td',{class:'mute'},z.definitionName+' · '+areas(z.partitions)),
  el('td',{},z.alarm?pill('ALARM','bad'):z.open?pill('open','warn'):pill('closed','ok')),
  flags(z,[['bypassed','bypassed','info'],['tamper','tamper','bad'],['wasAlarm','was in alarm','bad'],['fireTrouble','fire loop','bad'],['lowBattery','low battery','warn'],['supervision','supervision','warn'],['shutdown','shutdown','bad'],['exitDelay','exit delay','info']]),
  el('td',{},z.signal?z.signal+'/10':'—'),
  el('td',{},el('button',{onclick:()=>act('bypass',{zone:z.id},'Toggle bypass on '+z.label+'?')},'Bypass')))));
 if(!s.zones.some(z=>z.enabled))$('zones').replaceChildren(el('tr',{},el('td',{colspan:'7',class:'mute'},(s.link.labelsValid||s.link.definitionsValid)?'No zones shown. Choose them on Settings, Zones.':'Zones appear once the panel has been read. You can also set them to Always on Settings, Zones.')));
 $('pgms').replaceChildren(...s.pgms.filter(g=>g.enabled).map(g=>el('tr',{},el('td',{},String(g.id)),el('td',{},g.label),el('td',{class:g.on===null?'mute':''},g.on===null?'not reported':g.on?pill('ON','info'):pill('off','')),
  flags(g,[['tamper','tamper','bad'],['supervision','supervision','warn']]),el('td',{},g.signal?g.signal+'/10':'—'),
  el('td',{},el('button',{onclick:()=>act('pgm_on',{pgm:g.id})},'On'),' ',el('button',{onclick:()=>act('pgm_off',{pgm:g.id})},'Off')))));
 if(!s.pgms.some(g=>g.enabled))$('pgms').replaceChildren(el('tr',{},el('td',{colspan:'6',class:'mute'},s.link.labelsValid?'No outputs shown. Choose them on Settings, Zones.':'Outputs appear once the panel has been read.')));
 $('events').replaceChildren(...(s.events.length?s.events.map(e=>el('tr',{},el('td',{},e.time),el('td',{},e.text),el('td',{class:'mute'},e.group+'/'+e.sub),el('td',{},String(e.partition)))):[el('tr',{},el('td',{colspan:4,class:'mute'},'No events yet'))]));
}
async function load(){try{const r=await fetch('/api/status');if(r.ok)render(await r.json())}catch(e){$('link').textContent='bridge unreachable';$('link').className='pill bad'}}
// Remember whether the PGM card is open (per browser; collapsed by default).
(()=>{const d=$('pgmCard');try{d.open=localStorage.getItem('pgmOpen')==='1'}catch(e){}
 d.addEventListener('toggle',()=>{try{localStorage.setItem('pgmOpen',d.open?'1':'0')}catch(e){}})})();
load();setInterval(load,2000);
</script></body></html>)HTML";

// Settings page served at "/settings".
static const char kSettingsHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bridge Settings</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--mute:#6b7280;--line:#e3e6ea;--bad:#dc2626;--info:#2563eb}
@media (prefers-color-scheme:dark){:root{--bg:#111418;--card:#1a1f26;--fg:#e6e9ee;--mute:#9aa3af;--line:#2a313b}}
*{box-sizing:border-box}body{margin:0;font:14px/1.4 system-ui,sans-serif;background:var(--bg);color:var(--fg)}
header{display:flex;gap:16px;align-items:center;padding:12px 16px;background:var(--card);border-bottom:1px solid var(--line)}
header h1{font-size:17px;margin:0}header a{color:var(--info)}
main{padding:16px;max-width:720px;margin:auto;display:grid;gap:16px}
fieldset{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px;margin:0}
legend{font-weight:600;padding:0 6px}
label{display:grid;grid-template-columns:minmax(120px,190px) 1fr;gap:4px 12px;align-items:center;margin:8px 0}
@media (max-width:520px){label{grid-template-columns:1fr}}
input,select{font:inherit;padding:6px 8px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--fg);width:100%}
input[type=checkbox]{width:auto;justify-self:start}
.hint{grid-column:2;color:var(--mute);font-size:12px}@media (max-width:520px){.hint{grid-column:1}}
.row{display:flex;gap:8px}.row input{flex:1}
button{font:inherit;padding:7px 12px;border-radius:7px;border:1px solid var(--line);background:var(--bg);color:var(--fg);cursor:pointer}
button.primary{background:var(--info);border-color:var(--info);color:#fff}button.danger{border-color:var(--bad);color:var(--bad)}
.actions{display:flex;flex-wrap:wrap;gap:8px}#msg{min-height:1.4em;font-weight:600}
#msg.err{color:var(--bad)}
[hidden]{display:none!important}
.tabs{display:flex;gap:4px;overflow-x:auto;padding:0 16px;background:var(--card);border-bottom:1px solid var(--line);position:sticky;top:env(safe-area-inset-top,0px);z-index:5}
.tabs button{border:0;border-bottom:3px solid transparent;border-radius:0;background:none;padding:11px 12px;font-weight:600;color:var(--mute);white-space:nowrap}
.tabs button.on{color:var(--fg);border-bottom-color:var(--info)}
.tabs button:hover{color:var(--fg)}
.cmp{border-collapse:collapse;width:100%;font-size:13px}.cmp th,.cmp td{text-align:left;padding:5px 8px;border-bottom:1px solid var(--line);vertical-align:top}.cmp th{color:var(--mute);font-weight:600}.cmp td:first-child{color:var(--mute);white-space:nowrap}
.tablewrap{overflow-x:auto}
.tabs #saveAll{border:1px solid var(--info);border-radius:7px;color:#fff;background:var(--info);padding:7px 16px}
dialog{width:min(420px,calc(100vw - 32px));background:var(--card);color:var(--fg);border:1px solid var(--line);border-radius:12px;padding:18px}
dialog::backdrop{background:rgba(0,0,0,.55)}dialog h2{font-size:17px;margin:0 0 10px}dialog progress{width:100%;height:12px}
dialog ul{list-style:none;padding:0;margin:12px 0}dialog li{padding:3px 0;color:var(--mute)}dialog li.now{color:var(--fg);font-weight:600}dialog li.ok{color:var(--fg)}
#rrMsg{min-height:2.8em;margin:0 0 12px}#rrMsg.err{color:var(--bad);font-weight:600}
.zdirty td{background:rgba(37,99,235,.08)}
#msg:empty{display:none}.ver{font-size:12px;font-weight:500;color:var(--mute)}
</style></head><body>
<header><h1>Bridge settings <span class="ver">v)HTML" FW_VERSION R"HTML(</span></h1><a href="/">&larr; Back to panel</a><a href="/manual" target="_blank">Manual</a><span style="flex:1"></span><button type="button" class="danger" onclick="if(confirm('Reboot the bridge? Unsaved changes on this page are lost.'))post('/api/reboot')">Reboot</button></header>
<nav class="tabs" id="tabs">
 <button type="button" data-go="network">Network</button>
 <button type="button" data-go="panel">Panel</button>
 <button type="button" data-go="zones">Zones</button>
 <button type="button" data-go="mqtt">Smart home</button>
 <button type="button" data-go="sms">SMS</button>
 <button type="button" data-go="security">Security</button>
 <button type="button" data-go="system">System</button>
 <span style="flex:1"></span>
 <button type="button" class="primary" id="saveAll" style="margin:6px 0;align-self:center">Save</button>
</nav>
<main><div id="msg"></div><form id="f">
<fieldset data-tab="network"><legend>WiFi network</legend>
 <label>Network name (SSID)<div class="row"><input name="wifiSsid" maxlength="32" list="ssids" placeholder="empty = access point only"><button type="button" id="scan">Scan</button></div></label>
 <datalist id="ssids"></datalist>
 <label>Password<input name="wifiPassword" type="password" maxlength="63" autocomplete="new-password"></label>
 <div class="hint" id="wifiPassHint"></div>
 <label>Open network (no password)<input name="wifiPasswordClear" type="checkbox"></label>
 <label>IP address<select name="ipMode"><option value="dhcp">Automatic (DHCP)</option><option value="static">Static</option></select></label>
 <div id="staticBox" hidden>
  <label>IP address<input name="ip" placeholder="e.g. 192.168.1.50" inputmode="decimal" autocomplete="off"></label>
  <label>Subnet mask<input name="subnet" placeholder="255.255.255.0" inputmode="decimal" autocomplete="off"></label>
  <label>Gateway (router)<input name="gateway" placeholder="e.g. 192.168.1.1" inputmode="decimal" autocomplete="off"></label>
  <label>DNS server 1<input name="dns1" placeholder="empty = the gateway" inputmode="decimal" autocomplete="off"></label>
  <label>DNS server 2<input name="dns2" placeholder="optional" inputmode="decimal" autocomplete="off"></label>
  <div class="hint">Pick an address outside your router's DHCP range (or reserve it in the router). <button type="button" id="ipCurrent">Use current values</button>
  <br><span id="ipNow"></span><br>If the bridge becomes unreachable after a wrong address: restart it, then within 5 s press its BOOT button and hold 10 s to reset the settings, or connect to its ParadoxBridge access point.</div>
 </div>
 <label>Hostname<span style="display:flex;align-items:center;gap:4px"><input name="hostname" maxlength="32" pattern="[A-Za-z0-9-]+" required><b class="netSfx"></b></span></label>
 <div class="hint">The last number of the IP address is added, so two bridges never clash: reach this one at <b id="netName">http://&lt;hostname&gt;-&lt;last IP number&gt;.local</b><span id="netShort"></span></div>
 <label>Show in Windows Network<input name="networkVisible" type="checkbox"></label>
 <div class="hint">Windows lists the bridge in Explorer under Network, Other devices; a double-click opens this website. Everyone on your network can see its name, version and address (nothing about the alarm). The PC needs a <i>Private</i> network with network discovery turned on.</div>
</fieldset>
<fieldset data-tab="network"><legend>Second WiFi network (backup)</legend>
 <label>Network name (SSID)<input name="wifi2Ssid" maxlength="32" list="ssids" placeholder="empty = none"></label>
 <label>Password<input name="wifi2Password" type="password" maxlength="63" autocomplete="new-password"></label>
 <label>Open network (no password)<input name="wifi2PasswordClear" type="checkbox"></label>
 <div class="hint">Used when the main network can't be joined for 15 s. The bridge goes back to the main network by itself (it looks every 5 minutes or more). The address on this network is always automatic (DHCP), also if the main one is static. Your phone and smart home must be able to reach this network too.</div>
</fieldset>
<fieldset data-tab="network"><legend>Fallback access point</legend>
 <label>AP name<input name="apSsid" maxlength="32" required></label>
 <label>AP password<input name="apPassword" type="password" minlength="8" maxlength="63" autocomplete="new-password"></label>
 <div class="hint">Starts when there's no WiFi network or none can be joined for 30 s (45 s with a second network). Leave the password empty to keep it.</div>
</fieldset>
<fieldset data-tab="security"><legend>Web login</legend>
 <label>User<input name="webUser" maxlength="32" required></label>
 <div class="hint">The password is changed in the <b>Change password</b> section below.</div>
</fieldset>
<fieldset data-tab="mqtt"><legend>Smart home connection</legend>
 <label>Connect with<select name="integration">
  <option value="none">Nothing (web page only)</option>
  <option value="mqtt">MQTT - Home Assistant, Homebridge, Homey, ...</option>
  <option value="homekit">Apple HomeKit (built in)</option></select></label>
 <div class="hint">One at a time. Changing it reboots the bridge. The Homey app works with every choice - it uses the bridge's web API.</div>
 <div id="hkLeaving" class="hint" hidden style="color:var(--bad);font-weight:600">Leaving HomeKit: on Save the bridge deletes its HomeKit pairings, keys and setup code. Remove "Paradox Alarm" from the Home app too - it would only show "No Response". Turning HomeKit on again later starts fresh with a new setup code.</div>
</fieldset>
<fieldset data-tab="mqtt" id="hkBox" hidden><legend>Apple HomeKit</legend>
 <div id="hkStatus" style="font-weight:600;margin-bottom:8px"></div>
 <div id="hkPending" class="hint" hidden>Press <b>Save</b> to start HomeKit - the bridge reboots, then the setup code and QR code appear here.</div>
 <div id="hkLive" hidden>
  <div style="display:flex;gap:18px;flex-wrap:wrap;align-items:center">
   <img id="hkQr" width="164" height="164" alt="HomeKit setup QR code" style="background:#fff;border-radius:8px;border:1px solid var(--line)">
   <div>
    <div class="hint">Setup code</div>
    <div id="hkCode" style="font:600 28px/1.2 ui-monospace,Consolas,monospace;letter-spacing:2px"></div>
    <dl id="hkInfo" style="display:grid;grid-template-columns:auto 1fr;gap:3px 12px;margin:10px 0 0;font-size:13px"></dl>
   </div>
  </div>
  <div class="hint" style="margin-top:10px">iPhone: <b>Home app</b> &rarr; <b>+</b> &rarr; <b>Add Accessory</b> &rarr; scan the QR code, or tap <i>More options</i> &rarr; <i>Paradox Alarm</i> and type the setup code.
   You get one alarm (Home = Stay, Away = Full, Night = Sleep) per area, one door / motion sensor per enabled zone,
   and <i>AC power</i> / <i>Panel battery</i> sensors (closed = OK, open = trouble; the alarm shows <i>Fault</i> meanwhile).
   After changing zones on the <b>Zones</b> tab, reboot the bridge so HomeKit gets the new list.</div>
  <div class="actions" style="margin-top:8px"><button type="button" id="hkNewCode">New setup code</button>
   <button type="button" class="danger" id="hkUnpair">Remove all pairings</button></div>
 </div>
</fieldset>
<fieldset data-tab="mqtt" id="mqttBox"><legend>MQTT (Home Assistant, Homebridge, Homey)</legend>
 <div class="hint" id="mqttState"></div>
 <label>Broker address<input name="mqttHost" maxlength="64" placeholder="e.g. 192.168.1.10"></label>
 <label>Port<input name="mqttPort" type="number" min="1" max="65535"></label>
 <label>User<input name="mqttUser" maxlength="64" autocomplete="off"></label>
 <label>Password<input name="mqttPassword" type="password" maxlength="64" autocomplete="new-password"></label>
 <label>No password<input name="mqttPasswordClear" type="checkbox"></label>
 <label>Base topic<span style="display:flex;align-items:center;gap:4px"><input name="mqttBase" maxlength="48" required pattern="[^+#]+"><b class="netSfx"></b></span></label>
 <div class="hint">The last number of the IP address is added, so two bridges on one broker never clash. Topics in use: <b id="mqttTopic"></b><code>/…</code></div>
 <div class="hint">Prefix for every topic, e.g. <code>paradox</code> gives paradox/area/1/state, paradox/area/1/set, paradox/zone/3/open …</div>
 <label>Retain zone states<input name="mqttRetainZones" type="checkbox"></label>
 <div class="hint">zone/N/open and zone/N/json are kept by the broker, so a client that connects later gets the current state at once. Untick to send them only when they change.</div>
 <label>Retain panel status<input name="mqttRetainPanel" type="checkbox"></label>
 <div class="hint">Panel link, alarm, troubles, AC power, battery, bridge info and all area topics (state, homekit, ha, ready, json). Discovery configs and online/offline are always retained. Turning retain off removes the old retained values from the broker.</div>
 <label>Allow control over MQTT<input name="mqttAllowControl" type="checkbox"></label>
 <div class="hint">Arm / disarm / bypass / PGM commands. Untick for status only. Protect your broker with a password.</div>
 <label>Home Assistant discovery<input name="haDiscovery" type="checkbox"></label>
 <label>Discovery prefix<input name="haPrefix" maxlength="32" required pattern="[^+#]+"></label>
 <div class="actions" style="margin:6px 0"><button type="button" id="haPub">Publish Home Assistant discovery now</button>
  <button type="button" id="haScan">Find old Home Assistant devices</button></div>
 <div id="haOld" class="hint" hidden style="border:1px solid var(--line);border-radius:8px;padding:8px 12px;margin:6px 0">
  <div id="haOldText"></div><ul id="haOldList" style="margin:6px 0 6px 18px;padding:0;max-height:220px;overflow:auto"></ul>
  <button type="button" class="danger" id="haClean" hidden>Delete these old entries</button></div>
 <div class="hint">Home Assistant creates a "Paradox alarm" device: an alarm panel per area and a motion / contact sensor per enabled zone (sensor type is set per zone on the <b>Zones</b> tab).</div>
</fieldset>
<fieldset data-tab="system"><legend>Network firmware upload</legend>
 <label>Allow PlatformIO OTA<input name="otaNetwork" type="checkbox"></label>
 <div class="hint">ArduinoOTA on port 3232, password = web password. Uploads from the Firmware section below always work.</div>
</fieldset>
<fieldset data-tab="system" id="ledBox"><legend>Status LED</legend>
 <label>LED on<input name="ledEnabled" type="checkbox"></label>
 <div id="ledOpts">
 <label>Show<select name="ledMode"><option value="2">Everything</option><option value="1">Everything except armed / entry / exit</option></select></label>
 <label>Brightness<select name="ledBrightness"><option value="0">Low</option><option value="1">Medium</option><option value="2">High</option></select></label>
 <label>LED pin<select name="ledPin"><option value="48">GPIO48 (most boards)</option><option value="38">GPIO38 (DevKitC-1 v1.1)</option></select></label>
 <div class="hint">The LED shows red, green and blue after a restart. If it stays dark, try the other pin; on some boards the "RGB" solder pads must be bridged.
 <table class="cmp" style="margin-top:8px"><tbody>
 <tr><td>Green</td><td>Disarmed, all zones closed (blinking: a zone is open)</td></tr>
 <tr><td>Red</td><td>Armed (blinking fast: alarm)</td></tr>
 <tr><td>Orange, fast</td><td>Entry or exit delay</td></tr>
 <tr><td>Yellow, slow</td><td>No connection to the panel</td></tr>
 <tr><td>Blue</td><td>Joining WiFi (blinking: ParadoxBridge access point is open)</td></tr>
 <tr><td>Purple</td><td>BabyWare mode or firmware update</td></tr>
 <tr><td>White, fast</td><td>Reset button held</td></tr></tbody></table>
 Silent alarms are never shown. Choose "except armed" if strangers can see the LED.</div>
 </div>
</fieldset>
<fieldset data-tab="system" id="boardBox"><legend>Board</legend>
 <label>TTGO T-Display screen<input name="displayEnabled" type="checkbox"></label>
 <div class="hint">Untick for other ESP32 boards: the screen is never initialised and its pins (4, 5, 14, 16, 18, 19, 23, 34, 35) become free for the panel UART.</div>
</fieldset>
<fieldset data-tab="sms"><legend>SMS modem (SIM800L)</legend>
 <label>Use the modem<input name="gsmEnabled" type="checkbox"></label>
 <div class="hint" id="gsmState"></div>
 <label>Phone numbers<input name="gsmNumbers" maxlength="90" placeholder="+306912345678, +306987654321"></label>
 <div class="hint">1 to 4 numbers with country code, separated by commas. Alerts go to all of them, and only they can send commands. Each SMS and call is charged by your operator.</div>
 <label>RX pin (from modem TXD)<select name="gsmRxPin"></select></label>
 <label>TX pin (to modem RXD)<select name="gsmTxPin"></select></label>
 <div class="hint">The modem needs its own 4 V supply (up to 2 A), a 2G network and a SIM card without SIM PIN. Wiring: see the manual.</div>
</fieldset>
<fieldset data-tab="sms"><legend>Alerts</legend>
 <div class="hint" style="margin-bottom:8px">Always sent: alarms, tamper, AC failure and panel battery (and when they are restored).</div>
 <label>Ring on alarm<input name="gsmCall" type="checkbox"></label>
 <div class="hint">Rings each number for up to 25 seconds, without a voice message. Rejecting the call moves on to the next number; disarming stops it.</div>
 <label>Arm / disarm<input name="gsmArmEvents" type="checkbox"></label>
 <div class="actions"><button type="button" id="gsmTestSms">Send test SMS</button><button type="button" id="gsmTestCall">Test call</button></div>
</fieldset>
<fieldset data-tab="sms"><legend>Commands by SMS</legend>
 <label>Answer STATUS<input name="gsmStatusCmd" type="checkbox"></label>
 <label>Arm / disarm by SMS<input name="gsmControl" type="checkbox"></label>
 <label>PIN<input name="gsmPin" type="password" inputmode="numeric" maxlength="8" autocomplete="new-password"></label>
 <div class="hint">4 to 8 digits. Don't use a keypad code: the PIN stays readable in your phone's sent messages. Texts: <code>ARM 1234</code>, <code>STAY 1234</code>, <code>SLEEP 1234</code>, <code>DISARM 1234</code>; add 1 or 2 for one area. Sender numbers can be faked, so anyone who learns the PIN could disarm. 5 wrong PINs lock SMS control for an hour.</div>
</fieldset>
<fieldset data-tab="system"><legend>Panel connection pins</legend>
 <label>RX pin (from panel TX)<select name="rxPin"></select></label>
 <label>TX pin (to panel RX)<select name="txPin"></select></label>
 <div class="hint">The ESP32 pins wired to the panel's serial connector. Panel TX is 5 V: use a voltage divider on the RX pin. <span id="pinHint">The list depends on the Board setting above.</span></div>
</fieldset>
<fieldset data-tab="panel"><legend>Paradox panel</legend>
 <label>Login method<select name="loginMethod"><option value="0">PC password [911]</option><option value="1">User code</option></select></label>
 <div class="tablewrap" style="margin:4px 0 10px"><table class="cmp">
  <thead><tr><th></th><th>PC password [911]</th><th>User code</th></tr></thead>
  <tbody>
   <tr><td>Protocol name</td><td>Winload connection (0x00)</td><td>NEware connection (0x55)</td></tr>
   <tr><td>Sent as</td><td>Source 0x01 Winload direct, user 0</td><td>Source 0x05 NEware direct, the user number the panel answers</td></tr>
   <tr><td>Needs</td><td>The PC password from section [911]</td><td>A normal user code - the one used to arm / disarm at the keypad</td></tr>
   <tr><td>Panel ID check</td><td>Must match (the bridge reads it from the panel - automatic)</td><td>None</td></tr>
   <tr><td>Access</td><td>The whole panel</td><td>Only the areas this user may use</td></tr>
   <tr><td>Panel log / timeline</td><td>"Arming via WinLoad" (timeline: "the bridge")</td><td>Logged as that user, e.g. "Armed by Maria"</td></tr>
   <tr><td>Status</td><td>Used by default, works on your panel</td><td>From the protocol document; not yet confirmed on every panel - switch back if the panel refuses it</td></tr>
  </tbody></table></div>
 <div id="userCodeBox" hidden>
  <label>User code<input name="userCode" type="password" inputmode="numeric" maxlength="6" pattern="[0-9]{4,6}" autocomplete="off"></label>
  <div class="hint" id="userCodeHint">4-6 digits, the code you use at the keypad. The bridge then acts as this user. Leave empty to keep the saved code.</div>
 </div>
 <div id="pcBox">
 <label>PC password [911]<input name="pcPassword" type="password" maxlength="4" pattern="[0-9A-Fa-f]{4}" autocomplete="off"></label>
 <div class="hint" id="pcHint">4 characters (0-9, A-F) - the same as section [911] in the panel. Factory value: 0000. Leave empty to keep the current value.
  <br><button type="button" id="pcHelpBtn" style="margin-top:6px">How do I find the PC password?</button></div>
 <div id="pcHelp" class="hint" hidden style="border:1px solid var(--line);border-radius:8px;padding:10px 12px;margin:6px 0 10px">
  <b>Read section [911] on the panel's keypad</b> (needs the installer code). This only <i>shows</i> the value - nothing is changed.
  <ol style="margin:6px 0 6px 18px;padding:0">
   <li>If StayD is on, turn it off first: <b>[OFF]</b> + your user code + <b>[OFF]</b>.</li>
   <li>Press <b>[ENTER]</b>, then the <b>installer code</b> (factory: <b>0000</b>, or <b>000000</b> on 6-digit panels). [ENTER] flashes: you're in programming.</li>
   <li>Type <b>9 1 1</b>.</li>
   <li><b>LCD keypad:</b> the 4 characters are shown on the screen - write them down.<br>
       <b>LED keypad:</b> press <b>[ENTER]</b> once <u>before typing anything</u> - the 4 status lights flash (display mode). The first character is now shown as a lit zone light: zones 1-9 = 1-9, no zone = 0, zone 10-15 = A-F. Press <b>[ENTER]</b> to see the next character (4 in total).</li>
   <li>Press <b>[CLEAR]</b> (repeat until [ENTER] stops flashing) to leave without changing anything.</li>
  </ol>
  <b>Careful:</b> on an LED keypad, typing digits without pressing [ENTER] first <i>changes</i> the password. If that happens, enter the same new value here.
  If nobody changed it, it is <b>0000</b>.
 </div>
 </div>
 <label>Read configuration from panel<input name="readLabels" type="checkbox"></label>
</fieldset>
<fieldset data-tab="panel" id="ptBox"><legend>BabyWare pass-through</legend>
 <div class="hint" style="margin-bottom:6px">Lets BabyWare reach the panel through the bridge, as if connected by cable. While BabyWare is connected
  <b>BabyWare mode stops everything except this web page</b>: the bridge's panel connection, MQTT / Home Assistant, HomeKit, Homey updates and
  the display pages. <b>Only a reboot brings them back</b> (<i>Exit BabyWare mode</i>, the Reboot button, or automatically when the chosen time passes without BabyWare connected).
  <b>BabyWare can change the panel's programming</b> - use it as carefully as a cable.</div>
 <div id="ptStatus" style="font-weight:600;margin:4px 0"></div>
 <pre id="ptDiag" hidden style="white-space:pre-wrap;word-break:break-all;font:12px ui-monospace,Consolas,monospace;background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:6px 8px;margin:4px 0"></pre>
 <div class="actions"><span class="hint">Reboot if BabyWare doesn't connect within</span><select id="ptMinutes" style="width:auto"><option value="15">15 min</option><option value="30" selected>30 min</option><option value="60">60 min</option><option value="120">2 hours</option></select>
  <button type="button" id="ptOn">Start BabyWare mode</button><button type="button" class="danger" id="ptOff">Exit BabyWare mode (reboot)</button></div>
 <label>TCP port<input name="passthroughPort" type="number" min="1024" max="65535"></label>
 <label>IP password (BabyWare)<input name="ip150Password" type="password" maxlength="32" autocomplete="new-password"></label>
 <div class="hint">For BabyWare's <b>IP150 / Static IP</b> connection: the bridge answers like an IP150 module. Use this password as the connection's <i>IP password</i> (factory: <code>paradox</code>). Leave empty to keep it.</div>
 <div class="hint">Always off after a reboot. One client at a time; an idle session closes after 10 minutes (BabyWare can reconnect).<br>
  <b>BabyWare IP connection (easiest):</b> connection type <i>IP150 / Static IP</i>, this bridge's IP address, port above, the IP password below - no extra software.<br>
  <b>Or serial:</b> install a virtual COM port tool - e.g. <i>HW VSP3</i> (HW group) or <i>com0com + hub4com</i>. Create a port (e.g. COM10)
  that connects to this bridge's IP and the port above; choose <b>RFC 2217</b> (also called "Telnet COM port control") if offered, otherwise raw TCP.
  In BabyWare create the connection as <b>Serial / USB direct, COM10, 9600 baud</b>, with the panel's PC password [911] / installer code as usual. Full steps: <a href="/manual#babyware" target="_blank">manual</a>.</div>
</fieldset>
<fieldset data-tab="system"><legend>Time</legend>
 <label>NTP server<input name="ntpServer" maxlength="64" required></label>
 <label>Time zone (POSIX TZ)<input name="tz" maxlength="64" required></label>
 <div class="hint">e.g. EET-2EEST,M3.5.0/3,M10.5.0/4 (Greece), CET-1CEST,M3.5.0,M10.5.0/3, GMT0BST,M3.5.0/1,M10.5.0</div>
</fieldset>
</form>
<fieldset id="pwBox" data-tab="security"><legend>Change password</legend>
 <div class="hint" id="pwDefault" hidden style="color:var(--bad);font-weight:600;margin-bottom:6px">You are still using the factory password - please change it.</div>
 <label>Current password<input id="pwCurrent" type="password" autocomplete="current-password"></label>
 <label>New password<input id="pwNew" type="password" minlength="6" maxlength="64" autocomplete="new-password"></label>
 <label>Confirm new password<input id="pwConfirm" type="password" minlength="6" maxlength="64" autocomplete="new-password"></label>
 <div class="hint">At least 6 characters. Fill these in and press <b>Save</b>. Takes effect immediately and is also the password for PlatformIO network uploads.
 Update it in apps that log in to the bridge (e.g. the Homey app settings).</div>
 <div id="pwMsg" class="hint"></div>
</fieldset>
<fieldset data-tab="system"><legend>Maintenance</legend>
 <div class="hint" style="margin-bottom:8px">Erase every saved setting (WiFi, passwords, MQTT, zone names...) and reboot with the factory defaults. Download a backup first.</div>
 <div class="actions"><button type="button" class="danger" id="reset">Reset to defaults</button></div>
</fieldset>
<fieldset data-tab="system"><legend>Backup</legend>
 <div class="hint" style="margin-bottom:8px">Download all bridge settings and zone / PGM names, modes and sensor types as a file, or restore them from one.
 Settings are kept in flash and survive firmware updates - a backup is for replacing or resetting the board.
 <b>The file contains your passwords</b> (WiFi, web, MQTT, PC password) - keep it private.</div>
 <div class="actions"><a href="/api/config/backup"><button type="button">Download backup</button></a>
 <input type="file" id="restoreFile" accept=".json,application/json" style="width:auto">
 <button type="button" class="danger" id="restoreBtn">Restore backup</button></div>
</fieldset>
<fieldset data-tab="zones"><legend>Zones</legend>
 <div class="actions" style="margin-bottom:10px"><button type="button" id="reread">Re-read panel configuration</button>
 <button type="button" class="danger" id="zreset">Reset all zone and PGM names / modes</button></div>
 <div class="hint" style="margin-bottom:8px">Read from the panel and stored on the bridge only - the panel's programming is never changed.
 <b>Auto</b> follows the panel: hidden if the panel has the zone disabled, or gave no information about it. Set a missing zone to <b>Always</b>. Leave the name empty to use the panel's label.</div>
 <div id="cfgState" class="hint"></div>
 <div style="overflow-x:auto"><table style="border-collapse:collapse;width:100%"><thead><tr>
 <th>#</th><th>Panel label</th><th>Panel definition</th><th>Area</th><th>Name on the bridge</th><th>Sensor</th><th>Show</th></tr></thead>
 <tbody id="zt"></tbody></table></div>
</fieldset>
<fieldset data-tab="zones"><legend>PGM outputs</legend>
 <div class="hint" style="margin-bottom:8px"><b>Auto</b> shows the outputs on the panel's own board, and wireless outputs that have their own name or a signal. Set a missing output to <b>Always</b>. <b>Never</b> also blocks its commands.</div>
 <div style="overflow-x:auto"><table style="border-collapse:collapse;width:100%"><thead><tr>
 <th>#</th><th>Panel label</th><th>Name on the bridge</th><th>Show</th></tr></thead>
 <tbody id="gt"></tbody></table></div>
</fieldset>
<fieldset data-tab="system"><legend>Firmware update</legend>
 <div class="hint" style="margin-bottom:8px">Running v)HTML" FW_VERSION R"HTML(. Choose <code>firmware.bin</code> for this board type (from <code>.pio/build/&lt;board&gt;/</code>) - the bridge installs it and reboots. Settings are kept.</div>
 <div class="actions"><input type="file" id="fw" accept=".bin" style="width:auto"><button type="button" class="primary" id="fwgo">Upload firmware</button></div>
 <progress id="fwp" max="100" value="0" style="width:100%;margin-top:10px" hidden></progress>
 <div id="fwmsg" class="hint"></div>
</fieldset>
</main>
<dialog id="rr" aria-labelledby="rrTitle"><h2 id="rrTitle">Reading the panel</h2>
<progress id="rrBar" max="100" value="0" aria-labelledby="rrTitle"></progress><ul id="rrList"></ul><p id="rrMsg" role="status"></p>
<div class="actions"><button type="button" id="rrAgain" hidden>Try again</button><button type="button" class="primary" id="rrClose">Hide</button></div></dialog>
<script>
const f=document.getElementById('f'),msg=document.getElementById('msg');
const show=(t,err)=>{msg.textContent=t;msg.className=err?'err':''};
function opts(sel,list,cur){sel.replaceChildren(...list.map(p=>{const o=document.createElement('option');o.value=p;o.textContent='GPIO'+p;if(p==cur)o.selected=true;return o}))}
async function load(){
 const c=await (await fetch('/api/config')).json();
 for(const k of ['wifiSsid','wifi2Ssid','apSsid','hostname','webUser','ntpServer','tz'])f[k].value=c[k];
 f.loginMethod.value=String(c.loginMethod);loginBoxes();
 f.userCode.placeholder=c.userCodeSet?'•••• (saved)':'';f.readLabels.checked=c.readLabels;
 f.ipMode.value=c.staticIp?'static':'dhcp';
 for(const k of ['ip','subnet','gateway','dns1','dns2'])f[k].value=c[k]||'';
 if(!f.subnet.value)f.subnet.value='255.255.255.0';
 if(c.networkName)document.getElementById("netName").textContent="http://"+c.networkName+".local";
 document.getElementById("netShort").textContent=c.shortName?" or http://"+c.shortName:"";
 document.querySelectorAll(".netSfx").forEach(e=>e.textContent=c.netSuffix||"");
 document.getElementById("mqttTopic").textContent=c.mqttTopic||c.mqttBase;
 ipCur=c.current;document.getElementById('ipNow').textContent=c.current.connected?('Now: '+c.current.ip+' / '+c.current.subnet+', gateway '+c.current.gateway+', DNS '+c.current.dns1):'';
 document.getElementById('staticBox').hidden=!c.staticIp;
 f.displayEnabled.checked=c.displayEnabled;if(!c.hasLed)document.getElementById('ledBox').style.display='none';
 for(const k of ['ledMode','ledBrightness','ledPin'])f[k].value=String(c[k]);
 f.ledEnabled.checked=c.ledEnabled;ledBoxes();
 if(!c.hasDisplay)document.getElementById('boardBox').style.display=document.getElementById('pinHint').style.display='none';pinCfg=c.pins;
 f.passthroughPort.value=c.passthroughPort;
 f.ip150Password.placeholder=c.ip150PasswordSet?'•••••• (unchanged)':'';
 f.integration.value=integrationSaved=c.integration;integrationBoxes();loadHomekit();
 f.mqttHost.value=c.mqttHost;f.mqttPort.value=c.mqttPort;f.mqttUser.value=c.mqttUser;
 f.mqttBase.value=c.mqttBase;f.haDiscovery.checked=c.haDiscovery;f.networkVisible.checked=c.networkVisible;f.haPrefix.value=c.haPrefix;f.mqttAllowControl.checked=c.mqttAllowControl;f.mqttRetainZones.checked=c.mqttRetainZones;f.mqttRetainPanel.checked=c.mqttRetainPanel;f.otaNetwork.checked=c.otaNetwork;
 f.mqttPassword.placeholder=c.mqttPasswordSet?'•••••• (unchanged)':'none';
 document.getElementById('mqttState').textContent='Status: '+c.mqttStatus;
 opts(f.rxPin,pinCfg[c.displayEnabled?'display':'generic'].rx,c.rxPin);opts(f.txPin,pinCfg[c.displayEnabled?'display':'generic'].tx,c.txPin);
 for(const k of ['gsmEnabled','gsmCall','gsmArmEvents','gsmStatusCmd','gsmControl'])f[k].checked=c[k];
 f.gsmNumbers.value=c.gsmNumbers;f.gsmPin.placeholder=c.gsmPinSet?'•••• (unchanged)':'';
 {const pk=pinCfg[c.displayEnabled?'display':'generic'];opts(f.gsmRxPin,pk.rx,c.gsmRxPin);opts(f.gsmTxPin,pk.tx,c.gsmTxPin)}
 loadGsm();
 const keep='Leave empty to keep the current password';
 f.wifiPassword.placeholder=c.wifiPasswordSet?'•••••• (unchanged)':'none';
 f.wifi2Password.placeholder=c.wifi2PasswordSet?'•••••• (unchanged)':'none';
 f.apPassword.placeholder=c.apPasswordSet?'•••••• (unchanged)':'';
 f.pcPassword.placeholder=c.pcPasswordSet?'•••• (unchanged)':'';
 document.getElementById('wifiPassHint').textContent=c.wifiPasswordSet?keep+'.':'';
}
async function post(url,body){
 try{const r=await fetch(url,{method:'POST',body});const j=await r.json();show(j.message,!j.ok);
  if(j.ok&&/Reboot/i.test(j.message))setTimeout(()=>location.reload(),12000)}catch(e){show('Request failed',true)}}
async function loadGsm(){
 try{const g=await (await fetch('/api/gsm')).json();
  document.getElementById('gsmState').textContent='Status: '+g.status+(g.enabled?' - '+g.sent+' SMS sent'+(g.failed?', '+g.failed+' failed':'')+(g.queued?', '+g.queued+' waiting':'')+(g.locked?' - SMS control is locked (wrong PINs)':''):'')}catch(e){}
}
setInterval(()=>{if(!document.getElementById('gsmState').closest('fieldset').hidden)loadGsm()},5000);
document.getElementById('gsmTestSms').onclick=async()=>{const j=await api('/api/gsm/test',new URLSearchParams());show(j.message,!j.ok);loadGsm()};
document.getElementById('gsmTestCall').onclick=async()=>{const j=await api('/api/gsm/test',new URLSearchParams({call:1}));show(j.message,!j.ok);loadGsm()};
let pinCfg=null,ipCur=null,integrationSaved=null,curTab='';
// ---- smart home: MQTT or HomeKit ----
function integrationBoxes(){
 // Until the settings have loaded (integrationSaved is null) neither box is shown.
 const v=integrationSaved===null?'':f.integration.value,here=curTab==='mqtt';
 document.getElementById('mqttBox').hidden=!here||v!=='mqtt';
 document.getElementById('hkBox').hidden=!here||v!=='homekit';
 document.getElementById('hkPending').hidden=!(v==='homekit'&&integrationSaved!=='homekit');
 document.getElementById('hkLive').hidden=!(v==='homekit'&&integrationSaved==='homekit');
 document.getElementById('hkLeaving').hidden=!(integrationSaved==='homekit'&&v!=='homekit');
}
async function loadHomekit(){
 try{const h=await (await fetch('/api/homekit')).json();
  document.getElementById('hkStatus').textContent='Status: '+h.status+(h.paired?' ('+h.controllers+' controller'+(h.controllers===1?'':'s')+')':'');
  if(!h.enabled)return;
  document.getElementById('hkCode').textContent=h.code||'-';
  document.getElementById('hkQr').src='/api/homekit/qr.svg?'+Date.now();
  const rows=[['Name','Paradox Alarm'],['Address',h.host+' : '+h.port],['Accessories',h.accessories+' (areas, zones, AC power, panel battery)'],['Paired controllers',String(h.controllers)],['Setup payload',h.setupUri]];
  document.getElementById('hkInfo').replaceChildren(...rows.flatMap(([k,v])=>{const dt=document.createElement('dt'),dd=document.createElement('dd');dt.className='hint';dt.textContent=k;dd.style.margin='0';dd.textContent=v;return[dt,dd]}));
 }catch(e){document.getElementById('hkStatus').textContent='Status: unknown'}
}
setInterval(()=>{if(!document.getElementById('hkBox').hidden&&!document.getElementById('hkLive').hidden)loadHomekit()},5000);
setInterval(async()=>{if(document.getElementById('mqttBox').hidden)return;
 try{const s=await (await fetch('/api/status')).json();document.getElementById('mqttState').textContent='Status: '+s.mqtt}catch(e){}},5000);
function loginBoxes(){const uc=f.loginMethod.value==='1';document.getElementById('userCodeBox').hidden=!uc;document.getElementById('pcBox').hidden=uc}
f.loginMethod.onchange=loginBoxes;
function ledBoxes(){document.getElementById('ledOpts').hidden=!f.ledEnabled.checked}
f.ledEnabled.onchange=ledBoxes;
f.ipMode.onchange=()=>{document.getElementById('staticBox').hidden=f.ipMode.value!=='static';
 if(f.ipMode.value==='static'&&!f.ip.value&&ipCur&&ipCur.connected&&!ipCur.second)document.getElementById('ipCurrent').click()};
document.getElementById('ipCurrent').onclick=()=>{if(!ipCur||!ipCur.connected){show('The bridge is not on your WiFi right now',true);return}
 if(ipCur.second){show('The bridge is on the second network right now - its address there does not fit the main network',true);return}
 f.ip.value=ipCur.ip;f.subnet.value=ipCur.subnet;f.gateway.value=ipCur.gateway;f.dns1.value=ipCur.dns1;f.dns2.value=(ipCur.dns2&&ipCur.dns2!=='0.0.0.0')?ipCur.dns2:'';
 show('Filled in the current address - make sure your router won\'t give it to another device (reserve it, or pick one outside the DHCP range).')};
f.displayEnabled.onchange=()=>{if(!pinCfg)return;const k=f.displayEnabled.checked?'display':'generic';
 const rx=+f.rxPin.value,tx=+f.txPin.value;opts(f.rxPin,pinCfg[k].rx,rx);opts(f.txPin,pinCfg[k].tx,tx);opts(f.gsmRxPin,pinCfg[k].rx,+f.gsmRxPin.value);opts(f.gsmTxPin,pinCfg[k].tx,+f.gsmTxPin.value);
 if(!pinCfg[k].rx.includes(rx)||!pinCfg[k].tx.includes(tx))show('A selected pin is used by the display - check the RX/TX pins',true)};
f.onsubmit=e=>{e.preventDefault();saveAll()};
f.integration.onchange=integrationBoxes;
document.getElementById('hkNewCode').onclick=async()=>{
 if(!confirm('Create a new HomeKit setup code? Devices already paired stay paired.'))return;
 const j=await api('/api/homekit/newcode',new URLSearchParams());show(j.message,!j.ok);loadHomekit()};
document.getElementById('hkUnpair').onclick=async()=>{
 if(!confirm('Remove all HomeKit pairings? The bridge disappears from the Home app until it is added again.'))return;
 const j=await api('/api/homekit/unpair',new URLSearchParams());show(j.message,!j.ok);loadHomekit()};
async function loadPt(){
 try{const s=await (await fetch('/api/status')).json(),p=s.passthrough||{};const el=document.getElementById('ptStatus');
  el.textContent=!p.enabled?'Off - normal operation':p.connected?('BabyWare connected from '+p.client+' ('+(p.protocol==='IP150'?'IP150 - '+p.ip150State:(p.rfc2217?'RFC 2217, ':'raw TCP, ')+p.baud+' baud')+') - '+p.bytesToPanel+' bytes to / '+p.bytesFromPanel+' from the panel')
   :('BabyWare mode - waiting for BabyWare on port '+p.port+'; reboots in '+Math.ceil(p.secondsLeft/60)+' min if it doesn\'t connect');
  el.style.color=p.connected?'var(--info)':'';
  const dg=document.getElementById('ptDiag');dg.hidden=!(p.firstToPanel||p.firstFromPanel);
  dg.textContent='First bytes BabyWare \u2192 panel: '+(p.firstToPanel||'-')+'\nFirst bytes panel \u2192 BabyWare: '+(p.firstFromPanel||'(none - the panel did not answer)');
 }catch(e){}
}
document.getElementById('ptOn').onclick=async()=>{if(!confirm('Start BabyWare mode? Everything except this web page stops (panel connection, MQTT / Home Assistant, HomeKit, Homey updates) until the bridge reboots.'))return;const j=await api('/api/passthrough/enable',new URLSearchParams({minutes:document.getElementById('ptMinutes').value}));show(j.message,!j.ok);loadPt()};
document.getElementById('ptOff').onclick=async()=>{if(!confirm('Exit BabyWare mode? The bridge reboots (a running BabyWare session is disconnected).'))return;const j=await api('/api/passthrough/disable',new URLSearchParams());show(j.message,!j.ok);loadPt()};
loadPt();setInterval(()=>{if(!document.getElementById('ptBox').hidden)loadPt()},3000);
document.getElementById('haScan').onclick=async e=>{
 const box=document.getElementById('haOld'),txt=document.getElementById('haOldText'),ul=document.getElementById('haOldList'),del=document.getElementById('haClean');
 e.target.disabled=true;e.target.textContent='Searching (3 s)…';box.hidden=false;txt.textContent='';ul.replaceChildren();del.hidden=true;
 try{const j=await (await fetch('/api/mqtt/ha-scan')).json();
  if(!j.ok){txt.textContent=j.message;}
  else if(!j.items.length){txt.textContent='No old Paradox entries found - only this bridge\'s own device is on the broker.';}
  else{txt.textContent=j.items.length+' old Paradox entr'+(j.items.length===1?'y':'ies')+' found (not this bridge). Deleting removes them from Home Assistant:';
   ul.replaceChildren(...j.items.map(i=>{const li=document.createElement('li');li.textContent=(i.name||'(no name)')+'  -  '+i.topic;return li}));
   del.hidden=false;del.textContent='Delete these '+j.items.length+' old entries';}
 }catch(x){txt.textContent='Search failed';}
 e.target.disabled=false;e.target.textContent='Find old Home Assistant devices'};
document.getElementById('haClean').onclick=async()=>{
 if(!confirm('Delete the listed old entries from Home Assistant? This bridge\'s own device stays. If the old system is still running it will add them back.'))return;
 const j=await api('/api/mqtt/ha-cleanup',new URLSearchParams());show(j.message,!j.ok);
 document.getElementById('haClean').hidden=true;document.getElementById('haOldText').textContent=j.message;document.getElementById('haOldList').replaceChildren()};
document.getElementById('haPub').onclick=async()=>{
 try{const r=await fetch('/api/mqtt/republish',{method:'POST'});const j=await r.json();show(j.message,!j.ok)}catch(e){show('Request failed',true)}};
fetch('/api/status').then(r=>r.json()).then(s=>{document.getElementById('pwDefault').hidden=!s.defaultPassword}).catch(()=>{});
// ---- tabs ----
const TABS=['network','panel','zones','mqtt','sms','security','system'];
function showTab(name){
 if(name==='pwBox')name='security';
 if(!TABS.includes(name))name='network';
 document.querySelectorAll('[data-tab]').forEach(el=>{el.hidden=el.dataset.tab!==name});
 curTab=name;integrationBoxes();  // MQTT / HomeKit box: only the chosen one
 document.querySelectorAll('#tabs button').forEach(b=>b.classList.toggle('on',b.dataset.go===name));
 if(location.hash!=='#'+name)history.replaceState(null,'','#'+name);
}
document.querySelectorAll('#tabs button').forEach(b=>b.onclick=()=>{showTab(b.dataset.go);window.scrollTo(0,0)});
showTab(location.hash.slice(1));
// A field the browser rejects on save may be on a hidden tab: switch to it.
f.addEventListener('invalid',e=>{const t=e.target.closest('[data-tab]');if(t)showTab(t.dataset.tab)},true);
document.getElementById('pcHelpBtn').onclick=()=>{const h=document.getElementById('pcHelp');h.hidden=!h.hidden};
document.getElementById('restoreBtn').onclick=async()=>{
 const file=document.getElementById('restoreFile').files[0];
 if(!file){show('Choose a backup file first',true);return}
 if(!confirm('Restore all settings and zone names from '+file.name+' and reboot the bridge?'))return;
 try{const r=await fetch('/api/config/restore',{method:'POST',headers:{'Content-Type':'application/json'},body:await file.text()});
  const j=await r.json();show(j.message,!j.ok);if(j.ok)setTimeout(()=>location.reload(),12000)}catch(e){show('Restore failed',true)}};
document.getElementById('reset').onclick=()=>{if(confirm('Erase all saved settings and reboot with the built-in defaults?'))post('/api/config/reset')};
document.getElementById('scan').onclick=async e=>{
 e.target.disabled=true;e.target.textContent='Scanning…';
 try{const l=await (await fetch('/api/scan')).json();
  document.getElementById('ssids').replaceChildren(...l.sort((a,b)=>b.rssi-a.rssi).map(n=>{const o=document.createElement('option');o.value=n.ssid;o.label=n.rssi+' dBm'+(n.open?' open':'');return o}));
  show(l.length+' networks found - pick one from the name field');}catch(x){show('Scan failed',true)}
 e.target.disabled=false;e.target.textContent='Scan'};
load().then(()=>{formSnapshot=formState();updateDirty()}).catch(()=>show('Could not load settings',true));

// ---- one Save for the whole page ----
// Saves, in order: changed zone rows (no reboot), bridge settings (only if changed - reboots),
// a new password (only if typed). Stops at the first error and opens that tab.
const zoneEdits=new Map(),pgmEdits=new Map();
let formSnapshot=null;
function formState(){return new URLSearchParams(new FormData(f)).toString()}
const pwEls=()=>['pwCurrent','pwNew','pwConfirm'].map(id=>document.getElementById(id));
function dirtyParts(){
 const settings=formSnapshot!==null&&formState()!==formSnapshot;
 const pw=pwEls().some(e=>e.value);
 const zones=zoneEdits.size+pgmEdits.size>0;
 return {settings,zones,pw,any:settings||zones||pw};
}
function updateDirty(){document.getElementById('saveAll').textContent=dirtyParts().any?'Save \u2022':'Save'}
f.addEventListener('input',updateDirty);f.addEventListener('change',updateDirty);
pwEls().forEach(e=>e.addEventListener('input',updateDirty));
window.addEventListener('beforeunload',e=>{if(dirtyParts().any){e.preventDefault();e.returnValue=''}});
async function api(url,body){const r=await fetch(url,{method:'POST',body});return r.json()}
// A half-typed value in a box that the current choice hides (MQTT, user code, PC password) would
// block Save without anything to see: put the saved value back.
function fixUnused(){
 const saved=new URLSearchParams(formSnapshot||''),box=id=>document.getElementById(id);
 for(const [b,unused] of [[box('mqttBox'),f.integration.value!=='mqtt'],[box('userCodeBox'),f.loginMethod.value!=='1'],[box('pcBox'),f.loginMethod.value==='1']])
  if(unused)b.querySelectorAll('input').forEach(e=>{if(!e.validity.valid)e.value=saved.get(e.name)||''});
}
async function saveAll(){
 const d=dirtyParts();
 if(!d.any){show('Nothing to save - no changes.');return}
 if(d.settings){fixUnused();if(!f.reportValidity())return}
 const [cur,nw,cf]=pwEls(),m=document.getElementById('pwMsg');
 if(d.pw){
  let err='';
  if(!cur.value)err='Enter the current password';
  else if(nw.value.length<6)err='The new password must be at least 6 characters';
  else if(nw.value!==cf.value)err="The two new passwords don't match";
  if(err){m.textContent=err;m.style.color='var(--bad)';showTab('security');show(err,true);return}
 }
 if(d.settings&&!confirm('Save the bridge settings and reboot it? It reconnects in about 10 seconds.'))return;
 const btn=document.getElementById('saveAll');btn.disabled=true;
 const done=[];
 try{
  for(const [id,z] of zoneEdits){
   const j=await api('/api/zone',new URLSearchParams({zone:id,...z}));
   if(!j.ok){showTab('zones');show('Zone '+id+': '+j.message,true);return}
   zoneEdits.delete(id);
  }
  for(const [id,g] of pgmEdits){
   const j=await api('/api/pgm',new URLSearchParams({pgm:id,...g}));
   if(!j.ok){showTab('zones');show('PGM '+id+': '+j.message,true);return}
   pgmEdits.delete(id);
  }
  if(d.zones){done.push('zones and outputs');loadZones()}
  let rebooting=false;
  if(d.settings){
   const j=await api('/api/config',new URLSearchParams(new FormData(f)));
   if(!j.ok){show(j.message,true);return}
   formSnapshot=formState();rebooting=true;done.push('settings');
  }
  if(d.pw){
   const j=await api('/api/password',new URLSearchParams({current:cur.value,new:nw.value,confirm:cf.value}));
   m.textContent=j.message;m.style.color=j.ok?'':'var(--bad)';
   if(!j.ok){showTab('security');show(j.message,true);return}
   cur.value=nw.value=cf.value='';document.getElementById('pwDefault').hidden=true;done.push('password');
  }
  show('Saved: '+done.join(', ')+'.'+(rebooting?' The bridge is rebooting - this page reloads in about 12 seconds.':'')+(d.pw?' Log in again with the new password.':''));
  if(rebooting||d.pw)setTimeout(()=>location.reload(),rebooting?12000:2500);
 }catch(e){show('Save failed: '+e.message,true)}
 finally{btn.disabled=false;updateDirty()}
}
document.getElementById('saveAll').onclick=saveAll;
const areaTxt=m=>[1,2].filter(a=>m&(1<<(a-1))).join(' + ');
function cell(t){const td=document.createElement('td');td.style.cssText='padding:5px 6px;border-bottom:1px solid var(--line);white-space:nowrap';if(t!==undefined)td.append(t);return td}
function modeSelect(z){  // z: a zone or a PGM output
 const s=document.createElement('select');
 for(const [v,t] of [['auto','Auto ('+(z.panelEnabled?'shown':'hidden')+')'],['enabled','Always'],['disabled','Never']]){const o=document.createElement('option');o.value=v;o.textContent=t;if(v===z.mode)o.selected=true;s.append(o)}
 return s}
let zonesTimer=null;
async function loadZones(){
 clearTimeout(zonesTimer);
 let s;try{s=await (await fetch('/api/status')).json()}catch(e){zonesTimer=setTimeout(loadZones,3000);return}
 const L=s.link;
 if(L.configReading||!(L.labelsValid||L.definitionsValid))zonesTimer=setTimeout(loadZones,3000);  // look again until the panel is read
 document.getElementById('cfgState').textContent=L.configReading?'Reading configuration from the panel…':
  L.definitionsValid?('Panel configuration loaded'+(L.configCached?' and cached on the bridge':'')+'.'):(L.labelsValid?'Zone names loaded. This panel model\'s zone definitions can\'t be read, so Auto shows the zones that have their own name in the panel.':'Panel configuration not read yet - zones on Auto stay hidden until it is.');
 if(!pgmEdits.size)document.getElementById('gt').replaceChildren(...s.pgms.map(g=>{
  const name=document.createElement('input');name.value=g.customLabel;name.maxLength=32;name.placeholder=g.panelLabel;
  const mode=modeSelect(g),tr=document.createElement('tr');if(!g.enabled)tr.style.opacity=.55;
  const track=()=>{const label=name.value.trim();
   if(label===g.customLabel&&mode.value===g.mode)pgmEdits.delete(g.id);else pgmEdits.set(g.id,{label,mode:mode.value});
   tr.classList.toggle('zdirty',pgmEdits.has(g.id));updateDirty()};
  name.oninput=track;mode.onchange=track;
  tr.append(cell(String(g.id)),cell(g.panelLabel),cell(name),cell(mode));return tr}));
 if(zoneEdits.size)return;  // don't overwrite unsaved changes
 document.getElementById('zt').replaceChildren(...s.zones.map(z=>{
  const name=document.createElement('input');name.value=z.customLabel;name.maxLength=32;name.placeholder=z.panelLabel;
  const mode=modeSelect(z);
  const sensor=document.createElement('select');
  for(const [v,t] of [['contact','Contact (door/window)'],['motion','Motion']]){const o=document.createElement('option');o.value=v;o.textContent=t;if(v===z.sensor)o.selected=true;sensor.append(o)}
  const tr=document.createElement('tr');if(!z.enabled)tr.style.opacity=.55;
  const orig=JSON.stringify([z.customLabel,z.mode,z.sensor]);
  const track=()=>{const now=[name.value.trim(),mode.value,sensor.value];
   if(JSON.stringify(now)===orig)zoneEdits.delete(z.id);else zoneEdits.set(z.id,{label:now[0],mode:now[1],sensor:now[2]});
   tr.classList.toggle('zdirty',zoneEdits.has(z.id));updateDirty()};
  name.oninput=track;mode.onchange=track;sensor.onchange=track;
  tr.append(cell(String(z.id)),cell(z.panelLabel),cell(z.definitionName+(z.definition!==255?' ('+z.definition+')':'')),
   cell(areaTxt(z.partitions)+' (raw '+z.partitionRaw+')'),cell(name),cell(sensor),cell(mode));return tr}));
}
// ---- Re-read panel configuration: overlay with progress ----
const RR=['Zone names','Output (PGM) names','Area names','User names','Zone settings'],rr=id=>document.getElementById(id);
let rrRun=0;  // number of the read being followed; a newer one ends the older
function rrShow(part,pct,text,state){  // part: the step being read, 5 = all read; state: '' busy, 'ok' or 'err' = finished
 rr('rrBar').value=pct;
 rr('rrList').replaceChildren(...RR.map((n,i)=>{const li=document.createElement('li');li.textContent=(i<part?'\u2713 ':i===part&&!state?'\u25b8 ':'\u2013 ')+n;li.className=i<part?'ok':i===part&&!state?'now':'';return li}));
 rr('rrMsg').textContent=text;rr('rrMsg').className=state==='err'?'err':'';
 rr('rrClose').textContent=state?'Close':'Hide';rr('rrAgain').hidden=state!=='err';
}
async function reread(){
 const run=++rrRun,wait=ms=>new Promise(r=>setTimeout(r,ms)),on=()=>run===rrRun&&rr('rr').open,status=async()=>(await (await fetch('/api/status')).json());
 if(!rr('rr').open)rr('rr').showModal();
 rrShow(0,0,'Asking the panel. Nothing is changed in it.','');
 let part=0,pct=0,misses=0;const fail=t=>{rrShow(part,pct,t,'err')};
 try{
  const before=(await status()).link;
  if(!on())return;
  if(!before.configReading){const j=await api('/api/panel/reread',new URLSearchParams());
   if(!j.ok){if(on())fail(before.state!=='online'?'The panel is not connected. Connect it first, then try again.':'The bridge could not start reading: '+j.message);return}}
  while(on()){
   let s;try{s=await status();misses=0}catch(e){if(++misses>=8)throw e;await wait(1000);continue}
   if(!on())break;
   const L=s.link;
   if(L.configFails!==before.configFails){fail('The panel did not give all the data. The names from before are kept.');loadZones();return}
   if(L.configReads!==before.configReads){
    const unsaved=dirtyParts().zones;loadZones();
    rrShow(5,100,'Done. '+s.zones.filter(z=>z.enabled).length+' of '+s.zones.length+' zones and '+s.pgms.filter(g=>g.enabled).length+' of '+s.pgms.length+' PGM outputs are shown.'+(L.definitionsValid?'':' This panel model does not give its zone types and areas.')+(unsaved?' Your unsaved changes are kept.':''),'ok');return}
   if(L.state!=='online')rrShow(part,pct,'The connection to the panel was lost. Waiting for it to come back...','');
   else if(!L.configReading){fail('Reading stopped before it was complete. The names from before are kept.');return}
   else{part=L.configPart;pct=Math.round(L.configDone*100/L.configTotal);rrShow(part,pct,'Reading '+RR[part].replace(/^./,c=>c.toLowerCase())+'... '+pct+'%','')}
   await wait(700);
  }
  if(run===rrRun)loadZones();  // hidden: the bridge goes on reading, the zone list follows
 }catch(e){if(on())fail('No answer from the bridge. Check the connection and try again.')}
}
document.getElementById('reread').onclick=reread;rr('rrAgain').onclick=reread;
rr('rrClose').onclick=()=>rr('rr').close();
document.getElementById('zreset').onclick=()=>{if(confirm('Clear all zone and PGM names and modes on the bridge?'))post('/api/zones/reset').then(()=>{zoneEdits.clear();pgmEdits.clear();updateDirty();loadZones()})};
loadZones();
document.getElementById('fwgo').onclick=()=>{
 const file=document.getElementById('fw').files[0],m=document.getElementById('fwmsg'),bar=document.getElementById('fwp');
 if(!file){m.textContent='Choose a firmware .bin file first';return}
 if(!confirm('Install '+file.name+' ('+Math.round(file.size/1024)+' KB) and reboot the bridge?'))return;
 const fd=new FormData();fd.append('firmware',file,file.name);
 const x=new XMLHttpRequest();x.open('POST','/api/update');bar.hidden=false;bar.value=0;m.textContent='Uploading…';
 x.upload.onprogress=e=>{if(e.lengthComputable){bar.value=e.loaded*100/e.total;m.textContent='Uploading… '+Math.round(bar.value)+'%'}};
 x.onload=()=>{let j={message:'HTTP '+x.status};try{j=JSON.parse(x.responseText)}catch(e){}
  m.textContent=j.message;if(j.ok)setTimeout(()=>location.reload(),15000)};
 x.onerror=()=>{m.textContent='Upload failed (connection lost)'};x.send(fd)};
</script></body></html>)HTML";

// First set-up page (captive portal) on the bridge's own access point: only the WiFi network.
static const char kSetupHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Paradox Bridge WiFi</title>
<style>
:root{--bg:#f4f5f7;--card:#fff;--fg:#1d2330;--mute:#6b7280;--line:#d5dae0;--bad:#dc2626;--info:#2563eb}
@media (prefers-color-scheme:dark){:root{--bg:#111418;--card:#1a1f26;--fg:#e6e9ee;--mute:#9aa3af;--line:#3a434f}}
*{box-sizing:border-box}body{margin:0;font:16px/1.45 system-ui,sans-serif;background:var(--bg);color:var(--fg)}
main{max-width:440px;margin:auto;padding:20px 16px}h1{font-size:21px;margin:0 0 4px}
p{margin:6px 0}.mute{color:var(--mute);font-size:14px}a{color:var(--info)}
form,.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:16px;margin:14px 0}
label{display:block;font-weight:600;margin:0 0 14px}
input[type=text],input[type=password],select{display:block;width:100%;font:inherit;padding:10px;margin-top:5px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--fg)}
.show{font-weight:400;font-size:14px;margin-top:-6px}
button{font:inherit;padding:11px 14px;border-radius:8px;border:1px solid var(--line);background:var(--bg);color:var(--fg);cursor:pointer}
button.primary{width:100%;background:var(--info);border-color:var(--info);color:#fff;font-weight:600}
button:disabled{opacity:.6}#msg{color:var(--bad);font-weight:600}#msg:empty{display:none}
[hidden]{display:none!important}
</style></head><body><main>
<h1>Paradox Bridge</h1>
<div id="setup" hidden>
<p>Connect the bridge to your WiFi.</p>
<form id="f">
<label>WiFi network<select id="list"><option value="">Searching...</option></select></label>
<label id="other" hidden>Network name<input type="text" id="ssid" maxlength="32" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="off"></label>
<label>Password<input type="password" id="pw" maxlength="63" autocapitalize="none" autocorrect="off" autocomplete="off"></label>
<label class="show"><input type="checkbox" id="show"> Show password</label>
<p id="msg"></p>
<button class="primary" id="go">Connect</button>
</form>
<p class="mute">Only 2.4 GHz networks are listed. <a href="#" id="again">Search again</a></p>
<p class="mute"><a href="/?nowifi=1">Continue without WiFi</a> (needs the web login)</p>
</div>
<div id="joining" class="card" hidden>
<p><b>Joining <span class="ssid"></span>...</b></p><p class="mute">This takes up to 30 seconds. Stay on this page.</p>
</div>
<div id="lost" class="card" hidden>
<p><b>This phone or computer has left the bridge's WiFi.</b> That can happen when the bridge joins your network.</p>
<p>Connect to <b class="ssid"></b> and open <a class="short"></a>.</p>
<p class="mute">If that doesn't work, join <span class="ap"></span> again: this page then shows the result.</p>
</div>
<div id="done" class="card" hidden>
<p><b>The bridge is connected to <span class="ssid"></span>.</b></p>
<p>Its address: <a id="ip" style="font-size:19px;font-weight:600"></a></p>
<p id="names" class="mute"></p>
<ol style="padding-left:20px;margin:10px 0">
<li>Connect this phone or computer to <b class="ssid"></b>.</li>
<li>Open the address above. Write it down or take a screenshot.</li>
<li>Log in (factory: admin / changeme) and change the web password under Settings, Security.</li>
</ol>
<p class="mute"><span class="ap"></span> closes in about 2 minutes.</p>
</div>
<div id="locked" class="card" hidden>
<p><b>The bridge can't join its WiFi network right now.</b> It keeps trying.</p>
<p>To change the WiFi settings, open <a href="/settings#network">http://192.168.4.1/settings</a> in your browser and log in.</p>
</div>
<div class="card" id="find">
<p><b>How to find the bridge later</b></p>
<p class="mute">Your phone or computer must be on the same WiFi / network as the bridge.</p>
<ul style="padding-left:20px;margin:8px 0">
<li>Open <a class="short"></a> in a browser. With several bridges, this is the first one.</li>
<li>Or <b>http://<span class="host"></span>-&lt;number&gt;.local</b>, where the number is the last part of its IP address: 192.168.1.<b>84</b> is <span class="host"></span>-84.local.</li>
<li>Or look in your router's list of devices for <b class="host"></b>, and open its IP address.</li>
<li>Bridges with a screen show the address on it.</li>
<li>If the bridge can't join your WiFi, <b class="ap"></b> appears again. Join it and open http://192.168.4.1.</li>
</ul>
<p class="mute">Tip: reserve the bridge's address in your router, so it never changes.</p>
</div>
</main><script>
const $=i=>document.getElementById(i),err=t=>{$('msg').textContent=t};
let nets=[],last='',poll=null,misses=0;
const all=(c,t)=>document.querySelectorAll('.'+c).forEach(e=>e.textContent=t);
const view=v=>['setup','joining','lost','done','locked'].forEach(i=>{$(i).hidden=i!==v});
const link=(e,h)=>{e.textContent='http://'+h;e.href='http://'+h};
const pick=()=>{$('other').hidden=$('list').value!=='*'};
$('list').onchange=pick;
$('show').onchange=()=>{$('pw').type=$('show').checked?'text':'password'};
async function scan(fresh){
 $('list').replaceChildren(new Option('Searching...',''));
 try{nets=await (await fetch('/api/setup/scan'+(fresh?'?fresh=1':''))).json()}catch(e){nets=[]}
 nets.sort((a,b)=>b.rssi-a.rssi);
 $('list').replaceChildren(...nets.map((n,i)=>new Option(n.ssid+(n.open?' (open)':'')+(n.rssi<-80?' - weak signal':''),String(i))),new Option('Other network...','*'));
 const i=nets.findIndex(n=>n.ssid===last);if(i>=0)$('list').value=String(i);
 pick();
}
$('again').onclick=e=>{e.preventDefault();scan(true)};
$('f').onsubmit=async e=>{
 e.preventDefault();err('');
 const v=$('list').value,n=v===''||v==='*'?null:nets[+v];
 if(v==='')return err('Wait for the network list');
 const ssid=n?n.ssid:$('ssid').value,pw=$('pw').value;
 if(!ssid)return err('Enter the network name');
 if(pw?pw.length<8:!(n&&n.open)&&!confirm('Is this network open (no password)?'))return err(pw?'The password has at least 8 characters':'Enter the password');
 $('go').disabled=true;
 try{const j=await (await fetch('/api/setup',{method:'POST',body:new URLSearchParams({ssid,password:n&&n.open?'':pw})})).json();
  if(!j.ok){err(j.message);$('go').disabled=false;return}
  all('ssid',ssid);view('joining');watch();
 }catch(x){err('No answer from the bridge. Check that you are still on its WiFi and try again.')}
 $('go').disabled=false;
};
function show(s){
 all('ap',s.ap);all('host',s.hostname);document.querySelectorAll('.short').forEach(e=>link(e,s.hostname+'.local'));
 if(s.ssid){last=s.ssid;all('ssid',s.ssid)}
 if(s.state==='joined'&&s.ip){
  link($('ip'),s.ip);
  $('names').textContent='Also: http://'+s.name+(s.shortName?' or http://'+s.shortName:'');
  view('done');return !!s.shortName}
 if(s.state==='joining'||s.state==='joined'){view('joining');return false}
 if(s.state==='locked'){view('locked');return true}
 view('setup');err(s.error||'');scan(false);return true;
}
async function info(){
 const c=new AbortController(),t=setTimeout(()=>c.abort(),3000);
 try{return await (await fetch('/api/setup',{signal:c.signal})).json()}finally{clearTimeout(t)}
}
// Follows the join. Joining can move the bridge's WiFi to another channel: the phone may drop off.
function watch(){
 if(poll)return;misses=0;
 const step=async()=>{let end=false;
  try{const s=await info();misses=0;end=show(s)}
  catch(e){if(++misses>=4&&$('done').hidden)view('lost')}
  poll=end?null:setTimeout(step,1500)};
 poll=setTimeout(step,1500);
}
info().then(s=>{if(!show(s))watch()}).catch(()=>{view('setup');scan(false)});
</script></body></html>)HTML";

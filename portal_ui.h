// SPDX-License-Identifier: GPL-3.0-only
// WiiWaker — original project concept and development: Benedikt Hübschen (BRUNOsys).
// See NOTICE for attribution.
#pragma once

// Self-contained portal: no external fonts, scripts, images or CDN.
static const char kPortalHead[] = R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="theme-color" content="#edf1f3"><title>BRUNOsys - WiiWaker</title><style>
:root{
  color-scheme:light;font:16px/1.5 system-ui,-apple-system,sans-serif;
  --bg:#edf1f3;--panel:#fff;--line:#cbd5da;--text:#34434b;--muted:#52636d;
  --blue:#007ba4;--cyan:#00b4e6;--silver:#83939d;--surface:#f4f7f8;
  --focus:#007ba4;--danger:#a92d36;
}
*{box-sizing:border-box}
body{margin:0;background:linear-gradient(180deg,#f8fafb 0,#eaf0f3 420px,var(--bg) 100%);color:var(--text);padding-bottom:100px}
main{max-width:760px;margin:auto;padding:16px}
header{background:linear-gradient(#fff,#f2f5f6);border-bottom:2px solid var(--cyan)}
.brand{max-width:760px;margin:auto;display:flex;align-items:center;gap:14px;padding:20px 16px}
.logo{width:42px;height:42px;display:block;flex:none;overflow:visible}
.logo .power-blue{stroke:var(--cyan)}
.logo .power-red{stroke:var(--silver)}
h1{font-size:1.55rem;line-height:1.15;margin:0;color:#46565f;letter-spacing:-.025em}
header small{font-size:.72rem;letter-spacing:.14em;text-transform:uppercase}
h2{font-size:1.12rem;margin:0 0 12px}
h3{font-size:1rem;margin:20px 0 8px}
p{margin:8px 0 14px}
small,.hint{color:var(--muted);font-size:.83rem}
section,details.panel{background:var(--panel);border:1px solid var(--line);border-radius:16px;margin:0 0 14px;padding:16px;box-shadow:0 2px 6px #34434b0b}
details.panel>summary{font-weight:650;font-size:1.05rem;cursor:pointer;min-height:44px;display:flex;align-items:center;justify-content:space-between;gap:8px}
details.panel>summary::after{content:'+';font-size:1.4rem;color:var(--blue)}
details[open].panel>summary::after{content:'−'}
details.panel[open]>summary{margin-bottom:12px;border-bottom:1px solid var(--line)}
.actions{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.actions form{margin:0;min-width:0}
.actions button{height:100%;width:100%;min-height:64px}
.hero button{min-height:86px;font-size:1.1rem;border-radius:20px;border-width:2px}
.hero .wake,.save{background:linear-gradient(#e9faff,#d2f3fc);border-color:#008ab5;color:#005773}
.hero .standby{background:linear-gradient(#fff,#e9eef1);border-color:#8b9da7;color:#34434b}
button,input,select{font:inherit;border:1px solid #8b9da7;border-radius:10px;min-height:44px}
button{padding:10px 12px;background:linear-gradient(#fff,#f0f3f5);color:var(--text);cursor:pointer;font-weight:650;line-height:1.25;box-shadow:0 1px 2px #34434b0d;overflow-wrap:anywhere}
button:not(:disabled):hover{border-color:var(--blue);background:#e5f7fc}
button:focus-visible,input:focus-visible,select:focus-visible,summary:focus-visible,a:focus-visible{outline:3px solid var(--focus);outline-offset:3px}
button:disabled{opacity:.55;cursor:not-allowed}
.save{width:100%;margin-top:12px}
.danger{color:var(--danger);border-color:#c98085}
.danger:not(:disabled):hover{background:#fff1f2;border-color:var(--danger)}
label{display:flex;flex-direction:column;gap:6px;margin:12px 0}
label:has(input[type=checkbox]){flex-direction:row;align-items:center;justify-content:space-between;min-height:44px}
input:not([type=checkbox]),select{background:var(--surface);color:var(--text);width:100%;min-width:0;padding:10px}
input[type=checkbox]{accent-color:var(--blue);width:24px;height:24px;min-height:0;flex:none}
.status{display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-bottom:12px}
.dot{width:10px;height:10px;border-radius:50%;background:#a0a9af;flex:none}
.dot.online{background:var(--blue)}
.console-power{display:inline-flex;align-items:center;gap:8px;background:var(--surface);border:1px solid var(--line);border-radius:999px;padding:5px 12px;font-size:.86rem;font-weight:600;white-space:nowrap;margin-left:auto}
.console-power::before{content:'';width:9px;height:9px;flex:none;border-radius:50%;background:#8c99a0}
.console-power[data-state=on]::before{background:#25803b}
.console-power[data-state=off]::before{background:#c54d3d}
.subtle{font-size:.86rem;color:var(--muted)}
.notification{position:fixed;z-index:5;bottom:0;left:0;right:0;background:#fff;border-top:3px solid var(--cyan);padding:12px 16px;box-shadow:0 -4px 20px #34434b24}
.notification.error{border-color:var(--danger)}
.notice-inner{max-width:728px;margin:auto;display:flex;align-items:center;gap:12px}
.notice-inner>div{flex:1;overflow-wrap:anywhere}
.notification button{min-width:44px}
[hidden]{display:none!important}
a{color:var(--blue)}
code{overflow-wrap:anywhere}
.diagnostics{margin-top:15px;color:var(--muted);font-size:.83rem}
.diagnostics>summary{min-height:36px;align-content:center}
section>.diagnostics{border-top:1px solid var(--line);padding-top:6px;margin-top:8px}
.diagnostics .actions{margin:8px 0}
summary{cursor:pointer}
.result-page{margin-top:24px}
.result-page a{display:inline-block;margin-top:12px}
.network-summary,#technical,#probe-result{overflow-wrap:anywhere}
@media(min-width:600px){main{padding:24px}label{flex-direction:row;align-items:center;justify-content:space-between}input:not([type=checkbox]),select{width:52%}.hero button{min-height:100px}.save{width:auto;min-width:160px}}
@media(max-width:420px){.console-power{margin-left:0}}
@media(prefers-reduced-motion:no-preference){button{transition:background .12s,opacity .12s,border-color .12s}}
</style></head><body><header><div class="brand"><svg class="logo" viewBox="0 0 48 48" aria-hidden="true" focusable="false" fill="none" stroke-width="4" stroke-linecap="round"><path class="power-blue" d="M16 10 A18 18 0 0 0 24 44"/><path class="power-red" d="M32 10 A18 18 0 0 1 24 44 M24 4 V23"/></svg><div><small>BRUNOsys</small><h1>WiiWaker</h1></div></div></header><main><noscript><p class="hint">Enable JavaScript for in-page feedback and live status.</p></noscript>)HTML";

static const char kPortalControls[] = R"HTML(<section>
<div class="status"><span class="dot" id="status-dot"></span><strong id="status">Connecting…</strong><span id="console-power" class="console-power" data-state="unknown" aria-live="polite">Console power: Unknown</span></div>
<p id="activity" class="subtle" aria-live="polite"></p>
<div class="actions hero">
<form method="post" action="/power/wake-a" id="wake-a-form" data-success="Wake and A requested."><button id="wake-a" class="wake">Wake + A</button></form>
<form method="post" action="/power/off" data-success="Power Off requested. Check the console."><button id="power-off" class="standby">Standby</button></form>
</div>
<p class="hint">Use Wake + A from standby to turn on the Wii and dismiss the health screen. Use Standby only when the Wii is on. The measured power state may be temporarily unknown.</p>
<details class="diagnostics"><summary>Controller controls</summary>
<div class="actions">
<form method="post" action="/power" data-success="Power request accepted. Check the console."><button id="power">Power On</button></form>
<form method="post" action="/press-a" data-success="A requested."><button id="press-a">Press A</button></form>
</div><p class="hint">Use Power On from standby and Press A when the console is on.</p>
</details>
<details class="diagnostics"><summary>Connection details</summary><p id="technical">Loading…</p>
<form method="post" action="/power/probe" data-success="Power probe requested. Observe the Wii and the result below."><button id="power-probe">Probe power state</button></form>
<p id="probe-result" aria-live="polite">Probe not run</p><p class="hint">Automatic Bluetooth power-state checks use an ACL-only L2CAP echo. No HID session is opened. Use this button for an immediate manual check.</p></details>
</section>
<details class="panel" id="pairing-panel"><summary>Pairing &amp; reset</summary><p class="hint">Turn on your Wii. Start pairing here, then press the red SYNC button on the Wii within 45 seconds.</p><div class="actions"><form method="post" action="/pair" data-success="Pairing window requested. Press the red SYNC button on the Wii."><button>Start pairing</button></form><form method="post" action="/repair" data-success="Saved pairing removed. Start pairing again." data-confirm="Remove the saved Wii pairing? Network settings are kept."><input type="hidden" name="confirm" value="yes"><button>Remove pairing</button></form></div><p class="hint">Factory reset removes the saved Wii pairing and local network settings.</p><form method="post" action="/factory-reset" data-confirm="Remove pairing and restore all settings to defaults?"><input type="hidden" name="confirm" value="yes"><button class="danger">Factory reset</button></form></details>
<details class="panel" id="unlock-panel"><summary>Unlock settings</summary><label>Delay before A (ms)<input id="wake-delay" form="wake-a-form" name="delay" type="number" min="1000" max="30000" value="5000" required></label><p class="hint">Applies to Wake + A requests from this page.</p></details>)HTML";

static const char kPortalEnd[] = R"HTML(<details class="diagnostics"><summary>About WiiWaker</summary><p>Original concept and development: Benedikt Hübschen (BRUNOsys). GPL-3.0-only; no warranty. You may redistribute under the license terms.</p></details></main><aside id="notice" class="notification" hidden role="status" aria-live="polite"><div class="notice-inner"><div id="notice-text"></div><button type="button" id="dismiss" aria-label="Dismiss message">×</button></div></aside><script>
(()=>{'use strict';const $=id=>document.getElementById(id);let submitting=false,restarting=false,updating=false,firstStatus=true;function message(text,error=false,link=''){const n=$('notice');n.hidden=false;n.classList.toggle('error',error);$('notice-text').textContent=text;if(link){const a=document.createElement('a');a.href=link;a.textContent=' Open WiiWaker';$('notice-text').appendChild(a)}}$('dismiss').onclick=()=>$('notice').hidden=true;
function setPower(state){const power=$('console-power');power.dataset.state=state==='on'||state==='off'?state:'unknown';power.textContent='Console power: '+(state==='on'?'On':state==='off'?'Standby':'Unknown')}
async function update(){if(updating||restarting||submitting)return;updating=true;try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)throw Error();const s=await r.json();if(firstStatus){firstStatus=false;if(!s.paired)$('pairing-panel').open=true;if(s.mode==='ap'||s.mode==='ap-fallback')$('network-panel').open=true}$('status-dot').classList.toggle('online',s.paired);$('status').textContent=s.connected&&!s.powerProbe?.active?'Controller connected':s.paired?'Wii paired':'Pair your Wii';$('activity').textContent=s.actionPending?'Power action queued; finishing state check':s.powerProbe?.background?'Checking console power':s.activity||'';setPower(s.consolePower);$('power').disabled=!s.paired||(s.actionBusy??s.busy)||!s.bluetoothReady;$('power-off').disabled=$('wake-a').disabled=$('press-a').disabled=$('power').disabled;$('power-probe').disabled=!s.paired||s.busy||!s.bluetoothReady;const probe=s.powerProbe;if(probe){const hex=n=>'0x'+Number(n).toString(16).padStart(2,'0').toUpperCase();$('probe-result').textContent=(probe.active?'Running: ':'Result: ')+probe.result+' · ACL: '+(probe.acl?'yes':'no')+' · L2CAP traffic: '+(probe.hostSignal?'yes':'no')+' · HCI: '+hex(probe.hciStatus)+' · Disconnect: '+hex(probe.disconnectReason)}$('technical').textContent=(s.connected?'Connected':'Disconnected')+' · '+(s.activity||'')+' · Host: '+(s.host||'not saved')+' · Console power: '+s.consolePower;const mode=s.mode==='sta'?'Home Wi-Fi':s.mode==='ap-fallback'?'Setup Wi-Fi (fallback)':s.mode==='ap'?'Setup Wi-Fi':s.mode==='sta-connecting'?'Connecting to Wi-Fi':'Offline';$('network-status').textContent=mode+' · '+s.ip+(s.mqttEnabled?' · MQTT '+(s.mqttConnected?'connected':'offline'):'');}catch(e){$('status-dot').classList.remove('online');$('status').textContent='Device unavailable';$('activity').textContent='';setPower('unknown');for(const id of ['power','power-off','wake-a','press-a','power-probe'])$(id).disabled=true;}finally{updating=false}}
for(const f of document.querySelectorAll('form'))f.addEventListener('submit',async e=>{e.preventDefault();if(submitting||restarting)return;if(f.dataset.confirm&&!confirm(f.dataset.confirm))return;submitting=true;const buttons=[...document.querySelectorAll('form button')];buttons.forEach(b=>b.disabled=true);try{const data=new URLSearchParams(new FormData(f));data.set('_ui','1');const r=await fetch(f.action,{method:'POST',body:data,cache:'no-store'});const raw=await r.text();let result={};try{result=JSON.parse(raw)}catch(_){}if(!r.ok){message(result.error||result.message||raw||'Request failed.',true);return}if(result.restart){restarting=true;message(result.message||'Settings saved. Restarting…',false,result.url);$('status').textContent='Restarting…';$('activity').textContent='Reconnect to the selected Wi-Fi network.';return}message(result.message||f.dataset.success||'Request accepted.');if(f.action.endsWith('/network')){for(const input of f.querySelectorAll('input[type=password]'))input.value='';for(const input of f.querySelectorAll('input[name=clear_wifi],input[name=clear_mqtt]'))input.checked=false}}catch(e){message('Could not reach WiiWaker. Check your Wi-Fi connection and try again.',true)}finally{submitting=false;if(!restarting){buttons.forEach(b=>b.disabled=false);update()}}});
// Keep hidden fields enabled so the complete configuration is always submitted.
$('wake-delay').addEventListener('invalid',()=>$('unlock-panel').open=true);
function visibility(){const mode=document.querySelector('[name=mode]'),mqtt=document.querySelector('[name=mqtt]');if(mode&&$('sta-fields'))$('sta-fields').hidden=mode.value!=='sta';if(mqtt&&$('mqtt-fields'))$('mqtt-fields').hidden=!mqtt.checked}document.querySelector('[name=mode]')?.addEventListener('change',visibility);document.querySelector('[name=mqtt]')?.addEventListener('change',visibility);visibility();update();setInterval(update,2000);})();</script></body></html>)HTML";

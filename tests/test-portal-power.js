'use strict';
// Exercise the actual portal script with DOM and HTTP doubles.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const source = fs.readFileSync(require('node:path').join(__dirname, '../portal_ui.h'), 'utf8');
const hero = source.match(/<div class="actions hero">([\s\S]*?)<\/div>/)[1];
const controls = source.match(/<summary>Controller controls<\/summary>([\s\S]*?)<\/details>/)[1];
const connection = source.match(/<summary>Connection details<\/summary>([\s\S]*?)<\/details>/)[1];
const unlock = source.match(/<details class="panel" id="unlock-panel">([\s\S]*?)<\/details>/)[1];
assert.match(hero, /<form method="post" action="\/power\/wake-a" id="wake-a-form"[^>]*><button id="wake-a" class="wake">Wake \+ A<\/button>/);
assert.match(hero, /<form method="post" action="\/power\/off"[^>]*><button id="power-off" class="standby">Standby<\/button>/);
assert.match(controls, /<form method="post" action="\/power"[^>]*><button id="power">Power On<\/button>/);
assert.match(controls, /<form method="post" action="\/press-a"[^>]*><button id="press-a">Press A<\/button>/);
assert.match(connection, /<form method="post" action="\/power\/probe"[^>]*><button id="power-probe"/);
assert.match(unlock, /<input id="wake-delay" form="wake-a-form" name="delay" type="number" min="1000" max="30000" value="5000" required>/);
assert.match(source, /color-scheme:light/);
for (const id of ['pairing-panel','unlock-panel','console-power','notice','activity','status']) {
  assert.equal([...source.matchAll(new RegExp('id="'+id+'"','g'))].length,1);
}
const elements = new Map();
const element = id => {
  if (!elements.has(id)) elements.set(id, {disabled: false, dataset:{}, classList: {toggle(){}, remove(){}},
    addEventListener(type, cb){this[type]=cb;}});
  return elements.get(id);
};
let status = {paired: true, connected: false, busy: false, bluetoothReady: true,
  activity: 'Ready for Power', consolePower: 'unknown', mode: 'sta', ip: '192.168.1.50'};
let poll, available = true;
const forms = [...source.matchAll(/<form method="post" action="([^"]+)"([^>]*)>/g)].map(([,path,attrs])=>({
  action:'http://wiiwaker.local'+path,
  dataset:{success:attrs.match(/data-success="([^"]+)"/)?.[1],confirm:attrs.match(/data-confirm="([^"]+)"/)?.[1]},
  addEventListener(type,cb){assert.equal(type,'submit');this.submit=cb;}
}));
const formFor = path=>forms.find(f=>f.action==='http://wiiwaker.local'+path);
const offForm = formFor('/power/off'), probeForm = formFor('/power/probe'), wakeForm = formFor('/power/wake-a');
element('wake-delay').value='5000';
const submit = () => offForm.submit({preventDefault(){}});
const submitProbe = () => probeForm.submit({preventDefault(){}});
const buttons = ['power','wake-a','press-a','power-off','power-probe'].map(element);
let calls = [];
const context = {
  document: {
    getElementById: element,
    querySelector(){return null;},
    querySelectorAll(selector){
      return selector === 'form' ? forms : selector === 'form button' ? buttons : [];
    }
  },
  fetch: async (url, opts) => {
    calls.push({url, opts});
    if (url === '/status') return {ok:available, json:async()=>status};
    assert.ok(forms.some(f=>f.action===url));
    assert.equal(opts.method, 'POST');
    assert.equal(opts.body.get('_ui'), '1');
    return {ok:true,text:async()=> '{}'};
  },
  URLSearchParams, FormData: class {constructor(form){assert.ok(forms.includes(form));return form===wakeForm?[['delay',element('wake-delay').value]]:[]}},
  setInterval(cb){poll=cb;},
  confirm(){return true;}
};
const flush = () => new Promise(resolve=>setImmediate(resolve));
(async()=>{
  vm.runInNewContext(source.match(/<script>([\s\S]*?)<\/script>/)[1], context);
  await flush();
  assert.ok(buttons.every(b=>!b.disabled));
  status={...status,busy:true}; await poll();
  assert.ok(buttons.every(b=>b.disabled));
  status={...status,busy:false,paired:false}; await poll();
  assert.ok(buttons.every(b=>b.disabled));
  status={...status,paired:true,bluetoothReady:false}; await poll();
  assert.ok(buttons.every(b=>b.disabled));
  status={...status,bluetoothReady:true}; await poll();
  assert.ok(buttons.every(b=>!b.disabled));
  await submit();
  await flush();
  assert.match(element('notice-text').textContent,/Power Off requested/);
  // Check all four controller actions and the externally associated delay.
  element('wake-delay').value='7200';
  element('wake-delay').invalid();
  assert.equal(element('unlock-panel').open,true);
  await wakeForm.submit({preventDefault(){}});
  await flush();
  assert.equal(calls.find(c=>c.url===wakeForm.action).opts.body.get('delay'),'7200');
  assert.match(element('notice-text').textContent,/Wake and A requested/);
  for (const path of ['/power','/press-a']) {
    await formFor(path).submit({preventDefault(){}});
    await flush();
    assert.equal(calls.filter(c=>c.url===formFor(path).action).length,1);
  }
  await flush();
  assert.equal(calls.filter(c=>c.url===offForm.action).length,1);
  // The Power Off submission was accepted before the other command tests.
  // A background probe does not occupy a HID slot or disable command buttons.
  status={...status,paired:true,bluetoothReady:true,busy:true,actionBusy:false,actionPending:false,connected:true,consolePower:'on',powerProbe:{active:true,background:true,result:'waiting_echo',acl:true,hostSignal:false,hciStatus:0,disconnectReason:0}};
  await poll();
  assert.ok(buttons.slice(0,4).every(b=>!b.disabled));assert.ok(buttons[4].disabled);
  assert.equal(element('status').textContent,'Wii paired');assert.equal(element('console-power').textContent,'Console power: On');assert.equal(element('console-power').dataset.state,'on');
  status={...status,actionBusy:true,actionPending:true,consolePower:'unknown'};await poll();
  assert.ok(buttons.every(b=>b.disabled));assert.match(element('activity').textContent,/queued/);
  status={...status,busy:false,actionBusy:false,actionPending:false,connected:false,consolePower:'off',powerProbe:{active:false,background:false,result:'echo_timeout',acl:true,hostSignal:false,hciStatus:0,disconnectReason:22}};
  await poll();
  assert.equal(element('console-power').textContent,'Console power: Standby');assert.equal(element('console-power').dataset.state,'off');
  assert.ok(buttons.every(b=>!b.disabled));
  assert.equal(calls.filter(c=>c.url===probeForm.action).length,0); // status polling is passive
  status={...status,powerProbe:{result:'echo_reply',active:false,acl:true,hostSignal:true,hciStatus:0,disconnectReason:22}};
  await poll();
  assert.match(element('probe-result').textContent,/echo_reply.*ACL: yes.*L2CAP traffic: yes.*Disconnect: 0x16/);
  await submitProbe();
  await flush();
  assert.equal(calls.filter(c=>c.url===probeForm.action).length,1);
  assert.match(element('notice-text').textContent,/Power probe requested/);
  available=false;
  await poll();
  assert.equal(element('status').textContent,'Device unavailable');
  assert.equal(element('console-power').dataset.state,'unknown');
  assert.equal(element('console-power').textContent,'Console power: Unknown');
  assert.ok(buttons.every(b=>b.disabled));
  available=true;await poll();
  assert.ok(buttons.every(b=>!b.disabled));
  console.log('PASS: WiiWaker portal structure, all controller forms, delay association, passive polling, power indicator, background probe gating, offline recovery and feedback');
})().catch(err=>{console.error(err);process.exitCode=1;});

// SPDX-License-Identifier: GPL-3.0-only
// Test the real browser installer script with explicit DOM and fetch doubles.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const script = fs.readFileSync('web/installer.js','utf8');
const metadata={name:'WiiWaker',version:'1.0.0',chip:'esp32',app_offset:'0x10000',repository:'example/WiiWaker',commit:'a'.repeat(40)};
async function render(data,secure=true,serial=true) {
  const elements=new Map();
  const document={getElementById(id) {if(!elements.has(id))elements.set(id,{hidden:true,textContent:id==='version'?'Checking release…':'',setAttribute(k,v){this[k]=v}});return elements.get(id)}};
  let timer=0;
  // The custom element is immediately ready, so no timeout is needed here.
  const context={document,window:{isSecureContext:secure},navigator:serial?{serial:{}}:{},
    fetch:async()=>({ok:true,json:async()=>data}),
    customElements:{whenDefined:async()=>{}},setTimeout:()=>++timer,console:{error(){}}};
  await vm.runInNewContext(script,context);
  return id=>document.getElementById(id);
}
(async()=>{
  let $=await render(metadata);
  assert.equal($('installer').manifest,'firmware/v1.0.0/manifest.json');
  assert.equal($('installer').hidden,false);
  assert.equal($('factory-download').href,'firmware/v1.0.0/WiiWaker-full.bin');
  assert.equal($('app-download').href,'firmware/v1.0.0/WiiWaker-app.bin');
  assert.equal($('source').href,'https://github.com/example/WiiWaker/releases');
  assert.equal($('source-code').href,'https://github.com/example/WiiWaker/tree/'+'a'.repeat(40));
  assert.equal($('license').href,'firmware/v1.0.0/LICENSE');
  assert.equal($('third-party-notices').href,'firmware/v1.0.0/THIRD_PARTY_NOTICES.txt');
  assert.equal($('update-command').textContent,'esptool --chip esp32 --port PORT write-flash 0x10000 WiiWaker-app.bin');
  for(const bad of [{...metadata,name:'Other'},{...metadata,chip:'esp32c3'},{...metadata,app_offset:'0x0'},{...metadata,version:'1/2'}]){
    $=await render(bad);assert.equal($('downloads').hidden,true);assert.equal($('installer').hidden,true);assert.equal($('version').textContent,'Unavailable');
  }
  $=await render(metadata,false);assert.equal($('installer').hidden,true);assert.equal($('downloads').hidden,false);
  $=await render(metadata,true,false);assert.equal($('installer').hidden,true);assert.equal($('downloads').hidden,false);
  console.log('PASS: actual installer script, WiiWaker metadata, download paths, HTTPS/Web Serial gating and invalid metadata');
})().catch(err=>{console.error(err);process.exitCode=1;});

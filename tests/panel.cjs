const mqtt=require('mqtt'),assert=require('node:assert/strict');
const {chromium}=require("playwright-core");
const device='agitator-01',base='lab/v1/agitator/'+device+'/';
const pageAddress='http://127.0.0.1:18440/agitator/';
const crypto = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');
const dir = fs.mkdtempSync(path.join(require('node:os').tmpdir(),'agitator-test-'));
const deviceKey=crypto.randomBytes(32).toString('hex');
fs.writeFileSync(path.join(dir,'device.sha256'),crypto.createHash('sha256').update(deviceKey).digest('hex'));
const seed=crypto.randomBytes(32);
fs.writeFileSync(path.join(dir,'pairing.hex'),seed.toString('hex'));
const service=require('node:child_process').spawn(path.resolve(process.argv[2]),[],{cwd:dir,env:{...process.env,AGITATOR_DATA:dir},stdio:'ignore'});
process.on('exit',()=>{service.kill();fs.rmSync(dir,{recursive:true,force:true})});
(async()=>{
const browser=await chromium.launch({headless:true,timeout:12000});
const page=await browser.newPage({viewport:{width:390,height:844},hasTouch:true});
page.on('pageerror',e=>console.error(e.message));
let c;try {
 assert.equal(service.exitCode,null);
 await page.exposeFunction('deviceProof',nonce=>Array.from(crypto.createHmac('sha256',seed).update('PAIR').update(Buffer.from(nonce)).update('023').digest().subarray(0,16)));
 // Test offline setup with an ATT-sized fake BLE transport and real Web Crypto.
 const network='Lab Wi-Fi 01', password='test-credential-only';
 const challenge=Buffer.from([1,2,3,4,5,6,7,8,9,10,11,12]);
 const setup=crypto.createHmac('sha256',seed).update('WIFI').update(challenge).digest();
 let scans=0;
 await page.exposeFunction('nearbyNetworks',chunks=>{
  const msg=Buffer.from(chunks.flatMap(v=>v.slice(1)));
  const dec=crypto.createDecipheriv('aes-256-gcm',setup,msg.subarray(0,12));
  dec.setAAD(challenge);dec.setAuthTag(msg.subarray(-16));
  const request=Buffer.concat([dec.update(msg.subarray(12,-16)),dec.final()]);
  if(request[0])return null;
  assert.equal(request.toString(),'\x00SCAN-WIFI');
  scans++;
  const iv=crypto.randomBytes(12);
  const enc=crypto.createCipheriv('aes-256-gcm',setup,iv);
  enc.setAAD(Buffer.concat([Buffer.from('SCAN'),challenge]));
  const names=[network,'Лаборатория','manual','x'.repeat(32)];
  const plain=Buffer.from([names.length,...names.flatMap((name,i)=>[Buffer.byteLength(name),-42-i*10,...Buffer.from(name)])]);
  return Array.from(Buffer.concat([iv,enc.update(plain),enc.final(),enc.getAuthTag()]));
 });
 let leaked=false;
 page.on('request',req=>{
  const sent=JSON.stringify([req.url(),req.headers(),req.postData()]);
  if(sent.includes(network)||sent.includes(password))leaked=true;
 });
 const localNonce=Buffer.alloc(16,0x33);
 const localKey=crypto.createHmac('sha256',seed).update('CTRL').update(localNonce).digest();
 let localSequence=0,localNetwork;
 await page.exposeFunction('bleSnapshot',request=>{
  const snapshot=[++localSequence,s.revision,localSequence*1000,s.ack,s.result||'none',
   ['stopped','playing','paused','slowing'].indexOf(s.state),s.rpm_tenths,s.duration_s,0,0,0,-1000,1,1,s.slots,s.drive_tenths];
  if(localNetwork!==undefined)snapshot.push(localNetwork);
  const iv=crypto.randomBytes(12);
  const enc=crypto.createCipheriv('aes-256-gcm',localKey,iv);
  enc.setAAD(Buffer.concat([Buffer.from('STA1'),Buffer.from(request)]));
  return Array.from(Buffer.concat([iv,enc.update(JSON.stringify(snapshot)),enc.final(),enc.getAuthTag()]));
 });
 await page.exposeFunction('bleCommand',chunks=>{
  const msg=Buffer.from(chunks.flatMap(v=>v.slice(1)));
  const dec=crypto.createDecipheriv('aes-256-gcm',localKey,msg.subarray(0,12));
  dec.setAAD(Buffer.from('CMD1'));dec.setAuthTag(msg.subarray(-16));
  const command=Buffer.concat([dec.update(msg.subarray(12,-16)),dec.final()]).toString();
  operate(command,true);
 });
 await page.addInitScript(()=>{
  const uuid='9c7d1300-c1d4-4247-a391-f34b1b263fa2';
  window.parts=[];
  let nonce,scanData,index=-1;
  const proof={
   writeValueWithResponse:async part=>{nonce=Array.from(part)},
   readValue:async()=>new DataView(Uint8Array.from([2,...await window.deviceProof(nonce)]).buffer)
  };
  let frame=Array(16).fill(0x33),chunks=[];
  const local={
   readValue:async()=>new DataView(Uint8Array.from(frame).buffer),
   writeValueWithResponse:async part=>{
    if(part[0]===254){
     if(window.stall)return new Promise(()=>{});
     frame=await window.bleSnapshot(Array.from(part.slice(1)));return
    }
    if(!(part[0]&127))chunks=[];
    chunks.push(Array.from(part));
    if(part[0]&128)await window.bleCommand(chunks);
   }
  };
  const ble={
   gatt:{connected:true,connect:async()=>{frame=Array(16).fill(0x33);return ble},
         getPrimaryService:async id=>{if(id===uuid)return ble},disconnect:()=>{}},
   addEventListener:(event,fn)=>{if(event==='gattserverdisconnected')window.dropBLE=fn},
   getPrimaryService:async id=>{if(id===uuid)return ble},
   getCharacteristic:async id=>{if(id===uuid.replace('1300','1301'))return ble;if(id===uuid.replace('1300','1302'))return proof;if(id===uuid.replace('1300','1303'))return local},
   readValue:async()=>{
    if(index>=0){
     const n=index;index=-1;
     return new DataView(Uint8Array.from([(n+1)*18>=scanData.length?192:64,n,...scanData.slice(n*18,n*18+18)]).buffer);
    }
    return new DataView(Uint8Array.from([scanData?8:parts.length?2:0,1,2,3,4,5,6,7,8,9,10,11,12]).buffer);
   },
   writeValueWithResponse:async part=>{
    if(part[0]===255){index=part[1];return}
    if((part[0]&127)===0)window.parts=[];
    parts.push(Array.from(part));
    if(part[0]&128)scanData=await window.nearbyNetworks(parts);
   }
  };
  Object.defineProperty(navigator,'bluetooth',{value:{requestDevice:async options=>{
   if(options.filters[0].services[0]===uuid)return ble;
  }}});
 });
 await page.goto(pageAddress);
 await page.waitForSelector('#login');
 assert.equal(await page.locator('html').getAttribute('lang'),'ru');
 assert.equal(await page.locator('#near').innerText(),'Через Bluetooth');
 await page.click('#near');
 await page.fill('#code','024',{timeout:3500});
 await page.click('#pairSubmit');
 await page.waitForFunction(()=>document.querySelector('#error').textContent.includes('неверный'),null,{timeout:3500});
 assert(await page.locator('#panel').isHidden());
 await page.click('#near');
 await page.fill('#code','023',{timeout:3500});
 await page.click('#pairSubmit');
 await page.waitForSelector('#panel',{timeout:5000});
 async function routes(ble,wifi,active){
  await page.waitForFunction(([b,w])=>document.querySelector('#bleState').textContent===b&&
   document.querySelector('#wifiState').textContent===w,[ble,wifi],{timeout:4200});
  assert.deepEqual(await page.locator('.route[data-state=active]').evaluateAll(nodes=>nodes.map(el=>el.id)),
                   active?[active+'Route']:[]);
 }
 await routes('Настройка','Нет связи');
 assert.equal(await page.locator('#toggle').isDisabled(),true);
 assert(await page.evaluate(()=>!document.cookie.includes('agitator_session')));
 assert.equal((await page.context().cookies()).filter(c=>c.name==='agitator_session'&&c.secure&&c.httpOnly).length,1);
 await page.waitForFunction(()=>document.querySelector('#networks').options.length===6,null,{timeout:4200});
 assert((await page.locator('#networks').innerText()).includes('Лаборатория'));
 assert((await page.locator('#networks').innerText()).includes('-42 дБм'));
 await page.selectOption('#networks',{index:5});
 await page.fill('#ssid','Hidden');
 await page.click('#scan');
 await page.waitForFunction(()=>!document.querySelector('#scan').disabled,null,{timeout:4000});
 assert.equal(scans,2);
 await page.selectOption('#networks',network);
 assert.equal(await page.inputValue('#ssid'),network);
 assert(await page.locator('#ssid').isHidden());
 await page.fill('#wifiPassword',password);
 await page.click('#join');
 await page.waitForFunction(()=>document.querySelector('#wifiStatus').textContent.includes('Сеть Wi-Fi сохранена'),null,{timeout:3500});
 const parts=await page.evaluate(()=>window.parts);
 parts.forEach((v,i)=>{assert(v.length<=20);assert.equal(v[0],i|(i===parts.length-1?128:0))});
 const msg=Buffer.from(parts.flatMap(v=>v.slice(1)));
 const dec=crypto.createDecipheriv('aes-256-gcm',setup,msg.subarray(0,12));
 dec.setAAD(Buffer.from([1,2,3,4,5,6,7,8,9,10,11,12]));
 dec.setAuthTag(msg.subarray(-16));
 assert.deepEqual(Buffer.concat([dec.update(msg.subarray(12,-16)),dec.final()]),
                  Buffer.concat([Buffer.from([network.length]),Buffer.from(network+password)]));
 assert(!leaked);
 assert.equal(await page.inputValue('#wifiPassword'),'');
 await page.click('#closeSetup');
 console.log('Offline BLE workflow, encryption, framing and HTTP isolation passed.');
 c=await mqtt.connectAsync('ws://127.0.0.1:18441/',{clientId:device,username:device,password:deviceKey,protocolVersion:4,reconnectPeriod:0,connectTimeout:8000,will:{topic:base+'availability',payload:'offline',qos:1,retain:true}});
 const sub=await c.subscribeAsync(base+'command');assert.equal(sub[0].qos,0);
 const s={v:1,device,boot:'feed000000000001',revision:1,ack:0,seq:0,state:'stopped',oled_ok:true,nvs_ok:true,run:0,temp_c:null,interval_elapsed_ms:0,active_ms:0,pulses:0,presets:1,rpm_tenths:-219,duration_s:410,slots:[[2,40],...Array(9).fill(null)]};
 function sample(){s.ts_ms=Date.now();s.uptime_ms=++s.seq*1000;c.publish(base+'state',JSON.stringify(s))}
 let messages=0,delaySet=false;
 let reveals=0,receipts=0;
 s.reveal=true;
 Object.assign(s,{hb:1,rssi:-72,reset:1,wifi_drops:0,wifi_reason:0,mqtt_connections:1,publish_errors:0,confirmed:0});
 c.on('message',(topic,p,pk)=>{
  assert.equal(topic,base+'command'); assert(!pk.retain);assert.equal(pk.qos,0);
  if(p.toString()==='paired 098')return;
  if(p.toString().startsWith('seen ')){
   const [,boot,seq,uptime]=p.toString().split(' ');
   assert.equal(boot,s.boot);assert(+seq>s.confirmed);assert.equal(+uptime,seq*1000);
   receipts++;s.confirmed=+seq;return;
  }
  if(p.toString().includes(' reveal ')){
   const [boot,seq,revision,time,...args]=p.toString().split(' ');
   assert.equal(boot,s.boot);assert.equal(+revision,s.revision);assert(+time<=s.uptime_ms);
   assert.deepEqual(args,['reveal','0','0','0']);
   reveals++;c.publish(base+'pair',seq+' 098');return;
  }
  operate(p.toString(),false);
 });
 function operate(text,local){
  const [boot,seq,revision,time,action,rpm,seconds,slot]=text.split(' ');
  assert.equal(boot,local?localNonce.toString("hex").slice(0,16):s.boot);assert.equal(Number(revision),s.revision); messages++;
  if(action==='start'){s.rpm_tenths=+rpm;s.duration_s=+seconds;s.state='playing'}
  else if(action==='pause')s.state='paused';
  else if(action==='resume')s.state='playing';
  else if(action==='stop')s.state='stopped';
  else if(action==='save'){assert.equal(slot,'10');s.slots[9]=[s.rpm_tenths,s.duration_s]}
  else if(action==='load'){[s.rpm_tenths,s.duration_s]=s.slots[+slot-1]}
  else if(action==='set'){s.rpm_tenths=+rpm;s.duration_s=+seconds}
  else throw Error(action);
  if(delaySet&&action==='set'){
   delaySet=false;
   setTimeout(()=>{s.ack=+seq;s.result='ok';s.revision++;if(!local)sample()},650);
   return;
  }
  s.ack=+seq;s.result='ok';s.revision++;if(!local)sample()
 }
 sample();const interval=setInterval(sample,1000);interval.unref();
 await page.waitForFunction(()=>!document.querySelector('#toggle').disabled,null,{timeout:6000});
 await routes('Не подключён','Управление','wifi');
 assert(await page.isHidden('#localHint'));
  await page.waitForSelector('#signal',{timeout:3000});
  assert((await page.innerText('#signal')).includes('-72'));
  assert(receipts>0);
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth));
 const other=await browser.newPage({viewport:{width:360,height:720}});
 await other.goto(pageAddress);
 await other.click('#away',{timeout:6000});
 assert.equal(await other.locator('#near').isVisible(),false);
 await other.fill('#code','098');
 assert.equal(reveals,1);
 assert((await other.innerText('#how')).includes('Введите три цифры'));
 await other.click('#pairSubmit');
 await other.waitForSelector('#panel',{timeout:5000});
 await other.reload();await other.waitForSelector('#panel',{timeout:5000});
 await page.click('#browsers');
 page.once('dialog',d=>d.accept());
 await page.getByText('Отключить',{exact:true}).click({timeout:4000});
 await other.waitForSelector('#login',{timeout:4500});
 await other.close();
 await page.click('#closeDevices');
 await page.click('#wifi');
 await page.click('#find');
 await page.waitForFunction(()=>document.querySelector('#networks').options.length===6,null,{timeout:4200});
 await routes('Настройка','Управление','wifi');
 await page.click('#closeSetup');
 await routes('Не подключён','Управление','wifi');
 // On older firmware only the server can confirm the Wi-Fi path.
 await page.click('#direct');
 await routes('Управление','В сети','ble');
 await page.evaluate(()=>window.stall=true);
 await page.waitForSelector('#bleRoute[data-state=lost]',{timeout:6200});
 await routes('Нет связи','Нет данных');
 assert(await page.isDisabled('#toggle'));
 await page.evaluate(()=>{window.stall=false;window.dropBLE()});
 await routes('Не подключён','Управление','wifi');
 console.log('Online OLED code, independent browser cookies, persistence and revocation passed.');
 async function click(id,confirm){
  const previous=messages;await page.click('#'+id);if(confirm)await page.click('#confirm');
  else assert.equal(await page.locator('#check').isVisible(),false,id+' must use one tap');
  for(let j=0;j<100 && previous===messages;j++)await page.waitForTimeout(30);assert(messages>previous, id+' missing');await page.waitForFunction(()=>document.querySelector('#message').textContent.startsWith('Команда выполнена'),null,{timeout:6500})
 }
 async function exercise(){
  const settled=()=>page.waitForFunction(()=>document.querySelector('#sync').textContent==='Применяются сразу',null,{timeout:7500});
  assert.equal(await page.locator('#set').count(),0);
  const thumb=()=>page.locator('#speedRange').evaluate(el=>
   (el.getBoundingClientRect().width-24)*(el.value-el.min)/(el.max-el.min));
  await page.fill('#rpm','0,3');
  await page.waitForTimeout(300);assert.equal(messages,0);
  const startX=await thumb();
  await page.click('#less');assert.equal(await page.inputValue('#rpm'),'0,2');
  const lowerX=await thumb();assert(startX-lowerX>3);
  assert.equal(await page.getAttribute('#fineScale','aria-pressed'),'true');
  await page.click('#more');assert(await thumb()-lowerX>3);
  await settled();assert.equal(s.rpm_tenths,3);assert.equal(messages,1);
  await page.click('#fullScale');assert.equal(await page.getAttribute('#speedRange','max'),'1500');
  await page.waitForTimeout(300);assert.equal(messages,1);
  const bar=await page.locator('#speedRange').boundingBox();
  await page.mouse.move(bar.x+bar.width/2,bar.y+bar.height/2);
  await page.mouse.down();await page.mouse.move(bar.x+bar.width*.75,bar.y+bar.height/2,{steps:10});
  await page.waitForTimeout(350);assert.equal(messages,1);
  const finalRPM=Number(await page.inputValue('#speedRange'));
  await page.mouse.up();await settled();assert.equal(s.rpm_tenths,finalRPM);assert(finalRPM>400);
  assert.equal(messages,2);
  await page.fill('#rpm','0,3');
  await page.click('#reverse');assert.equal(await page.inputValue('#rpm'),'-0,3');
  await page.click('#zeroSpeed');assert.equal(await page.inputValue('#speedRange'),'0');
  await page.focus('#speedRange');
  for(let i=0;i<3;i++)await page.keyboard.press('ArrowRight');
  await page.click('button[data-add="0"]');await page.click('button[data-add="300"]');
  assert.equal(await page.inputValue('#minutes'),'05');
  await page.click('button[data-add="0"]');
  await settled();assert.equal(s.duration_s,0);
  const beforeDrag=messages;
  const field=page.locator('#seconds');
  await field.scrollIntoViewIfNeeded();
  const box=await field.boundingBox(),x=box.x+box.width/2,y=box.y+box.height/2;
  await page.mouse.move(x,y);await page.mouse.down();
  await page.mouse.move(x,y-46,{steps:10});
  await page.waitForTimeout(300);assert.equal(messages,beforeDrag);
  await page.mouse.up();await settled();assert.equal(s.duration_s,2);
  assert.equal(await field.inputValue(),'02');
  const touch=await page.context().newCDPSession(page);
  for(const [type,offset] of [['touchStart',0],['touchMove',20],['touchMove',45],['touchEnd',0]]){
   await touch.send('Input.dispatchTouchEvent',{type,touchPoints:type==='touchEnd'?[]:[{x,y:y+offset}]});
  }
  await touch.detach();
  assert.equal(await field.inputValue(),'00');
  await page.click('.roller:first-child button[data-step="-1"]');
  assert.equal(await page.inputValue('#hours'),'99');
  await page.click('.roller:first-child button[data-step="1"]');
  await page.fill('#seconds','09');await page.click('.roller:last-child button[data-step="1"]');
  await settled();
  assert.equal(await page.inputValue('#seconds'),'10');
  assert.equal(s.duration_s,10);assert.equal(s.rpm_tenths,3);assert.equal(s.state,'stopped');
  await click('toggle',false);assert.equal(s.rpm_tenths,3);assert.equal(s.duration_s,10);
  const beforeTaps=messages;
  for(let i=0;i<4;i++)await page.click('#more');
  await settled();assert.equal(messages,beforeTaps+1);assert.equal(s.rpm_tenths,7);
  assert.equal(s.duration_s,10);assert.equal(s.state,'playing');
  delaySet=true;
  await page.click('#more');
  await page.waitForFunction(()=>document.querySelector('#sync').textContent==='Отправка…');
  await page.click('#more');await page.click('#more');
  await settled();assert.equal(s.rpm_tenths,10);assert.equal(messages,beforeTaps+3);
  await page.click('button[data-add="60"]');await settled();assert.equal(s.duration_s,70);
  await page.click('#reverse');await settled();assert.equal(s.rpm_tenths,-10);
  await click('toggle',false);assert.equal(s.state,'paused');
  await click('toggle',false);assert.equal(s.state,'playing');
  const beforeStop=messages;
  await page.click('#less');await click('stop',false);assert.equal(s.state,'stopped');
  await page.waitForTimeout(300);assert.equal(messages,beforeStop+1);
  await page.selectOption('#slots','10');await click('save',true);
  await page.selectOption('#slots','1');await click('load',true);
  await page.fill('#rpm','0.5');await page.press('#rpm','Enter');await settled();assert.equal(s.rpm_tenths,5);
  const beforeInvalid=messages;
  await page.fill('#seconds','78');await page.press('#seconds','Enter');await page.waitForTimeout(300);
  assert.equal(messages,beforeInvalid);assert.equal(await field.inputValue(),'40');
  await page.fill('#rpm','150,1');await page.press('#rpm','Enter');await page.waitForTimeout(300);
  assert.equal(messages,beforeInvalid);assert.equal(s.rpm_tenths,5);
  await page.fill('#rpm','150,0');await page.press('#rpm','Enter');await settled();
  assert.equal(s.rpm_tenths,1500);assert(await page.isDisabled('#more'));
  await page.click('#less');await settled();assert.equal(s.rpm_tenths,1499);
  await page.click('#more');await settled();assert.equal(s.rpm_tenths,1500);
  await page.click('#reverse');await settled();assert.equal(s.rpm_tenths,-1500);
  assert(await page.isDisabled('#less'));
  assert.equal(await page.inputValue('#rpm'),'-150,0');
  assert(await page.locator('#rpm').evaluate(el=>el.scrollWidth<=el.clientWidth));
  assert.equal(await page.inputValue('#speedRange'),'-1500');
  if(c.connected){
   const original=page.viewportSize();
   for(const width of [320,360,375,390,412,480]){
    await page.setViewportSize({width,height:original.height});
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth &&
     ['rpm','speed','timer'].every(id=>{
      const el=document.getElementById(id);
      return el.scrollWidth<=el.clientWidth;
     })), 'speed controls overflow at '+width);
   }
   await page.setViewportSize(original);
  }
  s.state='slowing';s.drive_tenths=-742;s.revision++;
  if(c.connected)sample();
  await page.waitForFunction(()=>document.querySelector('#status').textContent==='Торможение',null,{timeout:4500});
  assert.equal(await page.innerText('#speed'),'-74,2');
  assert(await page.isDisabled('#toggle') && await page.isDisabled('#rpm') && !await page.isDisabled('#stop'));
  s.state='stopped';s.drive_tenths=0;s.revision++;
  if(c.connected)sample();
  await settled();
  assert.equal(await page.innerText('#speed'),'-150,0');
  await page.fill('#rpm','0,5');await page.press('#rpm','Enter');await settled();
 }
 await exercise();
 clearInterval(interval);await c.endAsync();
 await page.waitForFunction(()=>document.querySelector('#toggle').disabled,null,{timeout:6500});
 await routes('Не подключён','Нет связи');
 assert(await page.isVisible('#localHint'));
 console.log('Verified login, MQTT, mobile layout, offline lock and simulated commands:',messages);
 messages=0;s.ack=0;s.result='none';
 await page.click('#wifi');
 await page.click('#find');
 await page.waitForFunction(()=>document.querySelector('#networks').options.length===6,null,{timeout:4200});
 await page.click('#useLocal');
 await page.waitForFunction(()=>document.querySelector('#age').textContent.startsWith('Bluetooth'),null,{timeout:5500});
 await routes('Управление','Нет данных','ble');
 assert(await page.isHidden('#localHint'));
 assert(await page.locator('#radio').isHidden());
 assert.equal(await page.locator('#setup').isVisible(),false);
 await page.click('#direct');
 await page.waitForFunction(()=>document.querySelector('#toggle').disabled,null,{timeout:3000});
 await routes('Не подключён','Нет связи');
 localNetwork='offline';
 await page.click('#direct');
 await page.waitForFunction(()=>document.querySelector('#age').textContent.startsWith('Bluetooth'),null,{timeout:5500});
 await routes('Управление','Нет Wi-Fi','ble');
 await page.context().setOffline(true);
 localNetwork='wifi';
 await routes('Управление','Без сервера','ble');
 localNetwork='online';
 await routes('Управление','В сети','ble');
 localNetwork='offline';
 await routes('Управление','Нет Wi-Fi','ble');
 await exercise();
 await routes('Управление','Нет Wi-Fi','ble');
 const beforeClose=messages;
 await page.click('#more');
 await page.click('#direct');
 await page.waitForFunction(()=>document.querySelector('#toggle').disabled,null,{timeout:3000});
 await routes('Не подключён','Нет связи');
 await page.waitForTimeout(300);assert.equal(messages,beforeClose);
 console.log('Direct encrypted BLE status, all seven commands with no HTTP or MQTT, and disconnect lock passed.');
}finally{if(c?.connected)c.end(true);await browser.close()}
})().then(()=>process.exit(0)).catch(e=>{console.error(e.stack);process.exit(1)});

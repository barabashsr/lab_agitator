'use strict';
const $=id=>document.getElementById(id);
let paired=false,current=null,online=false,dirty=false,waiting=null,polling=false,confirming=null,sending=false;
const timeString=n=>[Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(i=>String(i).padStart(2,'0')).join(':');
const rpmString=n=>((n>0?'+':'')+(n/10).toFixed(1));
const notify=t=>$('message').textContent=t;
function lock(){
 $('setup').close();$('devices').close();closeBluetooth();
 paired=false;current=waiting=confirming=null;online=dirty=false;
 $('check').close();$('panel').hidden=$('browsers').hidden=true;$('login').hidden=false;
 back();
}
function unlock(){
 paired=true;
 $('panel').hidden=$('browsers').hidden=false;$('login').hidden=true;
 $('error').textContent=$('code').value='';
 poll();
}
let onlinePair=false,mode='',proofChannel,checking=false;
function back(){
 mode='';proofChannel=null;closeBluetooth();
 $('loginTitle').textContent='Pair this browser';
 $('code').value=$('error').textContent='';
 $('choices').hidden=false;$('pairForm').hidden=true;
 $('near').disabled=!navigator.bluetooth;$('away').disabled=!onlinePair;
}
function enter(method){
 mode=method;
 $('loginTitle').textContent=method==='ble'?'Bluetooth pairing':'Online pairing';
 $('how').textContent=method==='ble'
  ?'Read the six digits on the stopped agitator. Enter them before the countdown ends.'
  :'On the stopped agitator, highlight PRESETS without opening it. Hold the knob for two seconds and release. Enter the code, or ask someone there to read it to you.';
 $('choices').hidden=true;$('pairForm').hidden=false;
 $('error').textContent=$('code').value='';
 $('code').focus();
}
async function discover(){
 if(paired||checking)return;
 checking=true;
 try{
  const data=await request('session');
  if(paired)return;
  if(data.paired){if(!mode)unlock();return}
  onlinePair=data.online;
  $('presence').textContent=onlinePair?'Online':'Offline';
  $('presence').dataset.live=onlinePair?'yes':'no';
  $('away').disabled=!onlinePair;
  $('awayHint').textContent=onlinePair?'From anywhere · Ask someone near the agitator to read the code.':'Available once the agitator connects to the server.';
  $('away').classList.toggle('primary',onlinePair);
  $('near').classList.toggle('primary',!onlinePair);
 }catch{
  $('presence').textContent='No server';$('presence').dataset.live='no';
  onlinePair=false;$('away').disabled=true;
 }finally{checking=false}
}
$('away').onclick=()=>enter('online');
$('cancelPair').onclick=back;
$('near').onclick=async()=>{
 const ticket=++session;
 $('near').disabled=true;
 $('error').textContent='Select Agitator 01 in the Bluetooth picker.';
 try{
  const service=await connectBLE(ticket);
  if(!service||ticket!==session)return;
  const control=await service.getCharacteristic(characteristicID);
  const proof=await service.getCharacteristic(serviceID.replace('1300','1302'));
  const {nonce}=await request('challenge',{});
  if(ticket!==session)return;
  await proof.writeValueWithResponse(unhex(nonce));
  if(ticket!==session)return;
  channel=control;proofChannel=proof;enter('ble');
 }catch(e){
  if(ticket===session){
   back();$('error').textContent=e.name==='NotFoundError'?'No device selected. Check the five-minute Bluetooth window.':e.message||'Reconnect and try again.';
  }
 }finally{$('near').disabled=!navigator.bluetooth}
};
$('pairForm').onsubmit=async e=>{
 e.preventDefault();
 const ticket=session,body={mode,code:$('code').value};
 $('pairSubmit').disabled=$('cancelPair').disabled=true;
 $('error').textContent='';
 try{
  if(mode==='ble'){
   const reply=await proofChannel.readValue();
   if(reply.byteLength!==17||reply.getUint8(0)!==2)throw Error('No active code. Return to the stopped home screen and try again.');
   body.proof=hex(new Uint8Array(reply.buffer,reply.byteOffset+1,16));
  }
  if(ticket!==session)return;
  await request('pair',body);
  const wifi=body.mode==='ble'&&ticket===session&&!onlinePair;
  unlock();
  if(wifi){
   $('setup').showModal();showNetwork();
  }else closeBluetooth();
 }catch(e){
  if(ticket===session){
   if(mode==='ble')back();
   $('code').value='';$('error').textContent=e.message;
  }
 }finally{$('pairSubmit').disabled=$('cancelPair').disabled=false}
};
async function listDevices(){
 try{
  const devices=await request('devices');
  $('deviceList').replaceChildren();$('deviceError').textContent='';
  for(const d of devices.sort((a,b)=>b.since.localeCompare(a.since))){
   const row=document.createElement('div'),label=document.createElement('div'),time=document.createElement('small'),remove=document.createElement('button');
   row.className='split';label.textContent=d.current?'This browser':d.label;
   time.textContent=new Date(d.since).toLocaleString();label.append(time);
   remove.className='link';remove.textContent=d.current?'Sign out':'Remove';
   remove.onclick=async()=>{
    if(!confirm(d.current?'Sign out of this browser? You will need another code.':'Remove remote access for this browser?'))return;
    try{await request('revoke',{id:d.id});if(d.current)lock();else listDevices()}
    catch(e){$('deviceError').textContent=e.message}
   };
   row.append(label,remove);$('deviceList').append(row);
  }
 }catch(e){$('deviceError').textContent=e.message}
}
$('browsers').onclick=()=>{$('devices').showModal();listDevices()};
$('closeDevices').onclick=()=>$('devices').close();
$('rpm').oninput=$('time').oninput=()=>{dirty=true};
function reset(){
 if(!current)return;
 $('rpm').value=(current.rpm_tenths/10).toFixed(1);
 $('time').value=timeString(current.duration_s); dirty=false;
}
$('revert').onclick=reset;
function buttons(){
 const blocked=!online||sending||!!waiting;
 for(const id of ['set','toggle','load','save'])$(id).disabled=blocked;
 $('stop').disabled=!online||current?.state==='stopped';
 if(!current)return;
 $('toggle').textContent=({playing:'Pause',paused:'Resume',stopped:'Start'})[current.state];
 $('load').disabled=blocked||!current.slots?.[$('slots').selectedIndex];
 $('save').disabled=blocked||!current.nvs_ok;
}
$('slots').onchange=buttons;
function draw(data){
 const s=data.sample;
 online=!!(s&&data.live&&s.oled_ok&&s.revision);
 $('status').textContent=online?s.state:(data.live?'Panel unavailable':'Offline');
 $('status').dataset.live=online?'yes':'no';
 $('age').textContent=s?'Seen '+new Date(data.received).toLocaleTimeString():'No samples yet';
 if(s){
  if(current?.boot!==s.boot){dirty=false;waiting=null}
  current=s;
  $('speed').textContent=rpmString(s.rpm_tenths);
  $('timerLabel').textContent=!s.duration_s?'Elapsed':s.state==='stopped'?'Duration':'Remaining';
  $('timer').textContent=timeString(s.duration_s?s.duration_s-Math.floor(s.interval_elapsed_ms/1000):Math.floor(s.active_ms/1000));
  $('progress').value=s.duration_s?s.interval_elapsed_ms/(1000*s.duration_s):0;
  $('probe').textContent=s.temp_c==null?'No probe':s.temp_c.toFixed(1)+' °C';
  $('run').textContent='Run '+s.run+' · '+s.presets+'/10 saved';
  if(!dirty)reset();
  (s.slots||[]).forEach((v,i)=>{
    const text='P'+(i+1)+'   '+(v?rpmString(v[0])+' RPM   '+timeString(v[1]):'Empty');
    if(!$('slots').options[i])$('slots').add(new Option(text,i+1));
    else if($('slots').options[i].text!==text)$('slots').options[i].text=text;
  });
 }
 if(!online)notify(s?'Last observation only. Controls locked.':'Waiting for the device to connect over Wi-Fi.');
 else if(waiting&&s.ack===waiting.seq){
  notify(s.result==='ok'?'Confirmed by the controller.':'Rejected by the controller · '+s.result);
  if(s.result==='ok'&&['load','set','start'].includes(waiting.action))reset();
  waiting=null;
 }else if(waiting&&Date.now()-waiting.time>6000){notify('No confirmation. Check the current state before retrying.');waiting=null}
 else if(!waiting&&/Waiting for the device|Last observation|Contact lost/.test($('message').textContent))notify('');
 buttons();
}
async function request(path,body){
 const headers={'X-Agitator-Request':'panel'};
 if(body)headers['Content-Type']='application/json';
 const response=await fetch('api/'+path,{credentials:'same-origin',method:body?'POST':'GET',headers,body:body?JSON.stringify(body):undefined,cache:'no-store',signal:AbortSignal.timeout(4500)});
 if(response.status===401){lock();$('error').textContent='Pair this browser to continue.';throw Error('Locked')}
 if(!response.ok)throw Error([409,429].includes(response.status)?await response.text():'Server unavailable.');
 return response.json();
}
async function poll(){
 if(!paired||polling)return;polling=true;
 try{
  const data=await request('state');if(!paired)return;
  draw(data);
 }catch(e){if(paired){online=false;buttons();$('status').textContent='Disconnected';$('status').dataset.live='no';notify('Contact lost. Motion is unknown.');$('error').textContent=e.message}}
 finally{polling=false}
}
function prepare(action){
 if(!online||!current)return;
 const body={action,boot:current.boot,revision:current.revision};
 if(action==='pause'||action==='stop')return send(body);
 let detail='';
 if(action==='set'||action==='start'){
  const speed=$('rpm').valueAsNumber, time=$('time').value;
  if(!$('rpm').checkValidity()||!/^\d\d:[0-5]\d:[0-5]\d$/.test(time))return notify('Enter −99.9 to 99.9 RPM and time as hh:mm:ss.');
  body.rpm=Math.round(speed*10);body.seconds=time.split(':').reduce((n,i)=>n*60+Number(i),0);
  if(action==='start'&&!body.rpm)return notify('Set a nonzero speed to start.');
  detail=rpmString(body.rpm)+' RPM · '+(body.seconds?time:'continuous')+'. ';
 }else if(action==='load'||action==='save'){
  body.slot=Number($('slots').value);
  detail=action==='save'?'Save the device’s current settings to P'+body.slot+' and replace its contents. Unapplied edits are excluded.':'Stop any current run and load P'+body.slot+'. ';
 }else if(action==='resume')detail='Resume at '+rpmString(current.rpm_tenths)+' RPM. ';
 if(['resume','start'].includes(action)||(action==='set'&&current.state==='playing'))detail+='Confirm the rotating area is clear. The run continues if contact is lost.';
 $('question').textContent=({load:'Load preset?',save:'Save preset?',resume:'Resume rotation?',start:'Start rotation?',set:'Apply settings?'})[action];
 $('details').textContent=detail;confirming=body;$('check').returnValue='cancel';$('check').showModal();
}
$('check').onclose=()=>{if(confirming&&$('check').returnValue==='yes')send(confirming);confirming=null};
async function send(body){
 if(!online||body.boot!==current.boot||body.revision!==current.revision)return notify('Settings changed. Review and retry.');
 sending=true;buttons();notify('Sending request…');
 try{const response=await request('command',body);waiting={seq:response.seq,action:body.action,time:Date.now()};notify('Waiting for confirmation…')}
 catch(e){notify(e.message+' Verify the device before retrying.')}
 finally{sending=false;buttons();poll()}
}
$('toggle').onclick=()=>prepare(({stopped:'start',playing:'pause',paused:'resume'})[current.state]);
for(const id of ['load','save','stop','set'])$(id).onclick=()=>prepare(id);
setInterval(poll,1000);

// Wi-Fi commissioning stays local to the phone and ESP32. Only a random challenge goes to the server.
const serviceID='9c7d1300-c1d4-4247-a391-f34b1b263fa2';
const characteristicID=serviceID.replace('1300','1301');
const utf8=new TextEncoder();
let bleDevice,channel,session=0;
function closeBluetooth(){
 session++;
 channel=null;
 $('wifiPassword').value='';
 $('wifiFields').hidden=true;
 $('find').hidden=false;
 $('join').disabled=false;
 if(bleDevice?.gatt.connected)bleDevice.gatt.disconnect();
 bleDevice=null;
}
const feedback=text=>$('wifiStatus').textContent=text;
$('wifi').onclick=()=>{
 closeBluetooth();
 $('setup').showModal();
 $('find').disabled=!navigator.bluetooth;
 feedback(navigator.bluetooth?'':'Open this page in Chrome on Android and enable Bluetooth.');
};
$('closeSetup').onclick=()=>$('setup').close();
$('setup').onclose=closeBluetooth;
async function connectBLE(ticket){
 const device=await navigator.bluetooth.requestDevice({filters:[{services:[serviceID]}]});
 if(ticket!==session)return;
 bleDevice=device;
 device.addEventListener('gattserverdisconnected',()=>{
  if(ticket!==session)return;
  const message='Bluetooth disconnected. If five minutes have passed, reset the stopped board with motor power off.';
  if(paired){closeBluetooth();feedback(message)}
  else{back();$('error').textContent=message}
 },{once:true});
 const server=await device.gatt.connect();
 if(ticket!==session){server.disconnect();return}
 return server.getPrimaryService(serviceID);
}
function showNetwork(){
 $('find').hidden=true;$('wifiFields').hidden=false;
 feedback('Connected to Agitator 01. Enter the network details.');
}
$('find').onclick=async()=>{
 const ticket=++session;
 $('find').disabled=true;
 feedback('Choose Agitator 01 in the Bluetooth picker.');
 try{
  const service=await connectBLE(ticket);
  if(!service||ticket!==session)return;
  const control=await service.getCharacteristic(characteristicID);
  if(ticket!==session)return;
  channel=control;showNetwork();
 }catch(e){
  if(ticket===session){
   closeBluetooth();
   feedback(e.name==='NotFoundError'?'No device selected. Check Bluetooth and the five-minute window.':'Unable to connect. Check Bluetooth permissions and try again.');
  }
 }finally{$('find').disabled=false}
};
const hex=data=>Array.from(data,v=>v.toString(16).padStart(2,'0')).join('');
const unhex=text=>Uint8Array.from(text.match(/../g),v=>parseInt(v,16));
async function sealNetwork(challenge,ssid,password){
 const {key}=await request('wifi',{challenge:hex(challenge)});
 const secret=await crypto.subtle.importKey('raw',unhex(key),'AES-GCM',false,['encrypt']);
 const iv=crypto.getRandomValues(new Uint8Array(12));
 const plaintext=new Uint8Array([ssid.length,...ssid,...password]);
 try{
  const ciphertext=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:challenge},secret,plaintext);
  return new Uint8Array([...iv,...new Uint8Array(ciphertext)]);
 }finally{plaintext.fill(0)}
}
$('join').onclick=async()=>{
 const ticket=session,control=channel;
 if(!control||!paired)return;
 if(online&&current?.state!=='stopped')return feedback('Stop the agitator before changing Wi-Fi.');
 const ssid=utf8.encode($('ssid').value),password=utf8.encode($('wifiPassword').value);
 if(!ssid.length||ssid.length>32||ssid.includes(0))return feedback('Network name must be 1–32 bytes.');
 if(password.length<8||password.length>63||password.includes(0))return feedback('Password must be 8–63 bytes.');
 $('join').disabled=true;
 feedback('Connecting… This can take 20 seconds.');
 try{
  const hello=await control.readValue();
  if(hello.byteLength!==13)throw Error('Invalid response');
  if(hello.getUint8(0)===1)return feedback('Already connecting. Wait a few seconds.');
  const challenge=new Uint8Array(hello.buffer,hello.byteOffset+1,12);
  const payload=await sealNetwork(challenge,ssid,password);
  $('wifiPassword').value='';
  for(let offset=0;offset<payload.length;offset+=19){
   if(ticket!==session)return;
   const last=offset+19>=payload.length;
   const part=new Uint8Array([offset/19|(last?128:0),...payload.slice(offset,offset+19)]);
   await control.writeValueWithResponse(part);
  }
  for(let i=0;i<60;i++){
   await new Promise(resolve=>setTimeout(resolve,500));
   if(ticket!==session)return;
   const response=await control.readValue();
   if(ticket!==session)return;
   const code=response.getUint8(0);
   if(code===1)continue;
   if(code===2){closeBluetooth();feedback('Wi-Fi saved. The panel will update when the controller reaches the server.');return}
   feedback(({3:'Connection failed. Check the name, password and 2.4 GHz coverage.',
    4:'Stop the agitator and retry within the five-minute window.',
    5:'Could not save this network. Previous settings kept.',
    6:'Setup credentials did not match. Check the board profile.'})[code]||'No confirmation. Reconnect and check the panel.');
   return;
  }
  feedback('No confirmation. Check the panel before retrying.');
 }catch{
  if(ticket===session){closeBluetooth();feedback('Could not confirm setup. Check the panel and reconnect if needed.')}
 }finally{
  password.fill(0);
  if(ticket===session)$('join').disabled=false;
 }
};

if(!navigator.bluetooth)$('nearHint').textContent='For Bluetooth setup, open this page in Chrome on Android. Online pairing works here without Bluetooth.';
back();discover();setInterval(discover,4000);

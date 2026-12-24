'use strict';
const $=id=>document.getElementById(id);
let paired=false,current=null,online=false,waiting=null,polling=false,confirming=null;
const timeString=n=>[Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(i=>String(i).padStart(2,'0')).join(':');
const rpmString=n=>((n>0?'+':'')+(n/10).toFixed(1).replace('.',','));
const notify=t=>$('message').textContent=t;
function errorText(e){
 return /[а-яё]/i.test(e.message)?e.message.trim():'Не удалось подключиться. Проверьте связь и повторите попытку.';
}
function lock(){
 $('setup').close();$('devices').close();closeBluetooth();
 paired=false;resetTransport();
 $('check').close();$('panel').hidden=$('browsers').hidden=true;$('login').hidden=false;
 back();
}
function unlock(){
 paired=true;
 showRoutes('checking');
 $('panel').hidden=$('browsers').hidden=false;$('login').hidden=true;
 $('error').textContent=$('code').value='';
 poll();
}
let onlinePair=false,canReveal=false,mode='',proofChannel,checking=false;
function back(){
 mode='';proofChannel=null;closeBluetooth();
 $('loginTitle').textContent='Подключение';
 $('code').value=$('error').textContent='';
 $('choices').hidden=false;$('pairForm').hidden=true;
 $('near').disabled=!navigator.bluetooth;$('away').disabled=!onlinePair;
}
function enter(method){
 mode=method;
 $('retryCode').hidden=true;
 $('code').disabled=$('pairSubmit').disabled=false;
 $('loginTitle').textContent=method==='ble'?'Через Bluetooth':'Через интернет';
 $('how').textContent=method==='ble'
  ?'Введите три цифры с экрана мешалки до конца отсчёта. На каждый код даётся одна попытка.'
  :'На остановленной мешалке выделите PRESETS, не открывая меню. Удерживайте ручку две секунды и отпустите. Введите код с экрана или попросите человека рядом с мешалкой прочитать его вам.';
 $('choices').hidden=true;$('pairForm').hidden=false;
 $('error').textContent=$('code').value='';
 if(method==='online'&&canReveal)requestDisplay();
 else $('code').focus();
}
async function requestDisplay(){
 const ticket=session;
 $('how').textContent='Запрашиваем код на экране мешалки…';
 $('error').textContent=$('code').value='';
 $('retryCode').hidden=$('code').disabled=$('pairSubmit').disabled=true;
 try{
  const result=await request('reveal',{});
  const deadline=Date.now()+6000;
  while(!result.manual&&ticket===session){
   if((await request('session')).ready)break;
   if(Date.now()>deadline)throw Error('Мешалка не ответила. Выйдите из меню и повторите запрос.');
   await new Promise(resolve=>setTimeout(resolve,350));
  }
  if(ticket!==session)return;
  $('how').textContent='Введите три цифры с экрана мешалки. Если вы далеко, попросите человека рядом прочитать код. На каждый код даётся одна попытка.';
 }catch(e){
  if(ticket!==session)return;
  $('error').textContent=errorText(e);
  $('how').textContent='Для ручного подключения остановите мешалку, выделите PRESETS на главном экране и удерживайте ручку две секунды.';
  $('retryCode').hidden=false;
 }finally{
  if(ticket===session){
   $('code').disabled=$('pairSubmit').disabled=false;
   $('code').focus();
  }
 }
}
$('retryCode').onclick=requestDisplay;
async function discover(){
 if(paired||checking)return;
 checking=true;
 try{
  const data=await request('session');
  if(paired)return;
  if(data.paired){if(!mode)unlock();return}
  onlinePair=data.online;
  canReveal=data.reveal;
  $('presence').textContent=onlinePair?'В сети':'Нет связи';
  $('presence').dataset.live=onlinePair?'yes':'no';
  $('away').disabled=!onlinePair;
  $('awayHint').textContent=onlinePair?(canReveal?'Код появится на экране остановленной мешалки. Выйдите из меню перед запросом.':'Попросите человека рядом с мешалкой прочитать код с экрана.'):'Доступно, когда мешалка подключена к серверу.';
  $('away').classList.toggle('primary',onlinePair);
  $('near').classList.toggle('primary',!onlinePair);
 }catch{
  $('presence').textContent='Нет сервера';$('presence').dataset.live='no';
  onlinePair=false;$('away').disabled=true;
 }finally{checking=false}
}
$('away').onclick=()=>enter('online');
$('cancelPair').onclick=back;
$('near').onclick=async()=>{
 const ticket=++session;
 $('near').disabled=true;
 $('error').textContent='Выберите Agitator 01 в списке устройств Bluetooth.';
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
   back();$('error').textContent=e.name==='NotFoundError'?'Устройство не выбрано. Включите Bluetooth и подойдите ближе.':errorText(e);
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
   if(reply.byteLength!==17||reply.getUint8(0)!==2)throw Error('Код недоступен. Остановите мешалку, выйдите из меню и повторите попытку.');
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
   else if(canReveal)$('retryCode').hidden=false;
   $('code').value='';$('error').textContent=errorText(e);
  }
 }finally{$('pairSubmit').disabled=$('cancelPair').disabled=false}
};
async function listDevices(){
 try{
  const devices=await request('devices');
  $('deviceList').replaceChildren();$('deviceError').textContent='';
  for(const d of devices.sort((a,b)=>b.since.localeCompare(a.since))){
   const row=document.createElement('div'),label=document.createElement('div'),time=document.createElement('small'),remove=document.createElement('button');
   row.className='split';label.textContent=d.current?'Этот браузер':(d.label==='Browser'?'Браузер':d.label);
   time.textContent=new Date(d.since).toLocaleString('ru-RU');label.append(time);
   remove.className='link';remove.textContent=d.current?'Выйти':'Отключить';
   remove.onclick=async()=>{
    if(!confirm(d.current?'Выйти из этого браузера? Для повторного входа понадобится новый код.':'Отозвать доступ у этого браузера?'))return;
    try{await request('revoke',{id:d.id});if(d.current)lock();else listDevices()}
    catch(e){$('deviceError').textContent=errorText(e)}
   };
   row.append(label,remove);$('deviceList').append(row);
  }
 }catch(e){$('deviceError').textContent=errorText(e)}
}
$('browsers').onclick=()=>{$('devices').showModal();listDevices()};
$('closeDevices').onclick=()=>$('devices').close();
// Preview partial input locally. Send only completed changes, in integer tenths and seconds.
const clamp=(v,min,max)=>Math.max(min,Math.min(max,v));
const pad=n=>String(n).padStart(2,'0');
const wheels=[...document.querySelectorAll('.roller')];
const speedLimit=1500;
function readSpeed(){
 const raw=$('rpm').value.trim().replace(',','.').replace('−','-');
 if(!/^[+-]?\d{1,3}(?:\.\d)?$/.test(raw))return null;
 const n=Math.round(Number(raw)*10);
 return Math.abs(n)<=speedLimit?n:null;
}
const slider=$('speedRange');
const scaleLabels=document.querySelectorAll('.scale span');
function setScale(fine,center,anchor=25){
 // Fifty 0.1 RPM steps keep a single nudge visible on a phone.
 const min=fine?clamp(center-anchor,-speedLimit,speedLimit-50):-speedLimit;
 const max=fine?min+50:speedLimit;
 slider.min=min;slider.max=max;
 $('fineScale').setAttribute('aria-pressed',String(fine));
 $('fullScale').setAttribute('aria-pressed',String(!fine));
 [min,(min+max)/2,max].forEach((value,i)=>{
  scaleLabels[i].textContent=value?rpmString(value).replace('-','−'):'0';
 });
}
function displaySpeed(n){
 if(n<+slider.min||n>+slider.max)setScale(false);
 slider.value=n;
 slider.setAttribute('aria-valuetext',rpmString(n)+' об/мин');
 const percent=v=>clamp(100*(v-slider.min)/(slider.max-slider.min),0,100);
 slider.style.setProperty('--from',percent(Math.min(n,0))+'%');
 slider.style.setProperty('--to',percent(Math.max(n,0))+'%');
 $('less').disabled=n<=-speedLimit;
 $('more').disabled=n>=speedLimit;
}
function writeSpeed(n){
 n=clamp(n,-speedLimit,speedLimit);
 $('rpm').value=(n/10).toFixed(1).replace('.',',');
 displaySpeed(n);
}
function editSpeed(n){writeSpeed(n);commitEdit()}
function nudge(delta){
 const n=readSpeed()??+slider.value;
 // Keep the thumb near its previous position as the scale zooms in.
 if(+slider.max-slider.min>50)setScale(true,n,Math.round((n+speedLimit)*25/speedLimit));
 if(n+delta<+slider.min||n+delta>+slider.max)setScale(true,n);
 editSpeed(n+delta);
}
for(const id of ['fullScale','fineScale'])$(id).onclick=()=>{
 const n=Number(slider.value);
 setScale(id==='fineScale',n);
 displaySpeed(n);
};
$('rpm').onfocus=e=>e.target.select();
$('rpm').oninput=()=>{preview();const n=readSpeed();if(n!==null)displaySpeed(n)};
$('rpm').onblur=()=>{const n=readSpeed();if(n!==null)writeSpeed(n);finishTyping()};
$('rpm').onkeydown=e=>{
 if(e.key==='Enter')return e.target.blur();
 if(e.key==='ArrowUp'||e.key==='ArrowDown'){
  e.preventDefault();nudge(e.key==='ArrowUp'?1:-1);
 }
};
slider.oninput=()=>{writeSpeed(Number(slider.value));preview()};
// Returning to the original value can end a drag without firing change.
slider.onchange=slider.onpointerup=()=>{if(dirty)commitEdit()};
slider.onpointercancel=reset;
$('less').onclick=()=>nudge(-1);
$('more').onclick=()=>nudge(1);
$('reverse').onclick=()=>editSpeed(-(readSpeed()??0));
$('zeroSpeed').onclick=()=>editSpeed(0);
function readTime(){
 let total=0;
 for(const wheel of wheels){
  const v=wheel.querySelector('input').value;
  if(!/^\d{1,2}$/.test(v)||Number(v)>Number(wheel.dataset.max))return null;
  total=total*60+Number(v);
 }
 return total;
}
function showTime(){
 for(const wheel of wheels){
  const v=Number(wheel.querySelector('input').value),count=Number(wheel.dataset.max)+1;
  for(const button of wheel.querySelectorAll('button')){
   button.textContent=pad((v+Number(button.dataset.step)+count)%count);
  }
 }
 const value=readTime();
 $('duration').textContent=value===null?'Проверьте время':value?timeString(value):'Без таймера';
 $('timeNote').textContent=value===0?'При 00:00:00 мешалка работает без таймера.':'Изменение времени запускает отсчёт заново.';
}
function writeTime(seconds){
 timeString(seconds).split(':').forEach((value,i)=>wheels[i].querySelector('input').value=value);
 showTime();
}
for(const button of document.querySelectorAll('[data-add]')){
 button.onclick=()=>{
  const delta=Number(button.dataset.add);
  writeTime(delta?Math.min(359999,(readTime()??0)+delta):0);
  commitEdit();
 };
}
for(const wheel of wheels){
 const dial=wheel.querySelector('.dial'),field=wheel.querySelector('input');
 const count=Number(wheel.dataset.max)+1;
 function move(delta,dragging=false){
  const base=Number(field.value)||0;
  field.value=pad(((base+delta)%count+count)%count);
  showTime();
  if(dragging)preview();else commitEdit();
 }
 field.onfocus=()=>field.select();
 field.oninput=()=>{field.value=field.value.replace(/\D/g,'');preview();showTime()};
 field.onblur=()=>{if(field.value&&Number(field.value)<count)field.value=pad(Number(field.value));showTime();finishTyping()};
 field.onkeydown=e=>{
  if(e.key==='Enter')return field.blur();
  if(e.key!=='ArrowUp'&&e.key!=='ArrowDown')return;
  e.preventDefault();move(e.key==='ArrowUp'?1:-1);
 };
 dial.addEventListener('wheel',e=>{
  if(!e.deltaY)return;
  e.preventDefault();move(Math.sign(e.deltaY));
 },{passive:false});
 let drag=null,skipClick=false;
 dial.addEventListener('pointerdown',e=>{
  if(!e.isPrimary||e.button!==0)return;
  skipClick=false;
  e.target.setPointerCapture(e.pointerId);
  drag={id:e.pointerId,y:e.clientY,steps:0};
 });
 dial.addEventListener('pointermove',e=>{
  if(drag?.id!==e.pointerId)return;
  const steps=Math.trunc((drag.y-e.clientY)/19);
  if(steps===drag.steps)return;
  e.preventDefault();
  if(!skipClick){
   if(document.activeElement===field)field.blur();
   skipClick=true;
  }
  move(steps-drag.steps,true);drag.steps=steps;
 });
 const release=e=>{
  if(!drag||drag.id!==e.pointerId)return;
  drag=null;
  if(!skipClick||!dirty)return;
  if(e.type==='pointerup')commitEdit();else reset();
 };
 for(const event of ['pointerup','pointercancel','lostpointercapture'])dial.addEventListener(event,release);
 dial.addEventListener('click',e=>{
  if(skipClick&&e.detail){e.preventDefault();skipClick=false;return}
  if(e.target.dataset.step)move(Number(e.target.dataset.step));
 });
}
// Keep at most one newer edit while the device acknowledges a SET. Never
// retry a failed write or carry a draft over to a different connection.
let dirty=false,editTimer,readyAt=0;
function discardEdit(){
 clearTimeout(editTimer);dirty=false;readyAt=0;
}
function reset(){
 discardEdit();
 if(current){
  writeSpeed(current.rpm_tenths);
  writeTime(current.duration_s);
 }
 buttons();
}
function preview(){
 discardEdit();
 dirty=online&&!$('editor').disabled;
 buttons();
}
function finishTyping(){
 if(dirty&&!readyAt)commitEdit();
}
function commitEdit(){
 preview();
 if(!dirty)return;
 if(readSpeed()===null||readTime()===null){
  reset();return notify('Изменения отменены. Проверьте скорость и время.');
 }
 readyAt=Date.now()+200;
 editTimer=setTimeout(flushEdit,200);
}
function flushEdit(){
 if(!dirty||!readyAt||waiting)return;
 if(!online||document.hidden||Date.now()-readyAt>4500)return reset();
 if(Date.now()<readyAt){
  clearTimeout(editTimer);editTimer=setTimeout(flushEdit,readyAt-Date.now());return;
 }
 if(readSpeed()===current.rpm_tenths&&readTime()===current.duration_s)return reset();
 prepare('set');
}
document.addEventListener('visibilitychange',()=>{if(document.hidden&&dirty)reset()});
function buttons(){
 const slowing=current?.state==='slowing';
 const blocked=!online||!!waiting||slowing;
 $('toggle').disabled=blocked;
 $('editor').disabled=!online||slowing||!!(waiting&&waiting.action!=='set');
 $('sync').textContent=!online?'Нет связи':slowing?'Торможение':dirty?'Изменение…':waiting?.action==='set'?'Отправка…':'Применяются сразу';
 $('sync').dataset.pending=dirty||waiting?.action==='set'?'yes':'no';
 $('stop').disabled=!online||current?.state==='stopped';
 $('wifi').disabled=online&&current?.state!=='stopped';
 if(!current){$('load').disabled=$('save').disabled=true;return}
 $('toggle').textContent=({playing:'Пауза',paused:'Продолжить',stopped:'Пуск',slowing:'Торможение…'})[current.state];
 $('load').disabled=blocked||dirty||!current.slots?.[$('slots').selectedIndex];
 $('save').disabled=blocked||dirty||!current.nvs_ok;
}
$('slots').onchange=buttons;
// The active path is the one delivering fresh readings. A BLE setup session
// and the phone's own Wi-Fi connection say nothing about command routing.
let health='checking',expiry;
function route(id,state,text){
 const card=$(id+'Route'),label=$(id+'State');
 if(card.dataset.state!==state)card.dataset.state=state;
 if(label.textContent!==text)label.textContent=text;
}
function showRoutes(next=health){
 health=next;
 const live=health==='live',checking=health==='checking';
 const active=online?['active','Управление']:['connected','Только данные'];
 if(link){
  if(live)route('ble',...active);
  else if(checking)route('ble','pending','Подключение…');
  else route('ble','lost','Нет связи');
  const network=live?current?.network:null;
  if(network==='online'||(network===undefined&&performance.now()<link.serverUntil))route('wifi','connected','В сети');
  else if(network==='wifi')route('wifi','connected','Без сервера');
  else if(network==='offline')route('wifi','lost','Нет Wi-Fi');
  else route('wifi','idle','Нет данных');
 }else{
  if(live)route('wifi',...active);
  else if(checking)route('wifi','pending','Проверка…');
  else route('wifi','lost','Нет связи');
  if(opening)route('ble','pending','Подключение…');
  else if(channel)route('ble','connected','Настройка');
  else route('ble','idle',navigator.bluetooth?'Не подключён':'Недоступен');
 }
 $('localHint').hidden=!!link||live||checking||!navigator.bluetooth;
}
function lostContact(){
 clearTimeout(expiry);
 online=false;waiting=null;reset();
 showRoutes('lost');
 $('status').textContent='Связь потеряна';$('status').dataset.live='no';
 notify('Связь потеряна. Проверьте вращение на месте.');
}
function draw(data){
 const s=data.sample;
 online=!!(s&&data.live&&s.oled_ok&&s.revision);
 $('status').textContent=online?({playing:'Работает',paused:'Пауза',stopped:'Остановлена',slowing:'Торможение'})[s.state]:(data.live?'Нет экрана':'Нет связи');
 $('status').dataset.slowing=online&&s.state==='slowing'?'yes':'no';
 $('status').dataset.live=online?'yes':'no';
 $('age').textContent=s?(link?'Bluetooth · ':'Сервер · ')+new Date(data.received).toLocaleTimeString('ru-RU'):'Нет данных';
 $('radio').hidden=!!link||s?.hb!==1;
 if(!$('radio').hidden){
  $('signal').textContent=(online?'':'Последние данные · ')+(s.rssi?'Wi-Fi '+s.rssi+' дБм':'Wi-Fi · нет замера')+' · Связь';
  $('diagnostics').textContent=[
   'С момента включения: '+timeString(Math.floor(s.uptime_ms/1000)),
   'Отключений Wi-Fi: '+s.wifi_drops+' · Код: '+s.wifi_reason,
   'Подключений MQTT: '+s.mqtt_connections,
   'Отправлено: '+s.seq+' · Подтверждено до: '+(s.confirmed||'—'),
   'Ошибок отправки: '+s.publish_errors,
   'Код перезапуска: '+s.reset
  ].join('\n');
 }
 if(s){
  const reboot=current?.boot!==s.boot;
  if(reboot){discardEdit();waiting=null}
  if(dirty&&!waiting&&current?.revision!==s.revision){
   discardEdit();
   notify('Параметры изменились на мешалке. Правки отменены.');
  }
  current=s;
  const driving=Number.isInteger(s.drive_tenths)&&['playing','slowing'].includes(s.state);
  $('speedLabel').textContent=driving?'Привод': 'Задано';
  $('speed').textContent=rpmString(driving?s.drive_tenths:s.rpm_tenths);
  if(s.state==='slowing')discardEdit();
  $('timerLabel').textContent=!s.duration_s?'Прошло':s.state==='stopped'?'Длительность':'Осталось';
  $('timer').textContent=timeString(s.duration_s?s.duration_s-Math.floor(s.interval_elapsed_ms/1000):Math.floor(s.active_ms/1000));
  $('progress').value=s.duration_s?s.interval_elapsed_ms/(1000*s.duration_s):0;
  $('probe').textContent=s.temp_c==null?'Нет датчика':s.temp_c.toFixed(1).replace('.',',')+' °C';
  $('run').textContent='Запуск '+s.run+' · '+s.presets+'/10 программ';
  (s.slots||[]).forEach((v,i)=>{
    const text='P'+(i+1)+'   '+(v?rpmString(v[0])+' об/мин   '+timeString(v[1]):'Свободно');
    if(!$('slots').options[i])$('slots').add(new Option(text,i+1));
    else if($('slots').options[i].text!==text)$('slots').options[i].text=text;
  });
 }
 if(!online){
  discardEdit();waiting=null;
  notify(({stale:'Нет свежих данных от мешалки. Управление недоступно.',clock:'Проверьте время на мешалке и сервере. Управление недоступно.',
   disconnected:'Связь мешалки с сервером прервана. Показаны последние данные.'})[data.connection]||
   (s?'Показаны последние данные. Управление недоступно.':'Ждём подключения мешалки к серверу.'));
 }
 else if(waiting&&s.ack===waiting.seq){
  const done=waiting;
  waiting=null;
  if(s.result!=='ok'){
   discardEdit();
   notify(({panel:'Завершите настройку на мешалке.',stale:'Данные устарели. Проверьте параметры.',invalid:'Проверьте параметры команды.',storage:'Не удалось сохранить программу.'})[s.result]||'Контроллер отклонил команду.');
  }else if(done.action==='set'&&dirty&&
           (s.revision!==done.revision+1||s.rpm_tenths!==done.rpm||s.duration_s!==done.seconds)){
   discardEdit();notify('Параметры изменились на мешалке. Правки отменены.');
  }else{
   notify(done.action==='set'?'Параметры применены.':'Команда выполнена.');
   if(dirty&&readyAt)flushEdit();
  }
 }else if(waiting&&Date.now()-waiting.time>6000){
  notify('Нет подтверждения. Проверьте состояние мешалки перед повторной попыткой.');
  waiting=null;discardEdit();
 }
 else if(!waiting&&/Ждём подключения|Показаны последние|Связь потеряна|Ожидание связи|Нет свежих данных|Проверьте время|Связь мешалки с сервером прервана/.test($('message').textContent))notify('');
 if(s&&!dirty&&!waiting&&(readSpeed()!==s.rpm_tenths||readTime()!==s.duration_s))reset();
 clearTimeout(expiry);
 showRoutes(s&&data.live?'live':'lost');
 if(s&&data.live)expiry=setTimeout(lostContact,4000);
 buttons();
}
async function request(path,body){
 const headers={'X-Agitator-Request':'panel'};
 if(body)headers['Content-Type']='application/json';
 const response=await fetch('api/'+path,{credentials:'same-origin',method:body?'POST':'GET',headers,body:body?JSON.stringify(body):undefined,cache:'no-store',signal:AbortSignal.timeout(4500)});
 if(response.status===401){lock();$('error').textContent='Подключите браузер заново.';throw Error('Нет доступа')}
 if(!response.ok)throw Error([409,429].includes(response.status)?await response.text():'Сервер недоступен.');
 return response.json();
}
async function poll(){
 if(!paired||polling)return;
 const active=link,ticket={};
 polling=ticket;
 try{
  const data=active?await enqueue(active,()=>readDirect(active)):await request('state');
  if(polling!==ticket)return;
  draw(data);
 }catch(e){if(polling===ticket){lostContact();$('error').textContent=errorText(e)}}
 finally{if(polling===ticket)polling=false}
}
function prepare(action){
 if(!online||!current)return;
 const body={action,boot:current.boot,revision:current.revision};
 if(action==='start'||action==='set'){
  body.rpm=readSpeed();
  body.seconds=readTime();
  if(body.rpm===null||body.seconds===null)return notify('Задайте скорость от −150,0 до 150,0 об/мин и время до 99:59:59.');
  if(action==='start'&&!body.rpm)return notify('Для пуска задайте ненулевую скорость.');
 }
 if(action!=='load'&&action!=='save')return send(body);
 body.slot=Number($('slots').value);
 const detail=action==='save'?'Записать текущие параметры мешалки в P'+body.slot+' с заменой программы.':'Остановить мешалку и загрузить P'+body.slot+'.';
 $('question').textContent=action==='load'?'Загрузить программу?':'Сохранить программу?';
 $('details').textContent=detail;confirming=body;$('check').returnValue='cancel';$('check').showModal();
}
$('check').onclose=()=>{if(confirming&&$('check').returnValue==='yes')send(confirming);confirming=null};
async function send(body){
 if(!online||body.boot!==current.boot||body.revision!==current.revision)return notify('Параметры изменились. Проверьте их и повторите попытку.');
 if(waiting&&body.action!=='stop')return;
 discardEdit();
 const pending={...body,seq:null,time:Date.now()};
 waiting=pending;
 buttons();notify('Отправка команды…');
 const active=link,sample=current;
 try{
  const response=active?await enqueue(active,()=>waiting===pending&&writeDirect(active,body,sample)):await request('command',body);
  if(waiting!==pending||link!==active)return;
  pending.seq=response.seq;notify('Ждём подтверждения…');
 }catch(e){
  if(waiting!==pending)return;
  waiting=null;reset();notify(errorText(e)+' Проверьте мешалку перед повторной попыткой.');
 }finally{buttons();poll()}
}
$('toggle').onclick=()=>prepare(({stopped:'start',playing:'pause',paused:'resume'})[current.state]);
for(const id of ['load','save','stop'])$(id).onclick=()=>prepare(id);
setInterval(poll,1000);

// Wi-Fi commissioning stays local to the phone and ESP32. Only a random challenge goes to the server.
const serviceID='9c7d1300-c1d4-4247-a391-f34b1b263fa2';
const characteristicID=serviceID.replace('1300','1301');
const utf8=new TextEncoder();
let bleDevice,channel,session=0;
// Serialize ATT reads and writes. A direct command is never retried via MQTT.
let link=null,opening=false;
function resetTransport(){
 clearTimeout(expiry);polling=false;
 current=waiting=confirming=null;online=false;discardEdit();
 $('radio').hidden=true;
 $('check').close();buttons();
 $('status').textContent='Подключение';$('status').dataset.live='no';
 $('age').textContent='';
 $('direct').textContent=link?'Отключить':'Подключить';
 $('direct').setAttribute('aria-label',$('direct').textContent+' Bluetooth');
 showRoutes('checking');
}
function enqueue(connection,work){
 const task=connection.chain.then(()=>{
  if(link!==connection)throw Error('Соединение закрыто.');
  return work();
 });
 connection.chain=task.catch(()=>{});
 return task;
}
async function readDirect(connection){
 const control=connection.control;
 const nonce=crypto.getRandomValues(new Uint8Array(16));
 const started=performance.now();
 await control.writeValueWithResponse(new Uint8Array([254,...nonce]));
 const view=await control.readValue();
 const data=new Uint8Array(view.buffer,view.byteOffset,view.byteLength);
 const additionalData=new Uint8Array([...utf8.encode('STA1'),...nonce]);
 const plain=await crypto.subtle.decrypt({name:'AES-GCM',iv:data.slice(0,12),additionalData},connection.key,data.slice(12));
 const [seq,revision,uptime_ms,ack,result,index,rpm_tenths,duration_s,interval_elapsed_ms,active_ms,run,temp,oled,nvs,slots,drive_tenths,network]=JSON.parse(new TextDecoder().decode(plain));
 if(performance.now()-started>2500||seq<=connection.seq)throw Error('Показания устарели.');
 connection.seq=seq;connection.last=performance.now();
 return {live:true,received:Date.now(),sample:{boot:connection.boot,seq,revision,uptime_ms,ack,result,network,
  state:['stopped','playing','paused','slowing'][index],rpm_tenths,drive_tenths,duration_s,interval_elapsed_ms,active_ms,run,
  temp_c:temp===-1000?null:temp/10,oled_ok:!!oled,nvs_ok:!!nvs,slots,presets:slots.filter(Boolean).length}};
}
async function writeDirect(connection,body,sample){
 if(connection.boot!==body.boot||performance.now()-connection.last>2600)throw Error('Показания устарели.');
 const line=[body.boot,sample.seq,body.revision,sample.uptime_ms,body.action,
  body.rpm??sample.rpm_tenths,body.seconds??sample.duration_s,body.slot||0].join(' ');
 const iv=crypto.getRandomValues(new Uint8Array(12));
 const encrypted=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:utf8.encode('CMD1')},connection.key,utf8.encode(line));
 const data=new Uint8Array([...iv,...new Uint8Array(encrypted)]);
 for(let offset=0;offset<data.length;offset+=19){
  if(link!==connection)throw Error('Связь по Bluetooth прервалась.');
  const index=(offset/19)|(offset+19>=data.length?128:0);
  await connection.control.writeValueWithResponse(new Uint8Array([index,...data.slice(offset,offset+19)]));
 }
 return {seq:sample.seq};
}
async function startDirect(existing){
 if(!navigator.bluetooth)return notify('Откройте страницу в Chrome на Android и включите Bluetooth.');
 const ticket=existing?session:++session;
 opening=true;showRoutes();
 $('direct').disabled=$('useLocal').disabled=true;
 try{
  const service=existing?await bleDevice.gatt.getPrimaryService(serviceID):await connectBLE(ticket);
  if(!service||ticket!==session)return;
  const control=await service.getCharacteristic(serviceID.replace('1300','1303'));
  const hello=await control.readValue();
  if(hello.byteLength!==16)throw Error('Переподключите Bluetooth.');
  const challenge=hex(new Uint8Array(hello.buffer,hello.byteOffset,16));
  const result=await request('link',{challenge});
  const key=await crypto.subtle.importKey('raw',unhex(result.key),'AES-GCM',false,['encrypt','decrypt']);
  if(ticket!==session||!paired)return;
  link={control,key,boot:challenge.slice(0,16),seq:0,last:0,chain:Promise.resolve()};
  resetTransport();
  $('wifiPassword').value=$('ssid').value='';$('networks').replaceChildren();$('setup').close();
  notify('');poll();checkAccess();
 }catch(e){
  if(ticket!==session)return;
  closeBluetooth();
  const message='Не удалось подключиться по Bluetooth. Проверьте доступ к интернету на телефоне и выберите Agitator 01.';
  if(existing)feedback(message);else notify(message);
 }finally{opening=false;showRoutes();$('direct').disabled=$('useLocal').disabled=false}
}
$('direct').onclick=()=>{
 if(link){closeBluetooth();poll()}
 else startDirect(false);
};
$('useLocal').onclick=()=>startDirect(true);
async function checkAccess(){
 const active=link;
 if(!active||active.checking)return;
 active.checking=true;
 try{
  const res=await request('session');
  if(link!==active)return;
  if(!res.paired)return lock();
  // Older firmware omits network. Only a fresh server report proves connectivity.
  active.serverUntil=res.online?performance.now()+4000:0;
 }catch{active.serverUntil=0} // Direct control continues without phone internet.
 finally{active.checking=false;if(link===active)showRoutes()}
}
setInterval(()=>{if(current?.network!==undefined)checkAccess()},20000);
setInterval(()=>{if(current?.network===undefined)checkAccess()},3000);
function closeBluetooth(){
 if(link){link=null;resetTransport()}
 session++;
 channel=null;
 $('wifiPassword').value='';
 $('wifiFields').hidden=true;
 $('find').hidden=false;
 $('ssid').value='';$('networks').replaceChildren();busyNetwork(false);
 if(bleDevice?.gatt.connected)bleDevice.gatt.disconnect();
 bleDevice=null;
 showRoutes();
}
const feedback=text=>$('wifiStatus').textContent=text;
$('wifi').onclick=()=>{
 closeBluetooth();
 $('setup').showModal();
 $('find').disabled=!navigator.bluetooth;
 feedback(navigator.bluetooth?'':'Откройте страницу в Chrome на Android и включите Bluetooth.');
};
$('closeSetup').onclick=()=>$('setup').close();
$('setup').onclose=()=>{if(!link)closeBluetooth()};
async function connectBLE(ticket){
 const device=await navigator.bluetooth.requestDevice({filters:[{services:[serviceID]}]});
 if(ticket!==session)return;
 bleDevice=device;
 device.addEventListener('gattserverdisconnected',()=>{
  if(ticket!==session)return;
  const message='Связь по Bluetooth прервалась. Подключитесь заново.';
  if(paired){closeBluetooth();feedback(message);notify(message)}
  else{back();$('error').textContent=message}
 },{once:true});
 const server=await device.gatt.connect();
 if(ticket!==session){server.disconnect();return}
 return server.getPrimaryService(serviceID);
}
function showNetwork(){
 showRoutes();
 $('find').hidden=true;$('wifiFields').hidden=false;
 $('manualName').hidden=true;$('networks').replaceChildren(new Option('Поиск сетей…',''));
 networkAction(true);
}
$('find').onclick=async()=>{
 const ticket=++session;
 $('find').disabled=true;
 feedback('Выберите Agitator 01 в списке устройств Bluetooth.');
 try{
  const service=await connectBLE(ticket);
  if(!service||ticket!==session)return;
  const control=await service.getCharacteristic(characteristicID);
  if(ticket!==session)return;
  channel=control;showNetwork();
 }catch(e){
  if(ticket===session){
   closeBluetooth();
   feedback(e.name==='NotFoundError'?'Устройство не выбрано. Включите Bluetooth и подойдите ближе.':'Не удалось подключиться. Разрешите браузеру доступ к Bluetooth и повторите попытку.');
  }
 }finally{$('find').disabled=false}
};
const hex=data=>Array.from(data,v=>v.toString(16).padStart(2,'0')).join('');
const unhex=text=>Uint8Array.from(text.match(/../g),v=>parseInt(v,16));
function busyNetwork(busy){
 for(const id of ['scan','networks','ssid','wifiPassword','join','useLocal'])$(id).disabled=busy;
}
function chooseNetwork(){
 const select=$('networks'),manual=select.selectedIndex===select.options.length-1;
 $('manualName').hidden=!manual;
 $('ssid').value=manual?'':select.value;
 $('wifiPassword').value='';
 if(manual)$('ssid').focus();
}
$('networks').onchange=chooseNetwork;
function showNames(names){
 const select=$('networks');
 select.replaceChildren(new Option('Выберите сеть…',''));
 for(const {name,rssi} of names)select.add(new Option(name+'  ·  '+rssi+' дБм',name));
 select.add(new Option('Другая или скрытая сеть…','manual'));
 // Distinguish the manual option by position, even for an SSID named "manual".
 select.selectedIndex=names.length?0:select.options.length-1;
 chooseNetwork();
}
async function sendNetwork(control,ticket,plaintext){
 const hello=await control.readValue();
 if(hello.byteLength!==13)throw Error('Invalid response');
 if([1,7].includes(hello.getUint8(0)))throw Error('Network operation in progress');
 const challenge=new Uint8Array(hello.buffer,hello.byteOffset+1,12);
 const {key}=await request('wifi',{challenge:hex(challenge)});
 const secret=await crypto.subtle.importKey('raw',unhex(key),'AES-GCM',false,['encrypt','decrypt']);
 const iv=crypto.getRandomValues(new Uint8Array(12));
 const ciphertext=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:challenge},secret,plaintext);
 const payload=new Uint8Array([...iv,...new Uint8Array(ciphertext)]);
 for(let offset=0;offset<payload.length;offset+=19){
  if(ticket!==session)throw Error('Bluetooth disconnected');
  const last=offset+19>=payload.length;
  const part=new Uint8Array([offset/19|(last?128:0),...payload.slice(offset,offset+19)]);
  await control.writeValueWithResponse(part);
 }
 return {secret,challenge};
}
async function readNames(control,ticket,{secret,challenge}){
 const bytes=[];
 for(let i=0;i<25;i++){
  if(ticket!==session)throw Error('Bluetooth disconnected');
  await control.writeValueWithResponse(new Uint8Array([255,i]));
  const part=await control.readValue();
  const flag=part.getUint8(0);
  if(![64,192].includes(flag)||part.getUint8(1)!==i||part.byteLength>20)throw Error('Invalid scan response');
  bytes.push(...new Uint8Array(part.buffer,part.byteOffset+2,part.byteLength-2));
  if(flag===192)break;
 }
 const data=new Uint8Array(bytes);
 const additionalData=new Uint8Array([...utf8.encode('SCAN'),...challenge]);
 const plain=await crypto.subtle.decrypt({name:'AES-GCM',iv:data.slice(0,12),additionalData},secret,data.slice(12));
 const buf=new DataView(plain),names=[];
 let at=1;
 for(let i=0;i<buf.getUint8(0);i++){
  const n=buf.getUint8(at++),rssi=buf.getInt8(at++);
  const raw=new Uint8Array(plain,at,n);at+=n;
  try{
   const name=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(raw);
   if(name&&!/[\x00-\x1f\x7f]/.test(name))names.push({name,rssi});
  }catch{/* Skip names that cannot round-trip through a UTF-8 input. */}
 }
 return names;
}
async function networkAction(scan){
 const ticket=session,control=channel;
 if(!control||!paired)return;
 if(online&&current?.state!=='stopped')return feedback('Перед настройкой Wi-Fi остановите мешалку.');
 const ssid=utf8.encode($('ssid').value),password=utf8.encode($('wifiPassword').value);
 if(!scan){
  if(!ssid.length||ssid.length>32||ssid.includes(0))return feedback('Выберите сеть или введите её название (1–32 байта).');
  if(password.length<8||password.length>63||password.includes(0))return feedback('Длина пароля от 8 до 63 байт.');
 }
 const plaintext=scan?utf8.encode('\x00SCAN-WIFI'):new Uint8Array([ssid.length,...ssid,...password]);
 busyNetwork(true);
 $('wifiPassword').value='';
 feedback(scan?'Поиск сетей 2,4 ГГц…':'Подключаемся. Это может занять до 20 секунд.');
 try{
  const keys=await sendNetwork(control,ticket,plaintext);
  for(let i=0;i<60;i++){
   await new Promise(resolve=>setTimeout(resolve,500));
   if(ticket!==session)return;
   const response=await control.readValue();
   if(ticket!==session)return;
   const code=response.getUint8(0);
   if(code===1||code===7)continue;
   if(scan&&code===8){
    const names=await readNames(control,ticket,keys);
    if(ticket!==session)return;
    showNames(names);
    feedback(names.length?'Выберите сеть и введите пароль.':'Подходящих сетей нет. Обновите список или введите название.');
    return;
   }
   if(!scan&&code===2){closeBluetooth();feedback('Сеть Wi-Fi сохранена. Данные появятся, когда мешалка подключится к серверу.');return}
   if(scan)showNames([]);
   feedback(({3:'Нет подключения. Проверьте название, пароль и сигнал сети 2,4 ГГц.',
    4:'Остановите мешалку и повторите попытку.',
    5:'Не удалось сохранить сеть. Сохранены прежние настройки.',
    6:'Ошибка проверки данных. Проверьте профиль платы.',
    9:'Модуль Wi-Fi занят. Обновите список или введите название.',
    10:'Сеть не найдена. Обновите список и проверьте сигнал сети 2,4 ГГц.',
    11:'Не удалось войти в сеть Wi-Fi. Проверьте пароль и уровень сигнала.',
    12:'Тип защиты не поддерживается. Выберите сеть WPA2-Personal.'})[code]||'Нет подтверждения. Подключитесь заново и проверьте состояние мешалки.');
   return;
  }
  feedback('Нет подтверждения. Проверьте состояние мешалки перед повторной попыткой.');
 }catch{
  if(ticket!==session)return;
  if(scan){showNames([]);feedback('Поиск недоступен. Повторите попытку или введите название.')}
  else{closeBluetooth();feedback('Настройка не подтверждена. Проверьте состояние мешалки и повторите попытку.')}
 }finally{
  password.fill(0);plaintext.fill(0);
  if(ticket===session)busyNetwork(false);
 }
}
$('scan').onclick=()=>networkAction(true);
$('join').onclick=()=>networkAction(false);

if(!navigator.bluetooth)$('nearHint').textContent='Для настройки Bluetooth откройте страницу в Chrome на Android. Здесь можно подключиться через интернет.';
back();discover();setInterval(discover,4000);

if('serviceWorker' in navigator)navigator.serviceWorker.register('./sw.js',{scope:'./'}).catch(()=>{});
const legacyHost=location.hostname==='frigate.polzaoil.ru';
$('labInstall').hidden=!legacyHost;
window.addEventListener('beforeinstallprompt',event=>{
 event.preventDefault();
 if(legacyHost)return;
 $('install').hidden=false;
 $('install').onclick=async()=>{
  $('install').hidden=true;
  await event.prompt();
 };
});
window.addEventListener('appinstalled',()=>{$('install').hidden=true});

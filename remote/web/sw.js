'use strict';
// Never cache credentials, readings or commands. Only handle opening this app.
self.addEventListener('fetch',event=>{
 const req=event.request;
 if(req.mode!=='navigate'||req.method!=='GET')return;
 const url=new URL(req.url);
 if(url.origin!==self.location.origin||url.pathname!=='/agitator/')return;
 event.respondWith(fetch(req).catch(()=>new Response(
  '<!doctype html><html lang="ru"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'+
  '<title>Мешалка 01</title><body style="background:#111a24;color:#edf3f7;font:17px/1.5 system-ui;padding:24px">'+
  '<h1>Нет связи</h1><p>Для открытия панели нужен интернет. Если мешалка была запущена, она может продолжать работу.</p>'+
  '<a href="/agitator/" style="color:#6ce4cc">Повторить</a></body></html>',
  {status:503,headers:{'Content-Type':'text/html; charset=utf-8','Cache-Control':'no-store'}})));
});

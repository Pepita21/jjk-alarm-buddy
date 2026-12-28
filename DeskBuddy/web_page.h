// The page your phone shows. It is sent by the buddy itself.
#pragma once
const char WEB_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Desk Buddy</title>
<style>
:root{--ink:#1d2340;--paper:#f3f1ea;--card:#fff;--go:#2f4bd8;--line:#d5d3cc;color-scheme:light}
*{box-sizing:border-box}body{margin:0;background:var(--paper);color:var(--ink);font:17px/1.4 system-ui,sans-serif}
main{max-width:430px;margin:auto;padding:20px 16px 48px}h1{font-size:20px;margin:0 0 12px}h2{font-size:17px;margin:0 0 10px}
section{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:16px;margin-bottom:14px}
.have{margin:10px 0 0;overflow-wrap:anywhere}.row{display:flex;gap:8px;margin-top:8px}
button{flex:1;min-height:48px;border:1px solid var(--line);border-radius:10px;background:#fff;color:inherit;font:inherit;font-weight:600}
button.on,button.go{background:var(--go);border-color:var(--go);color:#fff}
button:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid #f0a62b;outline-offset:2px}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;min-height:48px}
input,select{font:inherit;padding:8px;border:1px solid var(--line);border-radius:8px;background:#fff;color:inherit;max-width:60%}
input[type=number]{width:84px}input[type=checkbox]{width:24px;height:24px}#msg{min-height:24px}
#pic{display:block;width:100%;aspect-ratio:4/3;border-radius:10px;background:#1d2340;touch-action:none;cursor:grab}
input[type=range]{padding:0;border:0;width:60%}input[type=file]{max-width:100%;border:0;padding:8px 0}
</style></head><body><main><h1>Desk Buddy <span id="clock"></span></h1>
<section id="wifi" hidden><h2>Connect me to your WiFi</h2><form id="fw">
<label>WiFi name<input name="ssid" required maxlength="32" autocapitalize="off"></label>
<label>Password<input name="pass" type="password" maxlength="63"></label>
<p>I only understand 2.4 GHz WiFi.</p><div class="row"><button class="go">Connect</button></div></form></section>
<section><h2>Your picture</h2><canvas id="pic" width="320" height="240" role="img" aria-label="Preview of your picture"></canvas>
<input id="file" type="file" accept="image/*" aria-label="Choose a picture">
<label>Zoom<input id="zoom" type="range" min="1" max="4" step="0.01" value="1" disabled></label>
<label>Name<input id="pname" maxlength="20" value="Picture"></label>
<p id="pmsg" role="status">Choose a picture, then drag it into place. The time sits on the left.</p>
<div class="row"><button class="go" id="psend" disabled>Send to buddy</button></div>
<p class="have">On the buddy: <span id="plist"></span></p></section>
<section><h2>Your sound</h2><input id="sfile" type="file" accept="audio/*" aria-label="Choose a sound">
<label>Start at second<input id="sfrom" type="number" min="0" step="0.5" value="0"></label>
<label>Name<input id="sname" maxlength="20" value="Sound"></label>
<p id="smsg" role="status">Choose an MP3 or another sound. The buddy keeps up to 30 seconds.</p>
<div class="row"><button class="go" id="ssend" disabled>Send to buddy</button></div>
<p class="have">On the buddy: <span id="slist"></span></p></section>
<section><h2>Settings</h2><form id="fs">
<label>Say hello to<input name="friend" maxlength="20"></label>
<label>Time zone<select name="zone">
<option value="CET-1CEST,M3.5.0,M10.5.0/3">Paris, Berlin, Madrid</option>
<option value="GMT0BST,M3.5.0/1,M10.5.0">London</option>
<option value="EST5EDT,M3.2.0,M11.1.0">New York</option>
<option value="PST8PDT,M3.2.0,M11.1.0">Los Angeles</option>
<option value="IST-5:30">India</option><option value="JST-9">Tokyo</option><option value="UTC0">UTC</option></select></label>
<div class="row"><button class="go">Save</button></div></form><p id="msg" role="status"></p>
<div class="row" id="back" hidden><button>Bring back the pictures and sounds that came with me</button></div></section>
<p>Alarms, timers, volume and everything else are in the menu on the buddy itself. You can also delete pictures and sounds there.</p>
</main><script>
const $=s=>document.querySelector(s),fs=$('#fs'),msg=$('#msg');let filled=false;
function show(s){
 $('#wifi').hidden=!s.setup;$('#clock').textContent=s.clock;
 $('#plist').textContent=s.pictures.join(', ');$('#slist').textContent=s.sounds.join(', ');$('#back').hidden=!s.hidden;
 if(!filled){filled=true;fs.friend.value=s.friend;fs.zone.value=s.zone}
}
async function send(u,b){try{const r=await fetch(u,b?{method:'POST',body:new URLSearchParams(b)}:{});if(!r.ok)throw 0;return r}catch(e){$('#clock').textContent='Cannot reach the buddy';return null}}
async function poll(){const r=await send('/state');if(r)show(await r.json())}
fs.onsubmit=async e=>{e.preventDefault();const r=await send('/settings',new FormData(fs));msg.textContent=r?'Saved':'Not saved, try again';if(r)show(await r.json())};
$('#back button').onclick=async()=>{const r=await send('/bringback',{});if(r)show(await r.json())};
$('#fw').onsubmit=async e=>{e.preventDefault();const r=await send('/wifi',new FormData(e.target));if(r)$('#fw').textContent='Saved. Join your home WiFi again, then open http://deskbuddy.local';else $('#fw p').textContent='That did not work. Check the name and password.'};
const nice=f=>f.name.replace(/\.[^.]*$/,'').replace(/[^A-Za-z0-9 _.'-]/g,'').slice(0,20).trim();
async function sendFile(u,name,bytes,out,done){
 out.textContent='Sending. This can take a little while...';const f=new FormData();f.append('file',new Blob([bytes]),'file.bin');
 try{const r=await fetch(u+'?name='+encodeURIComponent(name),{method:'POST',body:f});if(!r.ok){out.textContent=await r.text();return}show(await r.json());out.textContent=done}
 catch(e){out.textContent='I cannot reach the buddy. Try again.'}}
const cv=$('#pic'),cx=cv.getContext('2d',{willReadFrequently:true}),zoom=$('#zoom'),pmsg=$('#pmsg');let img=null,px=0,py=0,grab=null;
function paint(){
 if(!img)return;const k=Math.max(320/img.width,240/img.height)*zoom.value,w=img.width*k,h=img.height*k;
 px=Math.min(0,Math.max(320-w,px));py=Math.min(0,Math.max(240-h,py));
 cx.fillStyle='#000';cx.fillRect(0,0,320,240);cx.drawImage(img,px,py,w,h);
 cx.strokeStyle='#ffffff99';cx.setLineDash([6,5]);cx.beginPath();cx.moveTo(136.5,0);cx.lineTo(136.5,240);cx.stroke();
}
$('#file').onchange=e=>{const f=e.target.files[0];if(!f)return;const i=new Image(),u=URL.createObjectURL(f);
 i.onload=()=>{$('#pname').value=nice(f)||'Picture';oldZoom=1;URL.revokeObjectURL(u);img=i;zoom.value=1;const k=Math.max(320/i.width,240/i.height);px=(320-i.width*k)/2;py=(240-i.height*k)/2;zoom.disabled=$('#psend').disabled=false;paint()};
 i.onerror=()=>{pmsg.textContent='I cannot open that picture. Try a JPG or PNG.'};i.src=u};
let oldZoom=1;zoom.oninput=()=>{const r=zoom.value/oldZoom;oldZoom=+zoom.value;px=160-(160-px)*r;py=120-(120-py)*r;paint()};
cv.onpointerdown=e=>{grab=[e.clientX,e.clientY,px,py];cv.setPointerCapture(e.pointerId)};
cv.onpointermove=e=>{if(!grab)return;const r=320/cv.clientWidth;px=grab[2]+(e.clientX-grab[0])*r;py=grab[3]+(e.clientY-grab[1])*r;paint()};
cv.onpointerup=cv.onpointercancel=()=>grab=null;
$('#psend').onclick=()=>{
 const k=Math.max(320/img.width,240/img.height)*zoom.value;cx.drawImage(img,px,py,img.width*k,img.height*k);
 const d=cx.getImageData(0,0,320,240).data,o=new Uint8Array(153600);paint();
 for(let i=0,j=0;i<d.length;i+=4){const c=(d[i]>>3)<<11|(d[i+1]>>2)<<5|d[i+2]>>3;o[j++]=c>>8;o[j++]=c&255}
 sendFile('/picture',$('#pname').value,o,pmsg,'Done. Look at your buddy!')};
let song=null;const smsg=$('#smsg');
$('#sfile').onchange=async e=>{const f=e.target.files[0];if(!f)return;song=null;$('#ssend').disabled=true;smsg.textContent='Opening...';
 try{const A=window.AudioContext||window.webkitAudioContext;song=await new A().decodeAudioData(await f.arrayBuffer());
  $('#sname').value=nice(f)||'Sound';$('#ssend').disabled=false;smsg.textContent='This sound lasts '+Math.round(song.duration)+' seconds.'}
 catch(x){smsg.textContent='I cannot open that sound. Try an MP3.'}};
// Turns any sound into what the buddy plays: one channel, 16000 numbers a second,
// about equally loud, with an end that flows into the start when it repeats.
async function forBuddy(from){
 const R=16000,len=Math.floor(Math.min(30.04,song.duration-from)*R);if(len<4000)return null;
 const O=window.OfflineAudioContext||window.webkitOfflineAudioContext,c=new O(1,len,R),b=c.createBufferSource();
 b.buffer=song;b.connect(c.destination);b.start(0,from);const d=(await c.startRendering()).getChannelData(0);
 let top=0,sum=0;for(const v of d){top=Math.max(top,Math.abs(v));sum+=v*v}
 if(!top)return null;const gain=Math.min(.9/top,.16/Math.sqrt(sum/len)),X=640,n=Math.min(len-X,480000),o=new DataView(new ArrayBuffer(n*2));
 for(let i=0;i<n;i++){let v=d[i];if(i<X)v=v*i/X+d[n+i]*(1-i/X);o.setInt16(i*2,Math.max(-1,Math.min(1,v*gain))*32767,true)}
 return o.buffer}
$('#ssend').onclick=async()=>{const o=await forBuddy(Math.max(0,+$('#sfrom').value||0));
 if(!o){smsg.textContent='There is no sound there. Try another start.';return}
 sendFile('/sound',$('#sname').value,o,smsg,'Done. Choose it on the buddy: menu, Sounds.')};
poll();setInterval(poll,5000);
</script></body></html>)HTML";

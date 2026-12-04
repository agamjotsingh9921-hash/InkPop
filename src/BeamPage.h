#pragma once
// The web page Beam serves to the phone (kept small: plain HTML, CSS and JS).
namespace inkpop {
namespace beam {
inline const char kPage[] = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>InkPop Beam</title>
<style>
body{font-family:-apple-system,system-ui,sans-serif;margin:0;background:#f4f1ea;color:#1b1a17}
main{max-width:520px;margin:0 auto;padding:24px 18px 60px}
h1{font-size:30px;margin:0 0 4px}p.sub{margin:0 0 22px;color:#555}
.card{background:#fff;border:2px solid #1b1a17;border-radius:14px;padding:18px;margin-bottom:16px}
input,select,button{font:inherit;font-size:18px;border-radius:10px;border:2px solid #1b1a17;padding:12px;width:100%;box-sizing:border-box;background:#fff}
button{background:#1b1a17;color:#fff;font-weight:600;margin-top:12px}
button.light{background:#fff;color:#1b1a17}
#pin{font-size:34px;letter-spacing:12px;text-align:center}
label{display:block;font-weight:600;margin:12px 0 6px}
.file{display:flex;justify-content:space-between;gap:8px;padding:8px 0;border-bottom:1px solid #ddd}
.bar{height:8px;border:1px solid #1b1a17;border-radius:4px;margin-top:4px}.bar i{display:block;height:100%;background:#1b1a17;width:0}
.err{color:#b00020;font-weight:600}.hide{display:none}small{color:#666}
.row{display:flex;justify-content:space-between;align-items:center;padding:6px 0;border-bottom:1px solid #eee}
.row button{width:auto;margin:0;padding:4px 10px;font-size:14px}
</style></head><body><main>
<h1>InkPop Beam</h1><p class="sub">Send books to your reader</p>
<div id="lock" class="card"><label for="pin">PIN on your InkPop screen</label>
<input id="pin" inputmode="numeric" maxlength="4" autocomplete="off" placeholder="0000">
<button onclick="hello()">Connect</button><p id="perr" class="err"></p></div>
<div id="app" class="hide">
<div class="card"><label for="dir">Put books in</label><select id="dir" onchange="list()"></select>
<label for="files">Books (.epub, .txt) or wallpapers for the sleep screen (.jpg, .png, .bmp)</label>
<input id="files" type="file" multiple accept=".epub,.txt,.jpg,.jpeg,.png,.bmp">
<button onclick="send()">Send to InkPop</button><div id="queue"></div></div>
<div class="card"><label>Already in this folder</label><div id="books"><small>Loading...</small></div></div>
<p><small id="clock"></small></p></div>
<script>
var P='';function $(i){return document.getElementById(i)}
function q(o){return Object.keys(o).map(function(k){return k+'='+encodeURIComponent(o[k])}).join('&')}
function hello(){P=$('pin').value;var t=Math.round(Date.now()/1000),z=new Date().getTimezoneOffset();
fetch('/hello?'+q({pin:P,t:t,tz:z}),{method:'POST'}).then(function(r){if(!r.ok)throw 0;return r.json()}).then(function(j){
$('lock').className='hide';$('app').className='';var d=$('dir');j.folders.forEach(function(f){var o=document.createElement('option');o.value=f;o.textContent=f==''?'Top of the card':f;if(f==j.preferred)o.selected=true;d.appendChild(o)});
$('clock').textContent=j.clock?'InkPop\'s clock is now set from this phone.':'';list()}).catch(function(){$('perr').textContent='That PIN doesn\'t match. Check the InkPop screen.'})}
function list(){fetch('/list?'+q({pin:P,dir:$('dir').value})).then(function(r){return r.json()}).then(function(j){var b=$('books');b.innerHTML='';
if(!j.files.length){b.innerHTML='<small>No books here yet</small>';return}j.files.forEach(function(f){var r=document.createElement('div');r.className='row';
var s=document.createElement('span');s.textContent=f;var x=document.createElement('button');x.className='light';x.textContent='Delete';
x.onclick=function(){if(confirm('Delete '+f+'?'))fetch('/delete?'+q({pin:P,dir:$('dir').value,name:f}),{method:'POST'}).then(list)};r.appendChild(s);r.appendChild(x);b.appendChild(r)})})}
function send(){var fs=[].slice.call($('files').files);if(!fs.length)return;var Q=$('queue');Q.innerHTML='';
var items=fs.map(function(f){var e=document.createElement('div');e.className='file';e.innerHTML='<div style="flex:1"><div class="n"></div><div class="bar"><i></i></div></div><small>waiting</small>';e.querySelector('.n').textContent=f.name;Q.appendChild(e);return e});
var i=0;(function next(){if(i>=fs.length){list();return}var f=fs[i],e=items[i];i++;var x=new XMLHttpRequest();
var dir=$('dir').value;if(/\.(bmp|jpe?g|png)$/i.test(f.name))dir='@sleep';
x.open('POST','/upload?'+q({pin:P,dir:dir,size:f.size}));x.upload.onprogress=function(ev){if(ev.lengthComputable)e.querySelector('i').style.width=(100*ev.loaded/ev.total)+'%'};
x.onload=function(){e.querySelector('small').textContent=x.status==200?'sent':'failed';e.querySelector('i').style.width='100%';next()};
x.onerror=function(){e.querySelector('small').textContent='failed';next()};var fd=new FormData();fd.append('file',f,f.name);x.send(fd);e.querySelector('small').textContent='sending'})()}
</script></main></body></html>)HTML";
}  // namespace beam
}  // namespace inkpop

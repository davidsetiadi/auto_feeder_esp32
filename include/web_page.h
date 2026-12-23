#pragma once
#include <Arduino.h>

// Halaman web (disajikan di "/") - HTML + CSS + JS dalam satu file
const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Auto Feeder</title>
<style>
:root{--bg:#f4f6f8;--card:#fff;--tx:#1d2530;--mut:#6b7684;--ac:#0f8a6b;--ac2:#e6f5f0;--bd:#e1e5ea;--warn:#c0392b;--wbg:#fdecea}
@media (prefers-color-scheme:dark){:root{--bg:#12161b;--card:#1b2128;--tx:#e6e9ed;--mut:#9aa4af;--ac:#2fc192;--ac2:#163a30;--bd:#2a323b;--warn:#ff7b6b;--wbg:#3a1f1c}}
*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx);font-size:15px}
header{padding:16px 18px;display:flex;justify-content:space-between;align-items:center}
header h1{font-size:19px;margin:0;font-weight:600}header small{color:var(--mut)}
main{max-width:760px;margin:0 auto;padding:0 12px 40px;display:grid;gap:12px}
.card{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:16px}
.card h2{font-size:15px;margin:0 0 12px;font-weight:600}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:10px}
.stat{background:var(--bg);border-radius:10px;padding:10px 12px}.stat b{display:block;font-size:20px;font-weight:600;margin-top:2px}.stat span{color:var(--mut);font-size:12px}
.bar{height:10px;background:var(--bg);border-radius:6px;overflow:hidden;margin-top:8px}.bar i{display:block;height:100%;background:var(--ac);width:0;transition:width .4s}
.bar.low i{background:var(--warn)}
label{display:block;font-size:12px;color:var(--mut);margin-bottom:4px}
input,select{width:100%;padding:9px 10px;border:1px solid var(--bd);border-radius:8px;background:var(--card);color:var(--tx);font-size:15px}
input[type=checkbox]{width:18px;height:18px;padding:0}
.row{display:flex;gap:8px;align-items:flex-end;flex-wrap:wrap}.row>div{flex:1;min-width:110px}
button{padding:9px 14px;border:1px solid var(--ac);background:var(--ac);color:#fff;border-radius:8px;font-size:14px;cursor:pointer}
button.sec{background:transparent;color:var(--ac)}button.del{background:transparent;border-color:var(--bd);color:var(--warn);padding:6px 10px}
button:disabled{opacity:.5;cursor:default}
table{width:100%;border-collapse:collapse}td,th{padding:6px 4px;text-align:left;border-bottom:1px solid var(--bd);font-size:14px}th{color:var(--mut);font-weight:500;font-size:12px}
td input{padding:6px 8px}
.hint{color:var(--mut);font-size:12px;margin:8px 0 0}
.alert{background:var(--wbg);color:var(--warn);padding:8px 12px;border-radius:8px;margin-top:10px;display:none}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:var(--tx);color:var(--bg);padding:10px 16px;border-radius:8px;opacity:0;transition:opacity .3s;pointer-events:none}
#toast.on{opacity:.95}
.pill{display:inline-block;padding:2px 8px;border-radius:10px;font-size:12px;background:var(--ac2);color:var(--ac)}
</style>
</head>
<body>
<header><div><h1 id="nm">Auto Feeder</h1><small id="clock">--</small></div><span class="pill" id="net">...</span></header>
<main>

<section class="card">
<h2>Status</h2>
<div class="grid">
<div class="stat"><span>Level pakan</span><b id="lvl">--</b><div class="bar" id="lvlbar"><i></i></div></div>
<div class="stat"><span>Pakan hari ini</span><b id="today">0 g</b></div>
<div class="stat"><span>Jadwal berikutnya</span><b id="next">-</b></div>
<div class="stat"><span>Jarak sensor</span><b id="dist">--</b></div>
</div>
<div class="alert" id="lowmsg">Pakan hampir habis, segera isi hopper.</div>
<div class="alert" id="rtcmsg">RTC DS3231 tidak terdeteksi, cek kabel SDA/SCL.</div>
<div class="alert" id="safemsg">SAFE MODE: alat restart berulang (<span id="rr"></span>). Servo dinonaktifkan. Periksa catu daya (adaptor 5V &ge;2A, kapasitor dekat servo), lalu restart.</div>
</section>

<section class="card">
<h2>Beri pakan sekarang</h2>
<div class="row">
<div><label>Takaran (gram)</label><input type="number" id="mg" value="20" min="1" step="1"></div>
<div style="flex:0"><button id="btnFeed" onclick="feed()">Keluarkan</button></div>
<div style="flex:0"><button class="sec" onclick="post('/api/stop',{})">Stop</button></div>
</div>
<p class="hint" id="mgHint"></p>
<div class="bar" id="fbar" style="display:none"><i></i></div>
</section>

<section class="card">
<h2>Jadwal pakan</h2>
<table><thead><tr><th>Aktif</th><th>Jam</th><th>Takaran (g)</th><th>Durasi</th><th></th></tr></thead><tbody id="sch"></tbody></table>
<div class="row" style="margin-top:10px">
<button class="sec" onclick="addSch()">+ Tambah jadwal</button>
<button onclick="saveCfg()">Simpan jadwal</button>
</div>
<p class="hint">Total per hari: <b id="sumG">0</b> g. Maksimal 8 jadwal.</p>
</section>

<section class="card">
<h2>Kalibrasi takaran</h2>
<p class="hint" style="margin-top:0">Taruh wadah di bawah corong, jalankan servo beberapa detik, timbang hasilnya, lalu simpan. Takaran gram dihitung dari angka gram/detik ini.</p>
<div class="row" style="margin-top:10px">
<div><label>Lama buka (detik)</label><input type="number" id="cs" value="5" min="1" max="60"></div>
<div style="flex:0"><button class="sec" onclick="calRun()">Jalankan tes</button></div>
</div>
<div class="row" style="margin-top:10px">
<div><label>Hasil timbangan (gram)</label><input type="number" id="cg" min="0" step="0.1"></div>
<div style="flex:0"><button onclick="calSave()">Simpan kalibrasi</button></div>
</div>
<p class="hint">Saat ini: <b id="gps">-</b> gram/detik</p>
</section>

<section class="card">
<h2>Servo</h2>
<div class="row">
<div><label>Sudut buka</label><input type="number" id="open" min="0" max="180"></div>
<div style="flex:0"><button class="sec" onclick="servo('open')">Tes buka</button></div>
</div>
<div class="row" style="margin-top:10px">
<div><label>Sudut tutup</label><input type="number" id="close" min="0" max="180"></div>
<div style="flex:0"><button class="sec" onclick="servo('close')">Tes tutup</button></div>
</div>
<div class="row" style="margin-top:10px">
<div><label>Lama buka per pulsa (ms)</label><input type="number" id="pulse_ms" min="200" max="10000" step="100"></div>
<div><label>Jeda antar pulsa (ms)</label><input type="number" id="pause_ms" min="0" max="5000" step="100"></div>
</div>
<p class="hint">Takaran besar dibagi jadi beberapa pulsa buka-tutup supaya pakan tidak macet di corong.</p>
</section>

<section class="card">
<h2>Sensor level pakan</h2>
<div class="row">
<div><label>Jarak saat kosong (cm)</label><input type="number" id="empty_cm" step="0.5"></div>
<div style="flex:0"><button class="sec" onclick="useDist('empty_cm')">Pakai jarak sekarang</button></div>
</div>
<div class="row" style="margin-top:10px">
<div><label>Jarak saat penuh (cm)</label><input type="number" id="full_cm" step="0.5"></div>
<div style="flex:0"><button class="sec" onclick="useDist('full_cm')">Pakai jarak sekarang</button></div>
</div>
<div class="row" style="margin-top:10px">
<div><label>Peringatan hampir habis (%)</label><input type="number" id="low_pct" min="0" max="100"></div>
</div>
<p class="hint">JSN-SR04T punya zona buta sekitar 20-25 cm, jadi jarak penuh jangan lebih kecil dari itu.</p>
</section>

<section class="card">
<h2>Umum</h2>
<div class="row">
<div><label>Nama perangkat</label><input id="name"></div>
<div><label>Zona waktu</label><select id="tz"><option value="7">WIB (UTC+7)</option><option value="8">WITA (UTC+8)</option><option value="9">WIT (UTC+9)</option></select></div>
<div><label>Kecerahan display (0-7)</label><input type="number" id="brightness" min="0" max="7"></div>
<div><label>Takaran tombol fisik (g)</label><input type="number" id="test_g" min="1" max="500" step="1"></div>
</div>
<div class="row" style="margin-top:12px">
<label style="display:flex;gap:8px;align-items:center;color:var(--tx);font-size:14px"><input type="checkbox" id="buzzer"> Buzzer aktif</label>
<label style="display:flex;gap:8px;align-items:center;color:var(--tx);font-size:14px"><input type="checkbox" id="beep_before"> Bunyi sebelum pakan keluar</label>
</div>
<div class="row" style="margin-top:12px">
<button onclick="saveCfg()">Simpan pengaturan</button>
<button class="sec" onclick="post('/api/beep',{})">Tes buzzer</button>
<button class="sec" onclick="syncTime()">Samakan jam dengan HP</button>
<button class="sec" onclick="post('/api/ntp',{})">Sinkron NTP</button>
</div>
</section>

<section class="card">
<h2>WiFi</h2>
<p class="hint" style="margin-top:0" id="wifiInfo">-</p>
<div class="row" style="margin-top:10px">
<div><label>SSID</label><input id="ssid" list="ssids"><datalist id="ssids"></datalist></div>
<div><label>Password</label><input id="pass" type="password"></div>
</div>
<div class="row" style="margin-top:10px">
<button class="sec" onclick="scan()">Cari jaringan</button>
<button onclick="saveWifi()">Simpan &amp; restart</button>
</div>
</section>

<section class="card">
<h2>Riwayat pakan</h2>
<table><thead><tr><th>Waktu</th><th>Gram</th><th>Sumber</th></tr></thead><tbody id="log"><tr><td colspan="3" class="hint">Belum ada</td></tr></tbody></table>
</section>

</main>
<div id="toast"></div>
<script>
const $=id=>document.getElementById(id);
let cfg={schedules:[]},st={};
const FIELDS=['open','close','pulse_ms','pause_ms','empty_cm','full_cm','low_pct','name','tz','brightness','test_g'];
function toast(m){const t=$('toast');t.textContent=m;t.classList.add('on');clearTimeout(t._h);t._h=setTimeout(()=>t.classList.remove('on'),2500)}
async function post(u,b){try{const r=await fetch(u,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)});const j=await r.json();toast(j.msg||'OK');return j}catch(e){toast('Gagal terhubung');return {ok:false}}}
function dur(g){const s=g/(cfg.gps||1);return s<60?s.toFixed(1)+' s':(s/60).toFixed(1)+' mnt'}
function p2(n){return String(n).padStart(2,'0')}
function renderSch(){
 const tb=$('sch');tb.innerHTML='';let sum=0;
 cfg.schedules.forEach((s,i)=>{
  if(s.en)sum+=+s.g;
  const tr=document.createElement('tr');
  tr.innerHTML=`<td><input type="checkbox" ${s.en?'checked':''} onchange="cfg.schedules[${i}].en=this.checked;renderSch()"></td>
  <td><input type="time" value="${p2(s.h)}:${p2(s.m)}" onchange="const v=this.value.split(':');cfg.schedules[${i}].h=+v[0];cfg.schedules[${i}].m=+v[1]"></td>
  <td><input type="number" min="1" step="1" value="${s.g}" style="width:90px" onchange="cfg.schedules[${i}].g=+this.value;renderSch()"></td>
  <td class="hint">${dur(s.g)}</td>
  <td><button class="del" onclick="cfg.schedules.splice(${i},1);renderSch()">Hapus</button></td>`;
  tb.appendChild(tr)});
 if(!cfg.schedules.length)tb.innerHTML='<tr><td colspan="5" class="hint">Belum ada jadwal</td></tr>';
 $('sumG').textContent=Math.round(sum);
}
function addSch(){if(cfg.schedules.length>=8)return toast('Maksimal 8 jadwal');cfg.schedules.push({en:true,h:12,m:0,g:30});renderSch()}
async function loadCfg(){
 cfg=await (await fetch('/api/config')).json();
 FIELDS.forEach(k=>{if($(k))$(k).value=cfg[k]});
 $('buzzer').checked=cfg.buzzer;$('beep_before').checked=cfg.beep_before;$('ssid').value=cfg.ssid||'';
 $('gps').textContent=(+cfg.gps).toFixed(2);renderSch();mgHint();
}
async function saveCfg(){
 const b={schedules:cfg.schedules,buzzer:$('buzzer').checked,beep_before:$('beep_before').checked};
 FIELDS.forEach(k=>{const v=$(k).value;b[k]=(k=='name')?v:+v});
 const j=await post('/api/config',b);if(j.ok)loadCfg();
}
function mgHint(){$('mgHint').textContent='Perkiraan servo terbuka '+dur(+$('mg').value||0)}
$('mg').oninput=mgHint;
async function feed(){const g=+$('mg').value;if(!(g>=1))return toast('Isi takaran minimal 1 gram');post('/api/feed',{grams:g})}
async function calRun(){post('/api/calibrate/run',{seconds:+$('cs').value})}
async function calSave(){const g=+$('cg').value;if(!(g>0))return toast('Isi hasil timbangan dulu');const j=await post('/api/calibrate/save',{seconds:+$('cs').value,grams:g});if(j.ok)loadCfg()}
async function servo(w){post('/api/servo',{angle:+$(w).value})}
function useDist(id){if(st.dist_cm==null)return toast('Sensor belum terbaca');$(id).value=st.dist_cm}
function syncTime(){const d=new Date();post('/api/time',{y:d.getFullYear(),mo:d.getMonth()+1,d:d.getDate(),h:d.getHours(),mi:d.getMinutes(),s:d.getSeconds()})}
async function scan(){toast('Mencari jaringan...');const a=await (await fetch('/api/scan')).json();$('ssids').innerHTML=a.map(n=>`<option value="${n.ssid}">${n.rssi} dBm</option>`).join('');toast(a.length+' jaringan ditemukan')}
function saveWifi(){if(!$('ssid').value)return toast('Isi SSID');post('/api/wifi',{ssid:$('ssid').value,pass:$('pass').value})}
async function poll(){
 try{
  st=await (await fetch('/api/status')).json();
  $('nm').textContent=st.name;$('clock').textContent=st.time;
  const l=st.level_pct;$('lvl').textContent=l<0?'error':l+' %';
  $('lvlbar').querySelector('i').style.width=(l<0?0:l)+'%';$('lvlbar').classList.toggle('low',st.low);
  $('lowmsg').style.display=st.low?'block':'none';$('rtcmsg').style.display=st.rtc_ok?'none':'block';$('safemsg').style.display=st.safe_mode?'block':'none';$('rr').textContent=st.reset_reason||'';
  $('dist').textContent=st.dist_cm==null?'--':st.dist_cm+' cm';
  $('today').textContent=Math.round(st.today_g)+' g';$('next').textContent=st.next_feed;
  $('btnFeed').disabled=st.feeding;
  const fb=$('fbar');fb.style.display=st.feeding?'block':'none';fb.querySelector('i').style.width=Math.max(0,st.progress)+'%';
  const w=st.wifi;$('net').textContent=w.connected?('WiFi '+w.rssi+' dBm'):(w.ap?'Mode AP':'Offline');
  $('wifiInfo').textContent=(w.connected?('Terhubung ke '+w.ssid+' · IP '+w.ip):'Belum terhubung ke WiFi')+(w.ap?(' · AP '+w.ap_name+' ('+w.ap_ip+')'):'');
  $('log').innerHTML=st.log.length?st.log.map(x=>`<tr><td>${x.t}</td><td>${Math.round(x.g)}</td><td>${x.s}</td></tr>`).join(''):'<tr><td colspan="3" class="hint">Belum ada</td></tr>';
 }catch(e){$('net').textContent='Terputus'}
 setTimeout(poll,st.feeding?500:2000);
}
loadCfg();poll();
</script>
</body>
</html>)rawliteral";

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace matrix {

constexpr const char* PAGE = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Antenna matrix</title>
<style>
:root{color-scheme:light dark;--bg:#f3f5f7;--card:#fff;--ink:#17202a;--soft:#5b6875;--line:#d5dbe1;--on:#1a7f52;--tx:#c0392b;--warn:#a76200;--act:#1d5fa8}
@media(prefers-color-scheme:dark){:root{--bg:#11161b;--card:#1a2128;--ink:#e6ebf0;--soft:#9aa7b4;--line:#34404b;--on:#2a9a68;--tx:#ff7b6b;--warn:#e8a33d;--act:#74b0f2}}
*{box-sizing:border-box}
body{font:16px/1.4 system-ui,sans-serif;background:var(--bg);color:var(--ink);max-width:48rem;margin:0 auto;padding:1rem}
header{display:flex;flex-wrap:wrap;gap:.5rem 1rem;align-items:center;justify-content:space-between;margin-bottom:1rem}
h1{font-size:1.35rem;margin:0}h2,summary{font-size:1.05rem;font-weight:600;margin:0}
.chips{display:flex;flex-wrap:wrap;gap:.4rem}
.chip{display:flex;align-items:center;gap:.4rem;font-size:.85rem;padding:.25rem .65rem;border:1px solid var(--line);border-radius:1rem;background:var(--card);white-space:nowrap}
.chip i{width:.6rem;height:.6rem;border-radius:50%;background:var(--soft)}
.ok i{background:var(--on)}.warn i{background:var(--warn)}.bad i{background:var(--tx)}
.bars{display:flex;align-items:flex-end;gap:2px;height:.8rem}.bars b{width:3px;background:var(--line)}.bars b.lit{background:var(--on)}
.card{background:var(--card);border:1px solid var(--line);border-radius:.6rem;padding:1rem;margin-bottom:1rem}
#say:empty{display:none}#say{margin:0 0 1rem;padding:.6rem 1rem;border-left:4px solid var(--warn);background:var(--card)}
table{border-collapse:separate;border-spacing:.3rem;width:100%;table-layout:fixed}
th{font-size:.9rem;padding:.25rem;overflow-wrap:anywhere}tbody th{text-align:left}td{padding:0}
td button{display:block;width:100%;min-height:3rem;border:1px solid var(--line);border-radius:.4rem;background:var(--bg);color:inherit;font:inherit}
td button:enabled{cursor:pointer}td button:enabled:hover{border-color:var(--act)}td button:disabled{opacity:.5}
td button[aria-pressed=true]{background:var(--on);border-color:var(--on);color:#fff}
:focus-visible{outline:2px solid var(--act);outline-offset:2px}
.tx{color:var(--tx)}
dl{display:grid;grid-template-columns:max-content 1fr;gap:.35rem 1rem;margin:.75rem 0 0}dt{color:var(--soft)}dd{margin:0;overflow-wrap:anywhere}
summary{cursor:pointer}
label{display:block;margin:.6rem 0}label.c{display:inline-block;margin-right:1rem}
input:not([type=checkbox]){width:100%;padding:.5rem;font:inherit;color:inherit;background:var(--bg);border:1px solid var(--line);border-radius:.35rem}
.pw{position:relative;display:block}.pw input{padding-right:3rem!important}
.pw button{position:absolute;right:0;top:0;height:100%;width:2.75rem;border:0;background:none;color:var(--soft);cursor:pointer;padding:.6rem}
.pw svg{width:100%;height:100%;display:block}.pw [aria-pressed=true] line{display:none}
fieldset{border:0;border-top:1px solid var(--line);margin:1rem 0 0;padding:.75rem 0 0}legend{font-weight:600;padding:0 .5rem 0 0}
fieldset p{color:var(--soft);font-size:.9rem;margin:.4rem 0}fieldset p.tx{color:var(--tx)}
.go{font:inherit;padding:.55rem 1.1rem;border:1px solid var(--act);border-radius:.4rem;background:none;color:var(--act);cursor:pointer}
@media(max-width:30rem){th{font-size:.78rem;padding:.1rem}dl{grid-template-columns:1fr;gap:0}dd{margin-bottom:.5rem}.card{padding:.75rem}}
</style>
<header><h1>Antenna matrix</h1><div class="chips">
<span class="chip" id="c_net"><i></i><span></span><span class="bars" hidden><b style="height:30%"></b><b style="height:53%"></b><b style="height:76%"></b><b style="height:100%"></b></span></span>
<span class="chip" id="c_mqtt"><i></i><span></span></span>
<span class="chip" id="c_relays"><i></i><span></span></span></div></header>
<p id="say" role="status"></p>
<section class="card"><table><thead><tr id="head"></tr></thead><tbody id="rows"></tbody></table></section>
<section class="card"><h2>Status</h2><dl id="info"></dl></section>
<details class="card" id="settings"><summary>Settings</summary><form id="form">
<fieldset><legend>Radios</legend><div id="radios"></div>
<label class="c"><input type="checkbox" id="low"> TX inhibit outputs inverted</label></fieldset>
<fieldset><legend>Antennas</legend><div id="antennas"></div></fieldset>
<fieldset><legend>Wiring</legend>
<label>Radios<input name="port_count" type="number" min="1" max="8"></label>
<label>Antennas<input name="antenna_count" type="number" min="1" max="8"></label>
<label>Relay modules, address:relays<input name="modules" placeholder="1:32, 2:16"></label>
<label>First relay of each switch, antennas first, then radios (empty: one after the other)<input name="first"></label>
<p>Used after a restart.</p></fieldset>
<fieldset><legend>Network</legend>
<p class="tx" id="network"></p>
<label>Wi-Fi name, 2.4 GHz<input name="ssid" maxlength="32" list="networks" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="off"></label>
<datalist id="networks"></datalist>
<label>Wi-Fi password (empty: unchanged)<span class="pw"><input name="wifi_password" type="password" maxlength="64" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="new-password"></span></label>
<label>New password for this page, user "admin" (empty: unchanged)<span class="pw"><input name="password" type="password" maxlength="63" autocomplete="new-password"></span></label>
<p>A new Wi-Fi is used after a restart. If it can't be joined, the network antenna-matrix opens again after 40 seconds.</p></fieldset>
<fieldset><legend>MQTT</legend>
<label>Broker (empty: no MQTT)<input name="mqtt" maxlength="100" placeholder="mqtt://192.168.1.10:1883"></label>
<label>User<input name="mqtt_user" maxlength="63" autocomplete="off"></label>
<label>Password (empty: unchanged)<span class="pw"><input name="mqtt_password" type="password" maxlength="63" autocomplete="new-password"></span></label>
<label>Topic<input name="mqtt_topic" maxlength="60"></label>
<p>Used after a restart.</p>
<label class="c"><input type="checkbox" id="ha"> Show up in Home Assistant</label></fieldset>
<p><button class="go">Save</button> <button class="go" name="restart" value="1">Save and restart</button></p></form></details>
<script>
const $=id=>document.getElementById(id),el=(t,p={})=>Object.assign(document.createElement(t),p);
let now,note='',until=0;
// Behind a proxy the page may be at a sub path, with or without a / at the end.
const at=path=>location.pathname.replace(/\/?$/,path);
const say=(t,s=4)=>{note=t;until=Date.now()+s*1000;show()};
async function post(path,data){
  try{const r=await fetch(at(path),{method:'POST',body:new URLSearchParams(data)});
    say(r.ok?(path=='/set'?'':data.restart?'Restarting. Go to your Wi-Fi and open http://antenna-matrix.local':'Saved'):await r.text(),data.restart&&r.ok?60:4)}catch{say('No connection')}
  load()}
// The eye of a password field.
for(const box of document.querySelectorAll('.pw')){
  const input=box.firstChild,b=el('button',{type:'button'});
  b.innerHTML='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/><line x1="4" y1="20" x2="20" y2="4"/></svg>';
  const set=on=>{input.type=on?'text':'password';b.setAttribute('aria-pressed',on);b.setAttribute('aria-label',b.title=on?'Hide the password':'Show the password')};
  b.onclick=()=>set(input.type=='password');set(false);box.append(b)}
const strength=s=>s>=-55?4:s>=-67?3:s>=-75?2:1;
function chip(id,kind,text){const c=$(id);c.className='chip '+kind;c.children[1].textContent=text}
function state(){
  const i=now&&now.info||{},up=i.network=='connected',wifi=!!i.wifi_signal,bars=$('c_net').children[2];
  chip('c_net',!now?'bad':up?'ok':'warn',!now?'No connection':wifi?'Wi-Fi '+i.wifi_signal+' dBm':up?'Network':i.network=='setup'?'Setup network':'Network: '+(i.network||'?'));
  bars.hidden=!wifi;[...bars.children].forEach((b,n)=>b.className=wifi&&n<strength(i.wifi_signal)?'lit':'');
  chip('c_mqtt',!now||i.mqtt=='off'?'':i.mqtt=='connected'?'ok':i.mqtt=='connecting'?'warn':'bad','MQTT '+(now?i.mqtt:'?'));
  chip('c_relays',!now?'':now.online?'ok':'bad',!now?'Relays ?':now.online?'Relays OK':'Relays: no answer');
  if(!now)return;
  const t=i.uptime,days=Math.floor(t/86400),two=n=>String(Math.floor(n)).padStart(2,'0');
  const rows=[['Network',(i.wifi_name?i.wifi_name+', ':'')+i.network+(wifi?', '+i.wifi_signal+' dBm ('+['weak','fair','good','very good'][strength(i.wifi_signal)-1]+'), channel '+i.wifi_channel:'')],
    ['Address',i.ip+', MAC '+i.mac],['MQTT',i.mqtt],
    ['Relay modules',(now.online?'answering':'not answering')+(i.modbus_error?', '+i.modbus_error:'')],
    ['Modbus',i.modbus_requests+' requests, '+i.modbus_failed+' failed'],
    ['Antenna Genius',i.programs+(i.programs==1?' program':' programs')+' connected'],
    ['Running for',(days?days+' d ':'')+two(t/3600%24)+':'+two(t/60%60)+':'+two(t%60)+', last start: '+i.last_start],
    ['Free memory',Math.round(i.free_memory/1024)+' KB'],['Firmware built',i.built]];
  if(!$('info').children.length)for(const[k]of rows)$('info').append(el('dt',{textContent:k}),el('dd'));
  rows.forEach(([,v],n)=>$('info').children[2*n+1].textContent=v)}
function show(){
  state();
  $('say').textContent=Date.now()<until&&note?note:!now?'No connection':now.online?'':'The relay board does not answer. Positions are the last known ones.';
  if(!now)return;
  $('head').replaceChildren(el('th'),...now.antennas.map(a=>el('th',{textContent:a})));
  // Keep the buttons, so that the focus stays.
  if(!$('rows').children.length)now.radios.forEach((_,r)=>{
    const tr=el('tr');tr.append(el('th'));
    now.antennas.forEach((_,a)=>{const td=el('td'),b=el('button');
      b.onclick=()=>post('/set',{port:r+1,antenna:now.ports[r+1]==a+1?0:a+1});
      td.append(b);tr.append(td)});
    $('rows').append(tr)});
  now.radios.forEach((name,r)=>{const tr=$('rows').children[r],th=tr.children[0];
    th.textContent=name+(now.ptt[r]?' (TX)':'');th.className=now.ptt[r]?'tx':'';
    now.antennas.forEach((ant,a)=>{const b=tr.children[a+1].children[0],on=now.ports[r+1]==a+1;
      b.setAttribute('aria-pressed',on);b.setAttribute('aria-label',name+' on '+ant);
      b.textContent=on?'●':now.moving[r]?'…':'';b.disabled=!now.online})})}
async function load(){try{const r=await fetch(at('/status'));now=r.ok?await r.json():null}catch{now=null}show()}
async function settings(){
  await load();if(!now)return;const s=await(await fetch(at('/settings'))).json();
  now.radios.forEach((n,i)=>{const d=$('radios'),l=el('label',{textContent:'Radio '+(i+1)});
    l.append(el('input',{name:'radio'+(i+1),value:n,maxLength:24}));d.append(l);
    for(const[k,t]of[['receivers','receiver only'],['ptt_open','PTT input inverted']]){
      const c=el('label',{className:'c'});c.append(el('input',{type:'checkbox',checked:s[k]>>i&1}),' '+t);
      c.firstChild.dataset.k=k;c.firstChild.dataset.i=i;d.append(c)}});
  now.antennas.forEach((n,i)=>{const l=el('label',{textContent:'Antenna '+(i+1)});
    l.append(el('input',{name:'antenna'+(i+1),value:n,maxLength:24}));$('antennas').append(l)});
  $('network').textContent=s.network;$('networks').replaceChildren(...[...new Set(s.networks)].filter(n=>n).map(value=>el('option',{value})));
  if(s.network)$('settings').open=true;
  $('low').checked=s.inhibit_low;$('ha').checked=s.home_assistant;
  for(const k of['ssid','mqtt','mqtt_user','mqtt_topic','port_count','antenna_count','modules','first'])$('form').elements[k].value=s[k]}
$('form').onsubmit=e=>{e.preventDefault();const d=Object.fromEntries(new FormData(e.target,e.submitter));
  for(const k of['receivers','ptt_open'])d[k]=[...document.querySelectorAll('[data-k='+k+']')].reduce((m,c)=>m|c.checked<<c.dataset.i,0);
  d.inhibit_low=+$('low').checked;d.home_assistant=+$('ha').checked;post('/settings',d)};
settings();setInterval(load,1000);
</script></html>
)HTML";

}  // namespace matrix

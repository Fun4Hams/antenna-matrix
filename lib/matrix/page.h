// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace matrix {

constexpr const char* PAGE = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Antenna matrix</title>
<style>
:root{color-scheme:light dark;--on:#1f7a4d;--tx:#c0392b;--line:#8886}
body{font:16px system-ui,sans-serif;max-width:44rem;margin:0 auto;padding:1rem}
h1{font-size:1.4rem}table{border-collapse:collapse;width:100%;table-layout:fixed}
th,td{padding:.25rem;overflow-wrap:anywhere}tbody th{text-align:left}
td button{width:100%;min-height:3rem;border:1px solid var(--line);border-radius:.4rem;background:none;color:inherit;font:inherit}
td button[aria-pressed=true]{background:var(--on);color:#fff}
.tx{color:var(--tx)}#say{min-height:1.5em}
label{display:block;margin:.5rem 0}label.c{display:inline-block;margin-right:1rem}
input:not([type=checkbox]){width:100%;box-sizing:border-box;padding:.4rem;font:inherit}
fieldset{border:1px solid var(--line);border-radius:.4rem;margin:1rem 0}
form button{font:inherit;padding:.5rem 1rem}
</style>
<h1>Antenna matrix</h1>
<p id="say" role="status"></p>
<table><thead><tr id="head"></tr></thead><tbody id="rows"></tbody></table>
<details><summary>Settings</summary><form id="form">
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
<label>Wi-Fi password (empty: unchanged)<input name="wifi_password" maxlength="64" autocapitalize="none" autocorrect="off" spellcheck="false" autocomplete="off"></label>
<label>New password for this page, user "admin" (empty: unchanged)<input name="password" type="password" maxlength="63" autocomplete="new-password"></label>
<p>A new Wi-Fi is used after a restart. If it can't be joined, the network antenna-matrix opens again after 40 seconds.</p></fieldset>
<fieldset><legend>MQTT</legend>
<label>Broker (empty: no MQTT)<input name="mqtt" maxlength="100" placeholder="mqtt://192.168.1.10:1883"></label>
<label>User<input name="mqtt_user" maxlength="63" autocomplete="off"></label>
<label>Password (empty: unchanged)<input name="mqtt_password" type="password" maxlength="63" autocomplete="off"></label>
<label>Topic<input name="mqtt_topic" maxlength="60"></label>
<p>Used after a restart.</p></fieldset>
<button>Save</button> <button name="restart" value="1">Save and restart</button></form></details>
<script>
const $=id=>document.getElementById(id),el=(t,p={})=>Object.assign(document.createElement(t),p);
let now,note='',until=0;
const say=(t,s=4)=>{note=t;until=Date.now()+s*1000;show()};
async function post(path,data){
  try{const r=await fetch(path,{method:'POST',body:new URLSearchParams(data)});
    say(r.ok?(path=='/set'?'':data.restart?'Restarting. Go to your Wi-Fi and open http://antenna-matrix.local':'Saved'):await r.text(),data.restart&&r.ok?60:4)}catch{say('No connection')}
  load()}
function show(){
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
async function load(){try{const r=await fetch('/status');now=r.ok?await r.json():null}catch{now=null}show()}
async function settings(){
  await load();if(!now)return;const s=await(await fetch('/settings')).json();
  now.radios.forEach((n,i)=>{const d=$('radios'),l=el('label',{textContent:'Radio '+(i+1)});
    l.append(el('input',{name:'radio'+(i+1),value:n,maxLength:24}));d.append(l);
    for(const[k,t]of[['receivers','receiver only'],['ptt_open','PTT input inverted']]){
      const c=el('label',{className:'c'});c.append(el('input',{type:'checkbox',checked:s[k]>>i&1}),' '+t);
      c.firstChild.dataset.k=k;c.firstChild.dataset.i=i;d.append(c)}});
  now.antennas.forEach((n,i)=>{const l=el('label',{textContent:'Antenna '+(i+1)});
    l.append(el('input',{name:'antenna'+(i+1),value:n,maxLength:24}));$('antennas').append(l)});
  $('network').textContent=s.network;$('networks').replaceChildren(...[...new Set(s.networks)].filter(n=>n).map(value=>el('option',{value})));
  if(s.network)document.querySelector('details').open=true;
  $('low').checked=s.inhibit_low;
  for(const k of['ssid','mqtt','mqtt_user','mqtt_topic','port_count','antenna_count','modules','first'])$('form').elements[k].value=s[k]}
$('form').onsubmit=e=>{e.preventDefault();const d=Object.fromEntries(new FormData(e.target,e.submitter));
  for(const k of['receivers','ptt_open'])d[k]=[...document.querySelectorAll('[data-k='+k+']')].reduce((m,c)=>m|c.checked<<c.dataset.i,0);
  d.inhibit_low=+$('low').checked;post('/settings',d)};
settings();setInterval(load,1000);
</script></html>
)HTML";

}  // namespace matrix

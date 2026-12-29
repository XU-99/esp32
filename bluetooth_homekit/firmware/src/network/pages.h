#pragma once

#include <Arduino.h>

namespace network {
namespace pages {

constexpr char kStatus[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>家庭设备</title>
<style>
:root{font-family:system-ui,-apple-system,"Microsoft YaHei",sans-serif;color:#172d2a;background:#f2f6f4}
*{box-sizing:border-box}body{margin:0}main{max-width:960px;margin:auto;padding:clamp(20px,5vw,44px) 16px 36px}
h1,h2,p,dl,dd{margin:0}h1{font-size:clamp(24px,4vw,32px)}h2{font-size:19px}.sub,.fresh,dt,summary{color:#526c65}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
.page-head{margin-bottom:16px}.page-head .sub,.device-head .sub{font-size:13px}
#notice,#lampMessage{margin:10px 0;color:#96351e;font-size:14px}#notice:empty,#lampMessage:empty{display:none}
.devices{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,330px),1fr));gap:14px}
.device,.board{min-width:0;padding:clamp(16px,3vw,24px);border:1px solid #dce6e1;border-radius:16px;background:#fff}
.device-head{margin-bottom:14px}.device-head .sub{margin-top:3px}
.readings{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;margin:0 0 14px}
.metric,.lamp-control{padding:12px;border-radius:10px;background:#f0f6f2}.metric dt,.fresh{font-size:13px}
.value{font-size:clamp(26px,7.8vw,44px);font-weight:700;line-height:1.3;letter-spacing:-.04em;white-space:nowrap;font-variant-numeric:tabular-nums}
.unit{font-size:.40em;font-weight:600;letter-spacing:0}.fresh.live{color:#146843}.fresh.stale{color:#984513}
.info>div{display:flex;align-items:baseline;justify-content:space-between;gap:10px;padding:7px 0;font-size:14px}
.info dt{flex:none}.info dd{text-align:right;overflow-wrap:anywhere}.info .fresh{margin-left:5px}
details{margin-top:6px;border-top:1px solid #e8eeea}summary{width:fit-content;padding:12px 0;font-size:14px}
.lamp-control{min-height:76px;margin-bottom:10px}.lamp-control strong{font-size:21px}
.button{min-height:44px;display:inline-flex;align-items:center;justify-content:center;padding:10px 18px;border:0;border-radius:9px;background:#16664d;color:white;text-decoration:none;font:inherit;font-weight:650;font-size:14px}
.button:disabled{background:#dce5df;color:#415c54}.button:focus-visible,summary:focus-visible{outline:3px solid #348367;outline-offset:3px}
.board{margin-top:22px}.board>.row{margin-bottom:8px}.board-title{display:flex;align-items:center;gap:10px}
.maintenance{background:#e9f2ec;color:#19553e}.badge{padding:4px 9px;border-radius:99px;font-size:12px;background:#e5edeb;color:#48655e}
.badge.online{background:#d6f3e4;color:#14633f}.badge.offline{background:#ffe5dd;color:#a32e1b}
.settings{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px;border:0;padding:0;margin:14px 0}
.settings label{font-size:13px;color:#526c65}.settings select{display:block;width:100%;min-height:44px;margin-top:3px;padding:6px;border:1px solid #cad7ce;border-radius:8px;background:white;color:#172d2a;font:inherit;font-size:16px}
.settings select:focus-visible{outline:3px solid #348367}.device-message{color:#96351e;font-size:14px;margin:8px 0 0}.device-message:empty{display:none}
@media(min-width:710px){.board .info{display:grid;grid-template-columns:1fr 1fr;column-gap:36px}}
</style>
</head>
<body><main>
<header class="row page-head"><h1>设备列表</h1><p class="sub">每 5 秒更新</p></header>
<p id="notice" role="status">正在获取设备状态…</p>
<section class="devices" aria-label="家庭设备">
  <article class="device" aria-labelledby="climateTitle">
    <header class="device-head"><h2 id="climateTitle">温湿度计</h2></header>
    <dl class="readings">
      <div class="metric"><dt>温度</dt><dd class="value"><span id="temperature">--</span><span class="unit"> °C</span></dd><dd class="fresh" id="temperatureState">等待数据</dd></div>
      <div class="metric"><dt>湿度</dt><dd class="value"><span id="humidity">--</span><span class="unit"> %</span></dd><dd class="fresh" id="humidityState">等待数据</dd></div>
    </dl>
    <dl class="info"><div><dt>电量</dt><dd><span id="battery">--</span><span class="fresh" id="batteryState">等待数据</span></dd></div>
      <div><dt>最近收到数据</dt><dd id="sensorAge">--</dd></div></dl>
    <details><summary>蓝牙接收详情</summary><dl class="info">
      <div><dt>信号强度</dt><dd id="sensorRssi">--</dd></div><div><dt>接收数据包</dt><dd id="packets">--</dd></div><div><dt>已拒绝数据包</dt><dd id="rejected">--</dd></div>
    </dl></details>
  </article>
  <article class="device" aria-labelledby="lampTitle">
    <header class="device-head"><h2 id="lampTitle">灯</h2><p class="sub">小米智能插座 4</p></header>
    <div class="row lamp-control"><strong id="lampState" role="status">等待状态</strong><button class="button" type="button" id="lampPower" disabled>开关灯</button></div>
    <p id="lampMessage" role="status"></p>
    <dl class="info"><div><dt>插座 IP</dt><dd id="lampIp">--</dd></div><div><dt>最近确认状态</dt><dd id="lampAge">--</dd></div></dl>
  </article>
  <template id="climateCard"><article class="device">
    <header class="device-head row"><h2></h2><button class="button power" type="button" disabled>电源</button></header>
    <div class="row"><span class="badge state" role="status"></span><p class="sub measurement"></p></div>
    <form><fieldset class="settings"></fieldset><button class="button" type="submit" disabled>应用设置</button></form>
    <p class="device-message" role="status"></p>
  </article></template>
</section>
<section class="board" aria-labelledby="boardTitle">
  <header class="row"><div class="board-title"><h2 id="boardTitle">开发板维护</h2><span id="connection" class="badge">连接中</span></div>
    <a class="button maintenance" href="/update">无线升级</a></header>
  <dl class="info"><div><dt>家庭配对</dt><dd id="paired">--</dd></div><div><dt>固件版本</dt><dd id="firmware">--</dd></div>
    <div><dt>Wi-Fi</dt><dd id="wifi">--</dd></div><div><dt>开发板 IP</dt><dd id="ip">--</dd></div></dl>
  <details><summary>运行详情</summary><dl class="info"><div><dt>Wi-Fi 信号</dt><dd id="wifiRssi">--</dd></div><div><dt>设备 MAC</dt><dd id="mac">--</dd></div>
    <div><dt>运行时间</dt><dd id="uptime">--</dd></div><div><dt>可用内部内存</dt><dd id="internal">--</dd></div><div><dt>可用 PSRAM</dt><dd id="psram">--</dd></div></dl></details>
</section>
</main>
<script>
'use strict';
const element=id=>document.getElementById(id);
const text=(id,value)=>{element(id).textContent=value;};
const number=value=>typeof value==='number'&&Number.isFinite(value)?value:null;
const show=value=>value===null||value===undefined||value===''?'--':String(value);
function duration(value){
  value=number(value);if(value===null||value<0)return '--';
  value=Math.floor(value);const days=Math.floor(value/86400),hours=Math.floor(value%86400/3600),minutes=Math.floor(value%3600/60),seconds=value%60;
  if(days)return days+'天 '+hours+'小时';if(hours)return hours+'小时 '+minutes+'分';if(minutes)return minutes+'分 '+seconds+'秒';return seconds+'秒';
}
function bytes(value){value=number(value);if(value===null||value<0)return '--';if(value<1024)return value+' B';if(value<1048576)return (value/1024).toFixed(1)+' KiB';return (value/1048576).toFixed(1)+' MiB';}
function reading(id,stateId,value,fresh){
  value=number(value);text(id,value===null?'--':value.toFixed(1));
  const state=element(stateId);state.textContent=value===null?'等待数据':fresh===true?'实时':'已过期';state.className='fresh'+(value===null?'':fresh===true?' live':' stale');
}
let lampOn=null,changing=null,version=0;
const lampButton=element('lampPower');
function updateButton(){
  lampButton.disabled=!!changing||lampOn===null;
  lampButton.textContent=changing===lampButton?'控制中…':lampOn===null?'开关灯':lampOn?'关灯':'开灯';
}
function displayLamp(lamp){
  text('lampTitle',lamp?.name||'灯');
  lampOn=lamp&&lamp.online&&typeof lamp.on==='boolean'?lamp.on:null;
  const state=!lamp?'等待状态':!lamp.configured?'插座未配置':!lamp.online?'插座未连接':lampOn===null?'状态待确认':lampOn?'已开灯':'已关灯';
  text('lampState',state);
  text('lampIp',show(lamp?.ip));
  text('lampAge',typeof lamp?.age_s==='number'?duration(lamp.age_s)+'前':'--');
  updateButton();
}
const climateViews=new Map();
const climateFields={
  mode:['运行模式',['自动','制冷','除湿','制热','送风']],
  fan:['风速',['自动','低','中','高']],swing:['扫风',['关','开']],level:['加热档位',['常规','低','高']]
};
function updateClimateButtons(){
  for(const view of climateViews.values()){
    const known=view.online&&typeof view.values.on==='boolean';
    view.power.disabled=!known||!!changing;
    view.power.textContent=changing===view.power?'控制中…':!known?'电源':view.values.on?'关机':'开机';
    view.fields.disabled=!view.online||changing===view.button;
    view.button.disabled=!view.online||!!changing||!view.dirty.size;
    view.button.textContent=changing===view.button?'正在应用…':'应用设置';
  }
}
function createClimate(id,heater){
  const template=element('climateCard'),card=template.content.firstElementChild.cloneNode(true);
  const fields=card.querySelector('fieldset'),button=card.querySelector('[type=submit]'),power=card.querySelector('.power'),message=card.querySelector('.device-message');
  const heading=card.querySelector('h2');heading.id='climate-'+id;card.setAttribute('aria-labelledby',heading.id);
  const view={card,fields,button,power,online:false,dirty:new Set(),values:{}};
  climateViews.set(id,view);template.before(card);
  for(const key of heater?['target','level']:['mode','target','fan','swing']){
    const label=document.createElement('label'),select=document.createElement('select');
    const [title,options]=key==='target'?['目标温度',Array.from({length:heater?13:15},(_,i)=>(16+i)+' °C')]:climateFields[key];
    label.textContent=title;select.name=key;
    const unknown=new Option('--','');unknown.disabled=true;select.add(unknown);
    options.forEach((name,i)=>select.add(new Option(name,String(key==='target'?i+16:i))));
    label.append(select);fields.append(label);
    select.onchange=()=>{
      if(Number(select.value)===view.values[key])view.dirty.delete(key);else view.dirty.add(key);
      message.textContent='';updateClimateButtons();
    };
  }
  function send(trigger,changes){
    message.textContent='';
    control(trigger,'/api/climate',{headers:{'Content-Type':'application/json','X-Climate-Id':String(id)},body:JSON.stringify(changes)},
      data=>{
        const row=data.climates?.find(row=>row.id===id);
        if(!row?.online||(trigger===power&&row.on!==Boolean(changes.power)))throw new Error('未能确认设备状态');
        if(trigger===button)view.dirty.clear();
      },error=>{
        if(trigger===power){view.values.on=null;card.querySelector('.state').textContent='状态待确认';}
        message.textContent=error;
      });
  }
  power.onclick=()=>{if(!power.disabled)send(power,{power:view.values.on?0:1});};
  card.querySelector('form').onsubmit=event=>{
    event.preventDefault();if(button.disabled)return;
    const changes={};for(const key of view.dirty)changes[key]=Number(fields.elements[key].value);
    send(button,changes);
  };
  return view;
}
function displayClimates(rows){
  for(const view of climateViews.values())view.online=false;
  for(const row of rows||[]){
    const heater=row.type==='heater',view=climateViews.get(row.id)||createClimate(row.id,heater);
    view.online=row.online===true;
    view.card.querySelector('h2').textContent=row.name;
    const state=view.card.querySelector('.state');
    state.textContent=!row.configured?'未配置':!view.online?'离线':row.on===true?'已开启':row.on===false?'已关闭':'等待状态';
    state.className='badge state '+(view.online?'online':'offline');
    const measurements=[];
    if(heater&&view.online&&number(row.room_c)!==null)measurements.push('室温 '+row.room_c.toFixed(1)+' °C');
    if(heater&&row.on&&typeof row.heating==='boolean')measurements.push(row.heating?'正在加热':'待机');
    if(!heater&&view.online&&number(row.watts)!==null)measurements.push('当前功率 '+Number(row.watts.toFixed(1))+' W');
    view.card.querySelector('.measurement').textContent=measurements.join(' · ');
    view.values=row;
    for(const select of view.fields.elements){
      if(view.online&&Number(select.value)===view.values[select.name])view.dirty.delete(select.name);
      if(view.dirty.has(select.name)||(view.online&&document.activeElement===select))continue;
      const value=view.values[select.name];select.value=view.online&&number(value)!==null?String(value):'';
    }
  }
  updateClimateButtons();
}
function display(data){
  reading('temperature','temperatureState',data.temperature_c,data.temperature_fresh);
  reading('humidity','humidityState',data.humidity_percent,data.humidity_fresh);
  displayLamp(data.lamp);
  displayClimates(data.climates);
  const battery=number(data.battery_percent);text('battery',battery===null?'--':battery+'%');
  text('batteryState',battery===null?'等待数据':data.battery_fresh===true?'实时':'已过期');
  const age=duration(data.sensor_age_s);text('sensorAge',age==='--'?age:age+'前');const signal=number(data.sensor_rssi);text('sensorRssi',signal===null?'--':signal+' dBm');
  text('packets',show(data.packets));text('rejected',show(data.rejected));
  text('wifi',data.wifi_connected===true?'已连接':data.wifi_connected===false?'未连接':'--');
  const wifiSignal=number(data.wifi_rssi);text('wifiRssi',wifiSignal===null?'--':wifiSignal+' dBm');
  text('ip',show(data.ip));text('mac',show(data.mac));text('paired',data.paired===true?'已配对':data.paired===false?'未配对':'--');
  text('uptime',duration(data.uptime_s));text('firmware',show(data.firmware));text('internal',bytes(data.free_internal));text('psram',bytes(data.free_psram));
}
let pending=false;
async function refresh(){
  if(pending||changing)return;pending=true;const started=version,controller=new AbortController();const timeout=setTimeout(()=>controller.abort(),4500);
  try{
    const response=await fetch('/api/status',{cache:'no-store',signal:controller.signal});if(!response.ok)throw new Error('HTTP');
    const data=await response.json();if(started!==version)return;if(!data||typeof data!=='object'||Array.isArray(data))throw new Error('JSON');display(data);
    text('connection','在线');element('connection').className='badge online';text('notice','');
  }catch(error){if(started!==version)return;text('connection','离线');element('connection').className='badge offline';text('notice','无法连接设备，页面保留的读数可能已过期。');
    lampOn=null;updateButton();text('lampState','无法连接开发板');text('lampAge','--');
    for(const view of climateViews.values()){
      view.online=false;view.card.querySelector('.state').textContent='无法连接开发板';view.card.querySelector('.state').className='badge state offline';
      view.card.querySelector('.measurement').textContent='';
      for(const select of view.fields.elements)if(!view.dirty.has(select.name))select.value='';
    }
    updateClimateButtons();
    for(const id of ['temperatureState','humidityState']){text(id,'离线');element(id).className='fresh stale';}text('batteryState','离线');}
  finally{clearTimeout(timeout);pending=false;}
}
async function control(button,url,options,accepted,failed){
  if(changing)return;
  changing=button;version++;updateButton();updateClimateButtons();
  const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),12000);
  try{
    const response=await fetch(url,{...options,method:'POST',signal:controller.signal});
    const data=await response.json();
    if(!response.ok)throw new Error(data.message||'未能确认设备状态');
    accepted(data);display(data);
  }catch(error){
    failed(error.name==='AbortError'?'操作超时，正在刷新状态。':error instanceof TypeError?'连接中断，正在刷新状态。':error.message);
  }finally{clearTimeout(timeout);changing=null;updateButton();updateClimateButtons();refresh();}
}
lampButton.addEventListener('click',()=>{
  if(changing||lampOn===null)return;
  text('lampMessage','');
  control(lampButton,'/api/lamp',{headers:{'X-Lamp-Power':lampOn?'off':'on'}},
    data=>{if(!data.lamp)throw new Error('未能确认灯的状态');},
    message=>{lampOn=null;text('lampState','状态待确认');text('lampMessage',message);});
});
refresh();setInterval(refresh,5000);
</script>
</body></html>)HTML";

constexpr char kUpdate[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>无线升级</title>
<style>
:root{font-family:system-ui,-apple-system,"Microsoft YaHei",sans-serif;color:#172d2a;background:#f2f6f4}
*{box-sizing:border-box}body{margin:0}main{max-width:560px;margin:auto;padding:24px 16px 36px}
h1{font-size:24px;margin:0 0 8px}p{line-height:1.6}a{color:#16664d}a:focus-visible,button:focus-visible,input:focus-visible{outline:3px solid #7ecfae;outline-offset:3px}
.panel{background:#fff;border:1px solid #dce8e3;border-radius:16px;padding:20px;margin-top:18px}
.description{color:#56716b;font-size:14px}.tip{background:#eef6f1;border-radius:10px;padding:12px 14px;color:#355f50;font-size:14px}
label{display:block;font-weight:700;font-size:14px;margin:20px 0 8px}input{display:block;width:100%;font-size:14px;overflow-wrap:anywhere}
button{border:0;border-radius:10px;background:#16664d;color:#fff;font:inherit;font-weight:700;padding:12px 18px;margin-top:20px}
button:disabled{opacity:.55}progress{display:none;width:100%;height:12px;margin-top:18px;accent-color:#16664d}
#result{min-height:24px;margin:12px 0 0;font-size:14px;color:#355f50;overflow-wrap:anywhere}#result.error{color:#a32e1b}#result.success{color:#14633f}
</style>
</head>
<body><main>
<a class="back" href="/">← 返回状态页</a><h1>无线升级</h1>
<p class="description">选择固件文件，通过当前局域网更新设备。</p>
<section class="panel">
  <p class="tip">只接受 <strong>firmware.ino.bin</strong>，请勿选择 merged.bin。升级后设备会重启，约 30 秒恢复；家庭配对信息会保留。</p>
  <form id="form"><label for="file">固件文件</label><input id="file" type="file" accept=".bin,application/octet-stream" required>
    <button id="submit" type="submit">开始升级</button>
  </form>
  <progress id="progress" max="100" value="0" aria-label="上传进度"></progress>
  <p id="result" role="status" aria-live="polite"></p>
  <a id="retry" href="/" hidden>手动重试返回状态页</a>
</section>
</main>
<script>
'use strict';
const form=document.getElementById('form'),fileInput=document.getElementById('file'),button=document.getElementById('submit'),progress=document.getElementById('progress'),result=document.getElementById('result'),retry=document.getElementById('retry');
const token='%UPDATE_TOKEN%';let busy=false;
function message(value,kind){result.textContent=value;result.className=kind||'';}
function failed(value){busy=false;button.disabled=false;fileInput.disabled=false;message(value,'error');}
form.addEventListener('submit',event=>{
  event.preventDefault();if(busy)return;const file=fileInput.files[0];
  if(!file||file.name!=='firmware.ino.bin'){message('请选择 firmware.ino.bin，不能使用 merged.bin。','error');return;}
  if(file.size===0){message('文件为空，请重新选择。','error');return;}
  busy=true;button.disabled=true;fileInput.disabled=true;retry.hidden=true;progress.style.display='block';progress.value=0;message('准备上传…');
  const xhr=new XMLHttpRequest();xhr.open('POST','/update',true);xhr.timeout=600000;xhr.setRequestHeader('Content-Type','application/octet-stream');xhr.setRequestHeader('X-Update-Token',token);xhr.setRequestHeader('X-Firmware-Size',String(file.size));xhr.setRequestHeader('X-Firmware-Name',file.name);
  xhr.upload.onprogress=event=>{if(event.lengthComputable){const percent=Math.min(100,Math.floor(event.loaded*100/event.total));progress.value=percent;message('上传中：'+percent+'%');}else{message('上传中：'+Math.floor(event.loaded/1024)+' KiB');}};
  xhr.upload.onload=()=>message('上传完成，正在校验固件…');
  xhr.onload=()=>{
    let reply=null;try{reply=JSON.parse(xhr.responseText);}catch(error){}
    if(xhr.status>=200&&xhr.status<300&&reply&&reply.ok===true){
      progress.value=100;message((typeof reply.message==='string'&&reply.message?reply.message+'。':'')+'设备正在重启，约 30 秒后返回状态页。配对信息会保留。','success');
      retry.hidden=false;setTimeout(()=>{window.location.href='/';},30000);
    }else{
      const detail=reply&&typeof reply.message==='string'&&reply.message?reply.message:'升级失败（HTTP '+xhr.status+'）。';failed(detail);
    }
  };
  xhr.onerror=()=>failed('连接中断，升级未确认成功。请检查设备后重试。');
  xhr.ontimeout=()=>failed('上传超时，请检查连接后重试。');
  xhr.onabort=()=>failed('上传已中断，请重试。');
  xhr.send(file);
});
</script>
</body></html>)HTML";

}  // namespace pages
}  // namespace network

'use strict';
const $ = id => document.getElementById(id);
const names = ['SW1', 'SW2', 'SW3', 'SW4', 'Nhấn núm', 'Xoay trái', 'Xoay phải'];
const pins = ['P0.22', 'P0.24', 'P1.00', 'P0.11', 'P1.15', 'P1.11', 'P1.13'];
const modifiers = {Không:0, Ctrl:1, Shift:2, Alt:4, Win:8, 'Ctrl+Shift':3, 'Ctrl+Alt':5};
const codes = {Enter:40, Esc:41, Tab:43, Space:44, '→':79, '←':80, '↓':81, '↑':82};
for (let i=0; i<26; i++) codes[String.fromCharCode(65+i)] = 4+i;
for (let i=1; i<=12; i++) codes['F'+i] = 57+i;

let token, busy=false, paused=false, ready=false, mapping=[], phase=0, ticks=0, turns=0;
let remote=0, linked=false, sending=Promise.resolve();
const keys=[], held=new Map(), tests=new Map();
const running = () => ready && !paused;
function log(tag, message) {
  const row=document.createElement('div');
  const time=document.createElement('time'), label=document.createElement('b');
  time.textContent=new Date().toLocaleTimeString('vi-VN',{hour12:false});
  label.textContent=tag;
  if (tag==='USB') label.className='usb-log';
  if (tag==='Lỗi') label.className='err';
  row.append(time,label,message);
  const list=$('events');
  if (list.childElementCount>=300) list.firstChild.remove();
  list.append(row);
  list.scrollTop=list.scrollHeight;
}

function controls() {
  $('status').textContent=!ready?'Chưa kết nối':paused?'Tạm dừng':'Đang chạy';
  $('status').classList.toggle('wait',!running());
  $('pause').textContent=paused?'▶  Tiếp tục':'Ⅱ  Tạm dừng';
  $('pause').disabled=$('reset').disabled=busy || !ready;
  document.querySelectorAll('aside section button,aside input,aside select').forEach(el=>{
    el.disabled=busy || !running();
  });
  document.querySelectorAll('.board button').forEach(b=>b.disabled=!running());
}
async function run(fn) {
  if (busy) return;
  busy=true;
  controls();
  try { await fn(); }
  catch (error) {
    log('Lỗi',error.message);
  } finally {
    busy=false;
    $('progress').hidden=true;
    controls();
  }
}
async function request(path, body) {
  const response=await fetch('/'+path,{method:'POST',headers:{'X-Board':token||''},body});
  if (!response.ok) throw Error('Phiên mô phỏng không khả dụng. Hãy tải lại trang.');
  return new Uint8Array(await response.arrayBuffer());
}
// Keys and the knob as main.c reports them, for a client on the link. One
// after another, so a press never overtakes its release.
function input(id, value) {
  sending=sending.then(()=>request('input',Uint8Array.of(id,value))).catch(()=>{});
}
// The server answers when the link's client connects, draws or lights LEDs.
async function watch() {
  let seen=new Uint8Array(), revision;
  for (;;) {
    try {
      if (!token) throw Error('no board yet');
      seen=await request('watch',seen);
    } catch (error) {
      await new Promise(resolve=>setTimeout(resolve,500));
      continue;
    }
    const now=new DataView(seen.buffer).getUint32(0,true);
    if (!!seen[4]!==linked) {
      linked=!!seen[4];
      log('BLE',linked?'App ngoài đã nối':'App ngoài đã ngắt');
    }
    remote=seen[5];
    gpio();
    if (revision!==undefined && now!==revision) {
      await info();
      await renderScreen();
    }
    revision=now;
  }
}

// Loop back the companion app's packets through pad_apply() on the host.
const link=new Pad(()=>{},()=>{});
link.rx={async writeValueWithResponse(bytes) {
  try {
    const [status]=await request('packet',bytes);
    link.receive(new DataView(Uint8Array.of(1,128,bytes[2],status).buffer));
  } catch (error) {
    link.pending.reject(error);
  }
}};
async function info() {
  const data=await request('info');
  $('armed').checked=!!data[0];
  $('hid').textContent=data[0]?'Macro bật · USB ảo':'Macro tắt';
  $('hid').classList.toggle('active',!!data[0]);
  $('light').checked=!!data[1];
  $('screen').style.opacity=data[1]?1:0;
  let i=2;
  mapping=names.map(()=>Array.from({length:data[i++]},()=>[data[i++],data[i++]]));
}
async function renderScreen() {
  const bytes=await request('screen');
  const ctx=$('screen').getContext('2d'), image=ctx.createImageData(160,80);
  for (let i=0; i<bytes.length; i+=2) {
    const value=(bytes[i]<<8)|bytes[i+1], p=i*2;
    image.data[p]=(value>>11)*255/31;
    image.data[p+1]=((value>>5)&63)*255/63;
    image.data[p+2]=(value&31)*255/31;
    image.data[p+3]=255;
  }
  ctx.putImageData(image,0,0);
}
async function reset() {
  releaseAll();
  if (token) await request('reset');
  else token=new TextDecoder().decode(await request('new'));
  phase=ticks=turns=0;
  $('knob').firstChild.style.rotate='0deg';
  gpio();
  await info();
  await renderScreen();
  edit();
  ready=true;
  paused=false;
  log('SYS','ThanhPad · Lõi C sẵn sàng · Macro tắt');
  log('TFT','ST7735S · 160 × 80 · hello');
}
$('reset').onclick=()=>run(reset);
$('pause').onclick=()=>{
  releaseAll();
  paused=!paused;
  controls();
  log('SYS',paused?'Tạm dừng':'Tiếp tục');
};
$('clear').onclick=()=>$('events').replaceChildren();
for (const tab of document.querySelectorAll('nav button')) tab.onclick=()=>{
  for (const b of tab.parentNode.children) {
    b.classList.toggle('selected',b===tab);
    $(b.dataset.tab).hidden=b!==tab;
  }
};

function gpio() {
  let mask=0;
  for (const id of tests.values()) mask|=1<<id;
  for (const id of held.values()) if (id<4) mask|=1<<id;
  mask|=remote;
  keys.forEach((key,id)=>key.classList.toggle('down',Array.from(held.values()).includes(id)));
  for (let i=0; i<8; i++) {
    $('led'+i).classList.toggle('on',!!(mask&(1<<i)));
    $('test'+i).classList.toggle('down',!!(mask&(1<<i)));
  }
  pins.forEach((pin,i)=>{
    const low=i<5?keys[i].classList.contains('down'):phase&(i===5?2:1);
    $('level'+i).textContent=low?'0 · LOW':'1 · HIGH';
    $('level'+i).classList.toggle('low',!!low);
  });
  $('edges').textContent='A · '+ticks+' cạnh   /   B · '+ticks+' cạnh';
  $('mask').textContent='Q7 … Q0    '+mask.toString(2).padStart(8,'0');
}
const lookup=(options,value)=>Object.keys(options).find(name=>options[name]===value);
function macro(id) {
  if (!$('armed').checked) return;
  const steps=mapping[id].map(([m,k])=>(m?lookup(modifiers,m)+'+':'')+lookup(codes,k));
  log('USB',names[id]+' → '+steps.join(' → '));
}
function press(source,id) {
  if (!running() || held.has(source)) return;
  const first=!Array.from(held.values()).includes(id);
  held.set(source,id);
  gpio();
  if (first) {
    log('GPIO',names[id]+' · nhấn · '+pins[id]+' ↓');
    input(id,1);
    macro(id);
  }
}
function release(source) {
  const id=held.get(source);
  if (!held.delete(source)) return;
  gpio();
  if (!Array.from(held.values()).includes(id)) {
    log('GPIO',names[id]+' · nhả · '+pins[id]+' ↑');
    input(id,0);
  }
}
function releaseAll() {
  tests.clear();
  for (const source of held.keys()) release(source);
  gpio();
}
function turn(direction) {
  if (!running()) return;
  // Two valid quadrature edges per event, as in main.c. GPIOs are active low.
  const sequence=[0,1,3,2];
  const start=sequence.indexOf(phase);
  const trace=[phase];
  for (let i=1; i<=2; i++) {
    phase=sequence[(start+direction*i+4)%4];
    trace.push(phase);
  }
  ticks++;
  turns+=direction;
  $('knob').firstChild.style.rotate=turns*15+'deg';
  gpio();
  const id=direction<0?5:6;
  log('EC11',names[id]+' · A/B '+trace.map(p=>(p^3).toString(2).padStart(2,'0')).join(' → '));
  input(id,1);
  macro(id);
}
function bindHold(button,id,led=false) {
  button.oncontextmenu=e=>e.preventDefault();
  button.onpointerdown=e=>{
    if (e.button!==0 || !running()) return;
    button.setPointerCapture(e.pointerId);
    if (led) { tests.set(e.pointerId,id); gpio(); }
    else press(e.pointerId,id);
  };
  button.onpointerup=button.onpointercancel=button.onlostpointercapture=e=>{
    if (led) { tests.delete(e.pointerId); gpio(); }
    else release(e.pointerId);
  };
  button.onclick=e=>{
    if (e.detail || !running()) return;
    if (led) { tests.set(button,id); gpio(); setTimeout(()=>{tests.delete(button);gpio()},250); }
    else { press(button,id); setTimeout(()=>release(button),120); }
  };
}
for (let i=0; i<4; i++) {
  const box=document.createElement('div');
  box.className='switch';
  box.innerHTML='<i class="led amber" id="led'+(4+i)+'"></i><button class="key" id="sw'+(i+1)+'">'+names[i]+'<i class="led" id="led'+i+'"></i></button>';
  $('keys').append(box);
  keys.push(box.lastChild);
}
keys.push($('knob'));
keys.forEach((key,id)=>bindHold(key,id));
for (let i=0; i<8; i++) {
  const b=document.createElement('button');
  b.textContent='D'+(i<4?11+i:17+i);
  b.id='test'+i;
  bindHold(b,i,true);
  $('leds').append(b);
}
pins.forEach((pin,i)=>{
  const row=document.createElement('div');
  row.innerHTML=(i<5?names[i]:i===5?'A':'B')+' · '+pin+'<b id="level'+i+'"></b>';
  $('levels').append(row);
});
$('left').onclick=()=>turn(-1);
$('right').onclick=()=>turn(1);
$('knob').addEventListener('wheel',e=>{
  e.preventDefault();
  if (e.deltaY) turn(e.deltaY<0?1:-1);
},{passive:false});
window.addEventListener('blur',releaseAll);
document.addEventListener('visibilitychange',()=>{if (document.hidden) releaseAll()});
window.addEventListener('keydown',e=>{
  if (e.ctrlKey || e.altKey || e.metaKey || e.target.matches('input,select,textarea')) return;
  const id=['Digit1','Digit2','Digit3','Digit4','Space'].indexOf(e.code);
  if (id>=0) {
    e.preventDefault();
    if (!e.repeat) press(e.code,id);
  } else if (['ArrowLeft','ArrowRight'].includes(e.code)) {
    e.preventDefault();
    turn(e.code==='ArrowLeft'?-1:1);
  }
});
window.addEventListener('keyup',e=>release(e.code));

// Use the app's RGB565 frame protocol for images and non-ASCII text.
function color(id) {
  const n=parseInt($(id).value.slice(1),16);
  const value=(n>>8&0xf800)|(n>>5&0x7e0)|(n>>3&31);
  return [value&255,value>>8];
}
async function frame(photo,text) {
  const canvas=document.createElement('canvas');
  canvas.width=160; canvas.height=80;
  const ctx=canvas.getContext('2d');
  ctx.fillStyle=$('bg').value;
  ctx.fillRect(0,0,160,80);
  if (photo) {
    const bitmap=await createImageBitmap(photo);
    const scale=Math.min(160/bitmap.width,80/bitmap.height);
    const w=bitmap.width*scale,h=bitmap.height*scale;
    ctx.drawImage(bitmap,(160-w)/2,(80-h)/2,w,h);
    bitmap.close();
  } else {
    ctx.fillStyle=$('fg').value;
    ctx.textAlign='center'; ctx.textBaseline='middle';
    ctx.font=(text.length<=10?24:13)+'px monospace';
    const lines=text.length>20?[text.slice(0,20),text.slice(20)]:[text];
    lines.forEach((line,i)=>ctx.fillText(line,80,40+16*i-8*(lines.length-1),158));
  }
  const data=ctx.getImageData(0,0,160,80).data,out=new Uint8Array(25600);
  for (let i=0; i<data.length; i+=4) {
    const value=(data[i]>>3<<11)|(data[i+1]>>2<<5)|(data[i+2]>>3);
    out[i/2]=value>>8; out[i/2+1]=value&255;
  }
  $('progress').hidden=false;
  $('progress').value=0;
  await link.transfer(out,false,v=>$('progress').value=v);
  await renderScreen();
  log('TFT','RGB565 · 25 600 byte · CRC32 '+crc32(out).toString(16).padStart(8,'0'));
}
$('message').onsubmit=e=>{
  e.preventDefault();
  run(async()=>{
    const text=$('text').value;
    if (!/^[ -~]{1,13}$/.test(text)) return frame(null,text);
    await link.send(1,[...color('fg'),...color('bg'),...new TextEncoder().encode(text)]);
    await renderScreen();
    log('TFT',text);
  });
};
$('upload').onclick=()=>run(()=>{
  const photo=$('photo').files[0];
  if (!photo) throw Error('Chọn ảnh trước khi gửi');
  return frame(photo);
});
$('fill').onclick=()=>run(async()=>{
  await link.send(2,color('bg'));
  await renderScreen();
  log('TFT','Tô nền '+$('bg').value);
});
for (const [id,op,title] of [['light',6,'Đèn nền'],['armed',8,'Macro USB ảo']]) {
  $(id).onchange=()=>run(async()=>{
    const value=$(id).checked;
    $(id).checked=!value;
    await link.send(op,[+value]);
    await info();
    log('SYS',title+(value?' bật':' tắt'));
  });
}
names.forEach((name,i)=>$('slot').add(new Option(name,i)));
function addStep(m=0,k=4) {
  if ($('steps').children.length>=8) return;
  const row=document.createElement('div');
  row.className='row';
  for (const [options,selected] of [[modifiers,m],[codes,k]]) {
    const select=document.createElement('select');
    for (const [name,value] of Object.entries(options)) select.add(new Option(name,value,false,value===selected));
    row.append(select);
  }
  const del=document.createElement('button');
  del.textContent='−';
  del.onclick=()=>{if ($('steps').childElementCount>1) row.remove()};
  row.append(del);
  $('steps').append(row);
}
function edit() {
  $('steps').replaceChildren();
  for (const step of mapping[$('slot').value]) addStep(...step);
}
$('slot').onchange=edit;
$('add').onclick=()=>addStep();
$('save').onclick=()=>run(async()=>{
  const id=+$('slot').value;
  const steps=Array.from($('steps').children,r=>[+r.children[0].value,+r.children[1].value]);
  for (const [i,[m,k]] of steps.entries()) await link.send(7,[id,i,steps.length,m,k,5,5]);
  await info();
  log('SYS','Đã lưu '+names[id]+' · '+steps.length+' bước');
});
run(reset);
watch();

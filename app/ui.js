const $=id=>document.getElementById(id), ctx=$('screen').getContext('2d');
const names=['SW1','SW2','SW3','SW4','Nhấn núm','↶ Trái','↷ Phải'];
const shortcuts={'Không':0,Ctrl:1,Shift:2,Alt:4,Win:8,'Ctrl+Shift':3,'Ctrl+Alt':5};
const keys={Enter:40,Esc:41,Tab:43,Space:44,'→':79,'←':80,'↓':81,'↑':82};
for(let i=0;i<26;i++)keys[String.fromCharCode(65+i)]=4+i;
for(let i=1;i<=12;i++)keys['F'+i]=57+i;
const defaults=()=>names.map((_,i)=>[[0,62+i]]);
let map=defaults(), armed=false, light=true, pad=null, busy=false;
function status(s){$('status').textContent=s}
function log(s){$('events').textContent=(new Date().toLocaleTimeString()+'  '+s+'\n'+$('events').textContent).slice(0,3000)}
function input(t,id,v){
  if(t===132){
    $('channels').textContent='A '+(id>>1)+' · '+v[0]+' cạnh | B '+(id&1)+' · '+v[1]+' cạnh | Bỏ pha '+v[2];
    return;
  }
  if(t===131){
    armed=!!v[1];light=!!v[2];
    $('screen').style.opacity=light?1:0.1;
    $('light').textContent=light?'Tắt đèn nền':'Bật đèn nền';
    log('v'+id+(v[0]?' · ổn định':' · chạy thử')+(armed?' · USB bật':' · USB tắt'));
    return;
  }
  const button=$('b'+id);
  if(!button)return;
  button.classList.toggle('on',!!v);
  if(t===130)setTimeout(()=>button.classList.remove('on'),160);
  log(names[id]+(t===129?(v?' · nhấn':' · nhả'):''));
  if(!pad && armed && v)log('USB thử · '+map[id].map(([m,k])=>[m?nameOf(shortcuts,m):'',nameOf(keys,k)].filter(Boolean).join('+')).join(' → '));
}
function nameOf(obj,v){return Object.keys(obj).find(key=>obj[key]===v)}
const touches=new Map(), ledButtons=[];
let ledTimer, ledSending=false, ledMask=0;
async function sendLeds(){
  if(!pad || busy || ledSending)return;
  const link=pad, sent=ledMask;
  ledSending=true;
  let ok=false;
  try{await link.send(12,[sent]);ok=true}
  catch(e){
    if(link===pad){resetLeds(false);status('Không gửi được LED · '+e.message)}
  }finally{
    ledSending=false;
    if(ok && link===pad && sent!==ledMask)sendLeds();
  }
}
function updateLeds(send=true){
  ledMask=0;
  for(const id of touches.values())ledMask|=1<<id;
  ledButtons.forEach((b,i)=>b.classList.toggle('held',!!(ledMask&(1<<i))));
  clearInterval(ledTimer);
  ledTimer=ledMask && pad?setInterval(sendLeds,300):undefined;
  if(send)sendLeds();
}
function resetLeds(send=true){
  if(!touches.size && send)return;
  touches.clear();updateLeds(send);
}
window.addEventListener('blur',()=>resetLeds());
document.addEventListener('visibilitychange',()=>{if(document.hidden)resetLeds()});
for(const [id,name] of names.entries()){
  const b=document.createElement('button');
  b.id='b'+id;b.textContent=name;
  $(id<4?'buttons':'dial').append(b);
  $('slot').add(new Option(name,id));
  if(id<4)bindLed(b,id);
  b.onclick=()=>{if(!pad){input(id<5?129:130,id,id===5?255:1);if(id<5)setTimeout(()=>input(129,id,0),110)}};
}
function bindLed(b,id){
  ledButtons[id]=b;
  b.oncontextmenu=e=>e.preventDefault();
  b.onpointerdown=e=>{
    if((!pad && id<4) || busy || e.button!==0)return;
    b.setPointerCapture(e.pointerId);
    touches.set(e.pointerId,id);updateLeds();
  };
  b.onpointerup=b.onpointercancel=b.onlostpointercapture=e=>{
    if(touches.delete(e.pointerId))updateLeds();
  };
}
for(let i=0;i<4;i++){
  const b=document.createElement('button');
  b.textContent='D'+(21+i);
  $('amber').append(b);
  bindLed(b,4+i);
}
function edit(){
  $('steps').replaceChildren();
  for(const step of map[$('slot').value])addStep(...step);
}
function addStep(m=0,k=4){
  if($('steps').children.length>=8)return;
  const row=document.createElement('div');row.className='row';
  for(const [obj,value] of [[shortcuts,m],[keys,k]]){
    const sel=document.createElement('select');
    for(const [name,n] of Object.entries(obj))sel.add(new Option(name,n,false,n===value));
    row.append(sel);
  }
  const del=document.createElement('button');del.textContent='−';
  del.onclick=()=>{if($('steps').children.length>1)row.remove()};
  row.append(del);$('steps').append(row);
}
$('slot').onchange=edit;$('plus').onclick=()=>addStep();edit();
function local(){
  resetLeds(false);
  const previous=pad;pad=null;previous?.close();
  $('mode').textContent='THANHPAD / SIM';$('connect').textContent='Kết nối BLE';
  for(let i=0;i<7;i++)$('b'+i).disabled=false;
  map=defaults();edit();armed=false;light=true;
  $('screen').style.opacity=1;$('light').textContent='Tắt đèn nền';
  status('Đang mô phỏng · Các phím chỉ ghi vào nhật ký');
}
async function run(fn){
  if(busy || ledSending || touches.size)return;
  busy=true;
  document.querySelectorAll('button').forEach(b=>b.disabled=true);
  try{await fn()}catch(e){status(e.message);log(e.message)}
  finally{
    busy=false;
    document.querySelectorAll('button').forEach(b=>b.disabled=false);
    for(let i=0;i<7;i++)$('b'+i).disabled=!!pad && i>=4;
  }
}
$('sim').onclick=local;
$('connect').onclick=()=>run(async()=>{
  if(pad){local();return}
  status('Chọn ThanhPad và nhập mã sáu số trên màn hình bo');
  const link=new Pad(input,()=>{if(pad===link){local();status('Đã ngắt BLE · Đang mô phỏng')}});
  pad=link;
  try{await link.connect()}catch(e){local();throw e}
  $('mode').textContent='THANHPAD / BLE · XEM TRƯỚC';$('connect').textContent='Ngắt BLE';
  map=defaults();edit();status('Đã kết nối · Giữ D21–D24 hoặc SW1–SW4 để thử LED');
});
function rgb(hex){const n=parseInt(hex.slice(1),16);return (n>>8&0xf800)|(n>>5&0x7e0)|(n>>3&31)}
function color(id){const c=rgb($(id).value);return [c&255,c>>8]}
function paint(text){
  ctx.fillStyle=$('bg').value;ctx.fillRect(0,0,160,80);
  ctx.fillStyle=$('fg').value;ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.font=(text.length<=10?24:13)+'px monospace';
  const lines=text.length>20?[text.slice(0,20),text.slice(20)]:[text];
  lines.forEach((line,i)=>ctx.fillText(line,80,40+16*i-8*(lines.length-1),158));
}
function pixels(){
  const data=ctx.getImageData(0,0,160,80).data,out=new Uint8Array(25600);
  for(let i=0;i<data.length;i+=4){
    const n=(data[i]>>3<<11)|(data[i+1]>>2<<5)|(data[i+2]>>3);
    out[i/2]=n>>8;out[i/2+1]=n&255;
  }
  return out;
}
async function transfer(data,fw=false){
  $('progress').value=0;
  if(pad)await pad.transfer(data,fw,v=>{$('progress').value=v;status('Đang gửi '+Math.floor(v*100)+'%')});
  else if(fw)throw Error('Cần kết nối bo thật');
  else log('RGB565 · '+data.length+' byte · CRC '+crc32(data).toString(16));
  $('progress').value=1;status(fw?'Đã gửi · Kết nối lại để kiểm tra bản chạy thử':pad?'Bo đã nhận ảnh':'Đã vẽ trong mô phỏng');
}
$('send').onclick=()=>run(async()=>{
  const t=$('text').value;
  if(!t)throw Error('Hãy nhập chữ');
  paint(t);
  if(!/^[ -~]{1,13}$/.test(t))return transfer(pixels());
  await pad?.send(1,[...color('fg'),...color('bg'),...new TextEncoder().encode(t)]);
  log('Chữ · '+t);
});
$('fill').onclick=()=>run(async()=>{await pad?.send(2,color('bg'));paint('')});
$('light').onclick=()=>run(async()=>{
  await pad?.send(6,[+!light]);light=!light;
  $('screen').style.opacity=light?1:0.1;$('light').textContent=light?'Tắt đèn nền':'Bật đèn nền';
});
$('upload').onclick=()=>run(async()=>{
  const file=$('photo').files[0];if(!file)throw Error('Chọn ảnh trước');
  const image=await createImageBitmap(file);
  const s=Math.min(160/image.width,80/image.height),w=image.width*s,h=image.height*s;
  paint('');ctx.drawImage(image,(160-w)/2,(80-h)/2,w,h);image.close();
  await transfer(pixels());
});
$('save').onclick=()=>run(async()=>{
  const slot=+$('slot').value, steps=Array.from($('steps').children,r=>[+r.children[0].value,+r.children[1].value]);
  for(const [i,[m,k]] of steps.entries())await pad?.send(7,[slot,i,steps.length,m,k,5,5]);
  map[slot]=steps;log('Đã lưu '+names[slot]+(pad?' trên bo':' trong mô phỏng'));
});
for(const [id,value] of [['arm',1],['off',0]])$(id).onclick=()=>run(async()=>{
  await pad?.send(8,[value]);armed=!!value;log('Macro USB '+(value?'đã bật':'đã tắt'));
});
$('update').onclick=()=>run(async()=>{
  const f=$('fw').files[0];
  if(!pad||!f||f.size<512||f.size>0x57000)throw Error('Cần kết nối và chọn file .signed.bin');
  const data=new Uint8Array(await f.arrayBuffer());
  if(new DataView(data.buffer).getUint32(0,true)!==0x96f3b83d)throw Error('Sai định dạng MCUboot');
  await transfer(data,true);
});
$('confirm').onclick=()=>run(async()=>{
  if(!pad)throw Error('Cần kết nối bo');
  await pad.send(51);status('Đã xác nhận bản đang chạy');
});
paint('hello');
if(window.AndroidPad?.hasPairedPad?.())$('connect').click();

$('probe').onclick=()=>run(async()=>{
  if(!pad)throw Error('Cần kết nối ThanhPad');
  await pad.send(11);
});

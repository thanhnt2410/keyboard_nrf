// Runs inside a fresh simulator tab with its own board.
(async()=>{
  const check=(ok,what)=>{if (!ok) throw Error(what)};
  const wait=ms=>new Promise(resolve=>setTimeout(resolve,ms));
  async function idle() {
    for (let i=0; busy && i<500; i++) await wait(10);
    check(ready && !busy,'board timeout');
    check(!document.querySelector('.err'),$('events').innerText);
  }
  const click=async id=>{ $(id).click(); await idle() };
  const key=(code,down)=>document.body.dispatchEvent(new KeyboardEvent(down?'keydown':'keyup',{code,bubbles:true}));
  const pixel=()=>$('screen').getContext('2d').getImageData(0,0,1,1).data.join();
  await idle();
  const initial=$('screen').toDataURL();
  await click('armed');
  key('Digit1',true); key('Digit3',true);
  check($('mask').textContent.endsWith('00000101'),'switch LEDs');
  check($('level0').textContent.includes('LOW'),'active low');
  check($('events').textContent.includes('F5') && $('events').textContent.includes('F7'),'HID');
  window.dispatchEvent(new Event('blur'));
  check($('mask').textContent.endsWith('00000000'),'release on blur');
  await click('test7');
  check($('led7').classList.contains('on'),'D24');
  await click('left');
  check($('events').textContent.includes('F10') && $('level5').textContent.includes('LOW'),'left');
  $('knob').dispatchEvent(new WheelEvent('wheel',{deltaY:-1}));
  check($('events').textContent.includes('F11') && $('level6').textContent.includes('HIGH'),'right');
  key('Space',true); key('Space',false);
  check($('events').textContent.includes('F9'),'push');
  await click('pause');
  key('Digit2',true);
  check(!$('sw2').classList.contains('down') && $('send').disabled,'paused');
  await click('pause');
  await click('add');
  $('steps').lastChild.firstChild.value='1';
  await click('save');
  await click('sw1');
  check($('events').textContent.includes('F5 → Ctrl+A'),'macro edit');
  $('bg').value='#ff0000';
  await click('fill');
  check(pixel()==='255,0,0,255','fill');
  $('text').value='ThanhPad';
  await click('send');
  check($('screen').toDataURL()!==initial && pixel()==='255,0,0,255','text');
  $('text').value='Bàn phím';
  await click('send');
  check($('events').textContent.includes('CRC32'),'frame');
  const image=document.createElement('canvas');
  image.width=20; image.height=10;
  const ctx=image.getContext('2d');
  ctx.fillStyle='#00ff00'; ctx.fillRect(0,0,20,10);
  const dt=new DataTransfer();
  dt.items.add(new File([await new Promise(resolve=>image.toBlob(resolve))],'test.png',{type:'image/png'}));
  $('photo').files=dt.files;
  await click('upload');
  check(pixel()==='0,255,0,255','image');
  await click('light');
  check($('screen').style.opacity==='0','light');
  await click('reset');
  check($('screen').toDataURL()===initial && !$('armed').checked && mapping[0].length===2,'reset');
  check((await request('packet',Uint8Array.of(1,1,0)))[0]===1,'bad packet');
  // A client outside the page, on the link: it hears the keys and the knob,
  // and the page shows what it draws and lights.
  const link=async(path,id,body)=>new Uint8Array(await (await fetch('/link/'+path,
    {method:'POST',headers:id?{'X-Link':id,'X-Wait':'300'}:{},body})).arrayBuffer());
  const until=async(test,what)=>{
    for (let i=0; i<300 && !await test(); i++) await wait(10);
    check(await test(),what);
  };
  const id=new TextDecoder().decode(await link('connect'));
  await until(()=>$('events').textContent.includes('App ngoài đã nối'),'link shown');
  key('Digit2',true); key('Digit2',false);
  await click('right');
  let heard=[];
  await until(async()=>(heard=heard.concat(...await link('notify',id))).length>=15,'events heard '+heard);
  check(heard.join()==='4,1,129,1,1,4,1,129,1,0,4,1,130,6,1','events '+heard);
  await link('write',id,Uint8Array.of(1,2,0,0x1f,0));
  await until(()=>pixel()==='0,0,255,255','client fill shown');
  await link('write',id,Uint8Array.of(1,12,1,0b10));
  await until(()=>$('led1').classList.contains('on'),'client LED shown');
  await until(()=>!$('led1').classList.contains('on'),'client LED expires');
  await link('disconnect',id);
  await until(()=>$('events').textContent.includes('App ngoài đã ngắt'),'unlink shown');
  return 'PASS';
})()

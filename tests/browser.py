from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
from chrome import chrome
root=Path(__file__).resolve().parents[1]
html=(root/'app/index.html').read_text()
for src in ['pad','ui']:
    html=html.replace(f'<script src="{src}.js"></script>', '<script>'+(root/f'app/{src}.js').read_text()+'</script>')
test="""<script>
(async()=>{
 if(crc32(new TextEncoder().encode('123456789'))!==0xcbf43926)throw Error('crc');
 $('arm').click(); await Promise.resolve();await Promise.resolve();
 $('b0').click(); if(!$('events').textContent.includes('F5'))throw Error('macro');
 let sent=0;
 window.AndroidPad={
   connect(){padEvent('mtu','247');padEvent('ready','')},
   write(b){
     const p=Uint8Array.from(atob(b),c=>c.charCodeAt(0));
     if(p[1]===4){
       if(new DataView(p.buffer).getUint32(3,true)!==sent)throw Error('offset');
       sent+=p.length-7;
     }
     padEvent('written','');
     padEvent('data',btoa(String.fromCharCode(1,128,p[2],0)));
   }
 };
 const mock=new Pad(input,()=>{});
 await mock.connect();
 await mock.transfer(pixels(),false,()=>{});
 if(sent!==25600)throw Error('length');
 padEvent('data',btoa(String.fromCharCode(1,129,3,1)));
 if(!$('events').textContent.includes('SW4'))throw Error('event');
 const masks=[];
 pad={send:async(op,[mask])=>{if(op!==12)throw Error('LED opcode');masks.push(mask)}};
 const press=i=>{const b=ledButtons[i];b.setPointerCapture=()=>{};b.onpointerdown({button:0,pointerId:i})};
 const release=i=>ledButtons[i].onpointerup({pointerId:i});
 for(let i=0;i<8;i++){press(i);release(i);await Promise.resolve();await Promise.resolve()}
 press(1);await Promise.resolve();press(3);await Promise.resolve();
 $('b1').onpointercancel({pointerId:1});await Promise.resolve();resetLeds();
 if(masks.join()!=='1,0,2,0,4,0,8,0,16,0,32,0,64,0,128,0,2,10,8,0')throw Error('LED '+masks);
 document.title='PASSED';
})().catch(e=>document.title=String(e));
</script>"""
with TemporaryDirectory() as tmp:
    page=Path(tmp)/'test.html'
    page.write_text(html+test)
    result=subprocess.run([chrome(),'--headless','--disable-gpu','--disable-background-networking','--user-data-dir='+tmp+'/chrome','--dump-dom',page.as_uri()],capture_output=True,text=True,timeout=20)
    assert '<title>PASSED</title>' in result.stdout,(result.stdout[:300],result.stderr[-400:])
    print('Simulator, Android bridge mock, BLE event and frame passed')

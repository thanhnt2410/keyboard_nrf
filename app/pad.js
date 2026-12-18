// One outstanding command per connection. Notifications carry ACKs and physical input.
const uuid = n => 'baf0000'+n+'-cade-4f01-9000-112233445566';
const u32 = n => [n&255,n>>>8&255,n>>>16&255,n>>>24];
function crc32(bytes) {
  let c=-1;
  for(const value of bytes){
    c^=value;
    for(let j=0;j<8;j++) c=(c>>>1)^((c&1)?0xedb88320:0);
  }
  return (~c)>>>0;
}
class Pad {
  constructor(event,closed){this.event=event;this.closed=closed;this.seq=0}
  async connect(){
    if(window.AndroidPad)return this.nativeConnect();
    if(!navigator.bluetooth) throw Error('Cần Chrome Android qua HTTPS hoặc localhost');
    const dev=this.device=await navigator.bluetooth.requestDevice({filters:[{services:[uuid(0)]}]});
    dev.addEventListener('gattserverdisconnected',()=>{this.pending?.reject(Error('Mất kết nối'));this.closed()});
    const server=await dev.gatt.connect();
    const service=await server.getPrimaryService(uuid(0));
    this.rx=await service.getCharacteristic(uuid(1));
    const tx=await service.getCharacteristic(uuid(2));
    tx.addEventListener('characteristicvaluechanged',e=>this.receive(e.target.value));
    await tx.startNotifications();
    await this.send(9);
  }
  receive(d){
      if(d.byteLength===9 && d.getUint8(0)===1 && d.getUint8(1)===132){
        this.event(132,d.getUint8(2),[3,5,7].map(i=>d.getUint16(i,true)));
        return;
      }
      if(d.byteLength>=5 && d.getUint8(0)===1 && d.getUint8(1)===131){
        const version=new TextDecoder().decode(new Uint8Array(d.buffer,d.byteOffset+5,d.byteLength-5));
        this.event(131,version,[d.getUint8(2),d.getUint8(3),d.getUint8(4)]);
        return;
      }
      if(d.byteLength!==4||d.getUint8(0)!==1)return;
      const type=d.getUint8(1), id=d.getUint8(2), v=d.getUint8(3);
      if(type===128 && this.pending?.id===id){
        if(v)this.pending.reject(Error('Bo từ chối lệnh, mã '+v));
        else this.pending.resolve();
      }else if(type===129||type===130)this.event(type,id,v);
  }
  async nativeConnect(){
    this.chunk=13;
    this.rx={writeValueWithResponse:bytes=>new Promise((resolve,reject)=>{
      this.wrote=resolve;
      this.writeError=reject;
      AndroidPad.write(btoa(String.fromCharCode(...bytes)));
    })};
    await new Promise((resolve,reject)=>{
      window.padEvent=(type,v)=>{
        if(type==='ready')resolve();
        if(type==='mtu')this.chunk=Math.min(232,Math.max(13,Number(v)-10));
        if(type==='written')this.wrote?.();
        if(type==='data')this.receive(new DataView(Uint8Array.from(atob(v),c=>c.charCodeAt(0)).buffer));
        if(type==='error'){
          const err=Error(v);
          this.writeError?.(err);this.pending?.reject(err);reject(err);this.closed();
        }
      };
      AndroidPad.connect();
    });
    await this.send(9);
  }
  close(){
    if(window.AndroidPad)AndroidPad.disconnect();
    else this.device?.gatt.disconnect();
  }
  async send(op,data=[]){
    if(this.pending)throw Error('Đang gửi lệnh');
    const id=this.seq++&255;
    let timer;
    const ack=new Promise((resolve,reject)=>{
      this.pending={id,resolve,reject};
      timer=setTimeout(()=>reject(Error('Quá hạn phản hồi')),12000);
    });
    try{
      await Promise.all([ack,this.rx.writeValueWithResponse(Uint8Array.of(1,op,id,...data))]);
    }finally{clearTimeout(timer);this.pending=null}
  }
  async transfer(bytes,firmware,progress){
    const op=firmware?48:3;
    await this.send(op,firmware?u32(bytes.length):[...u32(bytes.length),...u32(crc32(bytes))]);
    let size=this.chunk||232;
    for(let i=0;i<bytes.length;){
      const chunk=bytes.subarray(i,i+size);
      try{await this.send(op+1,[...u32(i),...chunk])}
      catch(e){
        if(i===0 && size>13 && e.name==='NetworkError'){size=13;continue}
        throw e;
      }
      i+=chunk.length;
      progress(i/bytes.length);
    }
    await this.send(op+2);
  }
}

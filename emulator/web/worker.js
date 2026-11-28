import createModule from './allmiibo.mjs';

let m, running = false, timer, stopped = false;
const WIDTH = 128, HEIGHT = 64, SIZE = 0x80000;
function decodeHex(text) {
  const out = new Uint8Array(SIZE).fill(255);
  let base = 0, eof = false;
  for (const raw of text.split(/\r?\n/)) {
    const l = raw.trim(); if (!l) continue;
    if (eof || !/^:(?:[0-9a-f]{2})+$/i.test(l)) throw Error('HEX形式が不正です');
    const b = Uint8Array.from(l.slice(1).match(/../g), x => parseInt(x, 16));
    if (b.length < 5 || b.length !== b[0] + 5 || (b.reduce((a,v) => a+v,0)&255)) throw Error('HEXチェックサムが不正です');
    const addr = b[1]*256+b[2], kind = b[3], data = b.slice(4,-1);
    if (kind === 0) {
      const start = base+addr, end = start+data.length;
      if (end <= SIZE) out.set(data,start);
      else if (!(start >= 0x10001000 && end <= 0x10002000)) throw Error('Flash範囲外');
    } else if (kind === 1 && !data.length && !addr) eof = true;
    else if ((kind === 2 || kind === 4) && data.length===2 && !addr) base=(data[0]*256+data[1])*(kind===2?16:65536);
    else if (!((kind===3||kind===5)&&data.length===4&&!addr)) throw Error('未対応HEXレコード');
  }
  if (!eof) throw Error('HEX EOFがありません');
  return out;
}
function validate(image) {
  if (image.length !== SIZE) throw Error('512 KiBの全Flashイメージが必要です');
  const v = new DataView(image.buffer,image.byteOffset,image.byteLength);
  const sp=v.getUint32(0,true), pc=v.getUint32(4,true);
  if (!(sp>0x20000000 && sp<=0x20010000 && (pc&1) && pc<SIZE)) throw Error('リセットベクタがありません。pixljs_all.hexを指定してください');
}
function frame() {
  if (!m) return;
  const p=m._allmiibo_screen(), pixels=m.HEAPU8.slice(p,p+WIDTH*HEIGHT*4);
  postMessage({type:'frame',pixels,writes:m._allmiibo_lcd_writes()},[pixels.buffer]);
}
function pause() { running=false; clearTimeout(timer); }
function fail(e) { pause(); stopped=true; postMessage({type:'error',message:String(e?.message || e)}); }
function step(count) {
  if (!m || stopped) return false;
  const status=m._allmiibo_step(count);
  frame();
  if(status!==0){fail('CPU/周辺機器フォールト: '+status);return false;}
  return true;
}
function loop() {
  if (!running) return;
  try { if(step(20000)) timer=setTimeout(loop,0); } catch(e) {fail(e);}
}
onmessage=async ({data:d})=>{
  try {
    if(d.type==='load') {
      let bytes=new Uint8Array(d.bytes);
      if(d.hex) bytes=decodeHex(new TextDecoder().decode(bytes));
      validate(bytes);
      m=await createModule({print:s=>postMessage({type:'log',message:s}),printErr:s=>postMessage({type:'log',message:s})});
      const p=m._malloc(bytes.length); if(!p) throw Error('WASM allocation failed');
      m.HEAPU8.set(bytes,p);
      const status=m._allmiibo_init(p,bytes.length);m._free(p);
      if(status!==0) throw Error('初期化フォールト: '+status);
      postMessage({type:'ready'});frame();
    } else if(d.type==='run' && m && !running && !stopped) {running=true;loop();}
    else if(d.type==='pause') pause();
    else if(d.type==='step' && !running) step(100000);
    else if(d.type==='button' && m && !stopped) m._allmiibo_button(d.button,d.pressed?1:0);
  }catch(e){fail(e);}
};

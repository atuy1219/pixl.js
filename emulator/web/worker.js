import createModule from './allmiibo.mjs';
import {decodeHex,defaultUICR,validateFlash} from './image.mjs';

const WIDTH=128, HEIGHT=64, RGBA_BYTES=WIDTH*HEIGHT*4;
const FRAME_INTERVAL=1000/60, SLICE_MS=8, CHUNK_MIN=1024, CHUNK_MAX=250000;
let m, running=false, stopped=false, queued=false, chunk=20000;
let lastFrameAt=-Infinity, previousFrame, consecutive=0;
const scheduler=new MessageChannel();
function dispatch(){queued=false;if(running)loop();}
scheduler.port1.onmessage=dispatch;
function schedule(){
  if(queued)return;
  queued=true;
  // Periodically yield across task sources as well as between CPU slices.
  if(++consecutive>=3){consecutive=0;setTimeout(dispatch,0);}
  else scheduler.port2.postMessage(0);
}
function frame(force=false){
  if(!m)return;
  const now=performance.now();
  if(!force && now-lastFrameAt<FRAME_INTERVAL)return;
  lastFrameAt=now;
  const ptr=m._allmiibo_screen();
  const current=new Uint32Array(m.HEAPU8.buffer,ptr,RGBA_BYTES/4);
  // Compare pixels, not write counts: LCD commands and resets can change the image.
  if(previousFrame){
    let i=0;while(i<current.length && current[i]===previousFrame[i])i++;
    if(i===current.length)return;
  }
  previousFrame=new Uint32Array(current);
  const pixels=new Uint8Array(previousFrame.buffer.slice(0));
  postMessage({type:'frame',pixels,writes:m._allmiibo_lcd_writes()},[pixels.buffer]);
}
function pause(){running=false;}
function fail(e){pause();stopped=true;postMessage({type:'error',message:String(e?.message||e)});}
function step(count){
  if(!m||stopped)return false;
  const status=m._allmiibo_step(count);
  if(status!==0){frame(true);fail('CPU/周辺機器フォールト: '+status+' PC=0x'+(m._allmiibo_pc()>>>0).toString(16));return false;}
  return true;
}
function loop(){
  if(!running)return;
  try{
    const start=performance.now();
    do{
      const before=performance.now();
      if(!step(chunk))return;
      const elapsed=Math.max(0.1,performance.now()-before);
      // Target 2ms per core call; bounded slices yield regularly for input.
      chunk=Math.max(CHUNK_MIN,Math.min(CHUNK_MAX,Math.round(chunk*Math.max(0.25,Math.min(2,2/elapsed)))));
    }while(performance.now()-start<SLICE_MS);
    frame();schedule();
  }catch(e){fail(e);}
}
globalThis.onmessage=async ({data:d})=>{
  try{
    if(d.type==='load'){
      const bytes=new Uint8Array(d.bytes);
      const image=d.hex?decodeHex(new TextDecoder().decode(bytes)):{flash:bytes,uicr:defaultUICR(),uicrBytes:0};
      validateFlash(image.flash);
      if(!image.uicrBytes)postMessage({type:'log',message:'UICRなし: 2.16.0の既定ブートローダー設定を使用'});
      m=await createModule({print:s=>postMessage({type:'log',message:s}),printErr:s=>postMessage({type:'log',message:s})});
      const p=m._malloc(image.flash.length),u=m._malloc(image.uicr.length);
      if(!p||!u)throw Error('WASM allocation failed');
      m.HEAPU8.set(image.flash,p);m.HEAPU8.set(image.uicr,u);
      const status=m._allmiibo_init(p,image.flash.length,u,image.uicr.length);
      m._free(p);m._free(u);
      if(status!==0)throw Error('初期化フォールト: '+status);
      postMessage({type:'ready'});frame(true);
    }else if(d.type==='run'&&m&&!running&&!stopped){running=true;schedule();}
    else if(d.type==='pause'){pause();frame(true);}
    else if(d.type==='step'&&!running){if(step(100000))frame(true);}
    else if(d.type==='flash-export'&&m){const p=m._allmiibo_external_flash();if(p){const bytes=m.HEAPU8.slice(p,p+0x200000);postMessage({type:'flash',bytes},[bytes.buffer]);}}
    else if(d.type==='flash-import'&&m&&!running&&!stopped){const bytes=new Uint8Array(d.bytes);if(bytes.length!==0x200000)throw Error('外部Flashは2 MiBの生イメージが必要です');const p=m._allmiibo_external_flash();if(!p)throw Error('Flash未初期化');m.HEAPU8.set(bytes,p);postMessage({type:'log',message:'仮想Flashを更新しました。ファイルシステムの再マウントが必要です。'});}
    else if(d.type==='button'&&m&&!stopped)m._allmiibo_button(d.button,d.pressed?1:0);
  }catch(e){fail(e);}
};

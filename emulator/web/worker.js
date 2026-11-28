import createModule from './allmiibo.mjs';
import {decodeHex,defaultUICR,validateFlash} from './image.mjs';

let m, running = false, timer, stopped = false;
const WIDTH = 128, HEIGHT = 64, SIZE = 0x80000;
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
  if(status!==0){fail('CPU/周辺機器フォールト: '+status+' PC=0x'+(m._allmiibo_pc()>>>0).toString(16));return false;}
  return true;
}
function loop() {
  if (!running) return;
  try { if(step(20000)) timer=setTimeout(loop,0); } catch(e) {fail(e);}
}
onmessage=async ({data:d})=>{
  try {
    if(d.type==='load') {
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
      if(status!==0) throw Error('初期化フォールト: '+status);
      postMessage({type:'ready'});frame();
    } else if(d.type==='run' && m && !running && !stopped) {running=true;loop();}
    else if(d.type==='pause') pause();
    else if(d.type==='step' && !running) step(100000);
    else if(d.type==='flash-export' && m){const p=m._allmiibo_external_flash();if(p){const bytes=m.HEAPU8.slice(p,p+0x200000);postMessage({type:'flash',bytes},[bytes.buffer]);}}
    else if(d.type==='flash-import' && m && !running && !stopped){const bytes=new Uint8Array(d.bytes);if(bytes.length!==0x200000)throw Error('外部Flashは2 MiBの生イメージが必要です');const p=m._allmiibo_external_flash();if(!p)throw Error('Flash未初期化');m.HEAPU8.set(bytes,p);postMessage({type:'log',message:'仮想Flashを更新しました。ファイルシステムの再マウントが必要です。'});}
    else if(d.type==='button' && m && !stopped) m._allmiibo_button(d.button,d.pressed?1:0);
  }catch(e){fail(e);}
};

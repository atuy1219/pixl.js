// Run locally with Node after building WASM. A synthetic Thumb program verifies
// actual CPU execution before attempting the full firmware. No mock CPU.
import createModule from './allmiibo.mjs';
import {defaultUICR,decodeHex,validateFlash,FLASH_SIZE} from './image.mjs';
import assert from 'node:assert/strict';
import fs from 'node:fs';
const firmware=process.argv[2];
let flash,uicr;
if(firmware){
  const raw=fs.readFileSync(firmware);
  if(firmware.toLowerCase().endsWith('.hex'))({flash,uicr}=decodeHex(raw.toString('ascii')));
  else {flash=new Uint8Array(raw);validateFlash(flash);uicr=defaultUICR();}
}else{
  flash=new Uint8Array(FLASH_SIZE).fill(255);uicr=defaultUICR();
  const v=new DataView(flash.buffer);
  v.setUint32(0,0x20010000,true);v.setUint32(4,0x101,true);
  // movs r0,#0x2a; adds r0,#1; b .
  flash.set([0x2a,0x20,0x01,0x30,0xfe,0xe7],0x100);
}
const m=await createModule({print:s=>console.log(s),printErr:s=>console.error(s)});
const p=m._malloc(flash.length),u=m._malloc(uicr.length);
assert.ok(p&&u);
m.HEAPU8.set(flash,p);m.HEAPU8.set(uicr,u);
assert.equal(m._allmiibo_init(p,flash.length,u,uicr.length),0);
m._free(p);m._free(u);
if(!firmware){
  assert.equal(m._allmiibo_step(2),0);
  assert.equal(m._allmiibo_register(0),43);
  console.log('PASS: real Thumb instructions executed');
}else{
  function step(count){
    const status=m._allmiibo_step(count);
    if(status)throw Error('fault='+status+' PC=0x'+(m._allmiibo_pc()>>>0).toString(16));
  }
  function capture(){
    const addr=m._allmiibo_screen();
    return m.HEAPU8.slice(addr,addr+128*64*4);
  }
  function pbm(rgba,path){
    const bits=Buffer.alloc(1024);
    for(let y=0;y<64;y++)for(let x=0;x<128;x++)if(rgba[(y*128+x)*4]<100)bits[y*16+(x>>3)]|=1<<(7-(x&7));
    fs.writeFileSync(path,Buffer.concat([Buffer.from('P4\n128 64\n'),bits]));
  }
  let writes=0,steps=0,frame;
  for(let i=0;i<500;i++){
    step(100000);steps+=100000;
    writes=m._allmiibo_lcd_writes();
    if(writes>=1024){
      frame=capture();
      let dark=0;for(let j=0;j<frame.length;j+=4)if(frame[j]<100)dark++;
      if(dark>0&&dark<8192)break;
      frame=undefined;
    }
  }
  assert.ok(frame,'No complete nonblank LCD frame detected; PC=0x'+(m._allmiibo_pc()>>>0).toString(16)+' writes='+writes);
  pbm(frame,'boot-screen.pbm');
  console.log('PASS: nonblank firmware LCD frame; steps='+steps+' writes='+writes);
  if(process.argv.includes('--buttons')){
    for(let i=0;i<30;i++)step(100000);
    const before=capture();
    m._allmiibo_button(3,1);for(let i=0;i<100;i++)step(100000);
    m._allmiibo_button(3,0);for(let i=0;i<100;i++)step(100000);
    const after=capture();
    pbm(after,'button-screen.pbm');
    assert.ok(!Buffer.from(before).equals(Buffer.from(after)),'Button press did not change the LCD screen');
    console.log('PASS: button press changed firmware LCD frame, writes='+m._allmiibo_lcd_writes());
  }
}

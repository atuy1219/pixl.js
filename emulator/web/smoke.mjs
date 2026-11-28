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
  let writes=0;
  for(let i=0;i<500;i++){
    const status=m._allmiibo_step(100000);
    if(status)throw Error('fault='+status+' PC=0x'+(m._allmiibo_pc()>>>0).toString(16));
    writes=m._allmiibo_lcd_writes();
    if(writes>=1024)break;
  }
  assert.ok(writes>=1024,'No complete LCD transfer detected');
  console.log('LCD transfer detected, writes='+writes+'; inspect the frame (not proof of menu correctness)');
  const addr=m._allmiibo_screen();
  const rgba=m.HEAPU8.slice(addr,addr+128*64*4);
  const pbm=Buffer.alloc(1024);for(let y=0;y<64;y++)for(let x=0;x<128;x++)if(rgba[(y*128+x)*4]<100)pbm[y*16+(x>>3)]|=1<<(7-(x&7));
  fs.writeFileSync('boot-screen.pbm',Buffer.concat([Buffer.from('P4\n128 64\n'),pbm]));
}

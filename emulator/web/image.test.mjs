import assert from 'node:assert/strict';
import {decodeHex,defaultUICR,validateFlash,FLASH_SIZE} from './image.mjs';
function rec(addr,kind,data=[]){const a=[data.length,addr>>8,addr&255,kind,...data];a.push((-a.reduce((s,x)=>s+x,0))&255);return ':'+a.map(x=>x.toString(16).padStart(2,'0')).join('');}
const vector=rec(0,0,[0,0,1,0x20,1,1,0,0]),eof=rec(0,1);
const uicr=rec(0,4,[0x10,0x00])+'\n'+rec(0x1014,0,[0,0x70,7,0]);
const decoded=decodeHex([vector,uicr,eof].join('\n'));
assert.equal(decoded.flash.length,FLASH_SIZE);assert.equal(decoded.uicrBytes,4);assert.equal(new DataView(decoded.uicr.buffer).getUint32(0x14,true),0x77000);
assert.equal(new DataView(defaultUICR().buffer).getUint32(0x18,true),0x7e000);
assert.throws(()=>decodeHex(vector+'\n'+rec(0,0,[1])+ '\n'+eof),/競合/);
assert.throws(()=>decodeHex(vector),/EOF/);
assert.throws(()=>decodeHex(vector.slice(0,-2)+'ff\n'+eof),/チェックサム/);
assert.throws(()=>validateFlash(new Uint8Array(FLASH_SIZE)),/リセットベクタ/);
console.log('PASS: HEX/UICR, checksum, overlap, reset vector');

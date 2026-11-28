// Intel HEX loader preserving the 4 KiB UICR as well as internal Flash.
export const FLASH_SIZE=0x80000, UICR_SIZE=0x1000, UICR_BASE=0x10001000;
export function validateFlash(image) {
  if(image.length!==FLASH_SIZE)throw Error('512 KiBの全Flashイメージが必要です');
  const v=new DataView(image.buffer,image.byteOffset,image.byteLength);
  const sp=v.getUint32(0,true),pc=v.getUint32(4,true);
  if(!(sp>0x20000000&&sp<=0x20010000&&(pc&1)&&pc<FLASH_SIZE))throw Error('リセットベクタがありません。pixljs_all.hexを指定してください');
}
export function defaultUICR() {
  const uicr=new Uint8Array(UICR_SIZE).fill(255),v=new DataView(uicr.buffer);
  // Pixl.js 2.16.0 bootloader.ld; used only for a raw binary or omitted UICR records.
  v.setUint32(0x14,0x77000,true);v.setUint32(0x18,0x7e000,true);
  return uicr;
}
export function decodeHex(text) {
  const flash=new Uint8Array(FLASH_SIZE).fill(255),uicr=defaultUICR();
  const filled=new Uint8Array(FLASH_SIZE),uicrFilled=new Uint8Array(UICR_SIZE);
  let base=0,eof=false,uicrBytes=0;
  for(const raw of text.split(/\r?\n/)){
    const l=raw.trim();if(!l)continue;
    if(eof||!/^:(?:[0-9a-f]{2})+$/i.test(l))throw Error('HEX形式が不正です');
    const b=Uint8Array.from(l.slice(1).match(/../g),x=>parseInt(x,16));
    if(b.length<5||b.length!==b[0]+5||(b.reduce((a,v)=>a+v,0)&255))throw Error('HEXチェックサムが不正です');
    const addr=b[1]*256+b[2],kind=b[3],data=b.slice(4,-1);
    if(kind===0){
      const pos=base+addr,last=pos+data.length;
      let dest,mask,off;
      if(last<=FLASH_SIZE){dest=flash;mask=filled;off=pos;}
      else if(pos>=UICR_BASE&&last<=UICR_BASE+UICR_SIZE){dest=uicr;mask=uicrFilled;off=pos-UICR_BASE;uicrBytes+=data.length;}
      else throw Error('Flash/UICR範囲外: 0x'+pos.toString(16));
      for(let i=0;i<data.length;i++){if(mask[off+i]&&dest[off+i]!==data[i])throw Error('HEXレコードが競合しています');dest[off+i]=data[i];mask[off+i]=1;}
    }else if(kind===1&&!data.length&&!addr)eof=true;
    else if((kind===2||kind===4)&&data.length===2&&!addr)base=(data[0]*256+data[1])*(kind===2?16:65536);
    else if(!((kind===3||kind===5)&&data.length===4&&!addr))throw Error('未対応HEXレコード');
  }
  if(!eof)throw Error('HEX EOFがありません');
  validateFlash(flash);return {flash,uicr,uicrBytes};
}

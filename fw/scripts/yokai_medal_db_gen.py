#!/usr/bin/env python3
"""QDB generator; QR encoding adapted from Yu08083/Yokai2-QR (MIT)."""
import argparse, hashlib, hmac, json, re, struct, zipfile
from collections import Counter
from pathlib import Path
DATA=Path(__file__).resolve().parent.parent/"data"
PREFIX=b"http://YW.B-BOYS.JP/"
ALPHABET="GN5BH8QJSAC0MFR6P4VET1O7K9U2LD3I"
PROFILES={"yw1-jp":(2,b"A14+BDM71D",b"QK35+NI8WV"),"yw2":(3,b"OYD78+MIP3",b"N+Q09V7LI5")}
RECORD=struct.Struct("<64sB63s")
HEADER=struct.Struct("<4sHH")
def checksum(profile,pattern):
    width,k1,k2=PROFILES[profile]
    if not re.fullmatch("[0-9A-Z]{"+str(width+4)+"}",pattern):
        raise ValueError("Invalid pattern")
    first=hmac.new(k1,pattern.encode("ascii"),hashlib.md5).hexdigest().encode("ascii")
    bits="".join(f"{b:08b}" for b in hmac.new(k2,first,hashlib.md5).digest())
    return "".join(ALPHABET[int(bits[i:i+5],2)] for i in range(0,128,5))
def encode(profile,code,serial):
    if len(code)!=PROFILES[profile][0] or len(serial)!=4:raise ValueError("Invalid type or serial")
    pattern=code+serial
    return PREFIX+pattern.encode("ascii")+checksum(profile,pattern).encode("ascii")
def label_bytes(name,suffix=""):
    if not name or "\0" in name:raise ValueError("Invalid label")
    tail=suffix.encode("utf8")
    return name.encode("utf8")[:63-len(tail)].decode("utf8","ignore").encode("utf8")+tail
def verify(blob):
    magic,count,size=HEADER.unpack_from(blob)
    if magic!=b"QDB1" or size!=128 or len(blob)!=8+count*size:raise ValueError("Invalid DB")
    for offset in range(8,len(blob),size):
        name,length,raw=RECORD.unpack_from(blob,offset)
        if b"\0" not in name or not name.rstrip(b"\0"):raise ValueError("Invalid name")
        name.rstrip(b"\0").decode("utf8")
        p=raw[:length]
        if not 0<length<=63 or not p.startswith(PREFIX):raise ValueError("Invalid payload")
        pattern=p[len(PREFIX):-26].decode("ascii")
        profile={6:"yw1-jp",7:"yw2"}.get(len(pattern))
        if not profile or checksum(profile,pattern).encode("ascii")!=p[-26:]:raise ValueError("Invalid checksum")
    return count
def build(table,serial):
    records=table["records"]
    if not 0<len(records)<=65535:raise ValueError("Invalid count")
    out=bytearray(HEADER.pack(b"QDB1",len(records),128))
    labels=Counter(r["name"] for r in records);seen=set()
    for r in records:
        key=r["profile"],r["type"]
        if key in seen:raise ValueError("Duplicate type")
        seen.add(key)
        label=label_bytes(r["name"]," ["+r["type"]+"]" if labels[r["name"]]>1 else "")
        payload=encode(*key,serial)
        if not 0<len(payload)<=63:raise ValueError("Payload too long")
        out.extend(RECORD.pack(label,len(payload),payload))
    verify(out)
    return bytes(out)
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--out",type=Path,default=Path("yokai_medal_db.zip"))
    p.add_argument("--serial",default="0000")
    args=p.parse_args()
    if not re.fullmatch("[0-9A-Z]{4}",args.serial):p.error("Invalid serial")
    catalog=json.loads((DATA/"yokai_medal_catalog.json").read_text(encoding="utf8"))
    if catalog["schema"]!=1:raise ValueError("Invalid schema")
    total=0
    with zipfile.ZipFile(args.out,"w",compression=zipfile.ZIP_DEFLATED) as z:
        for table in catalog["tables"]:
            name=table["name"]+".qdb"
            if "/" in name or "\\" in name or len(name.encode("utf8"))>=48 or len(("/yokai/medal/"+name).encode("utf8"))>=64:raise ValueError("Filename too long: "+name)
            data=build(table,args.serial);z.writestr("yokai/medal/"+name,data);total+=len(table["records"])
            print(name,len(table["records"]),len(data))
    print("Total",total,args.out)
if __name__=="__main__":main()

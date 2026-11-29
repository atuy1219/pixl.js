#!/usr/bin/env python3
"""Build a compact read-only catalog from the existing YW4 v2.2.0 images.

Verify the 493 previously generated source images byte for byte before
repairing the two nonconforming active UIDs (MBY and MCL).
The 13 early-arc entries use separate fixed synthetic UIDs and the documented
0000 fallback for the unused printed-number field. Verify both image sets.
"""
import argparse
import base64
import hashlib
import hmac
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPECTED = "559269829b677197c20970d9e03c9600a4226574034f7287e579ea3fe79c1544"
UID_HASH = "4ac7c4a4e851cb3793ba21c88636a452b79da262d173e38e0573380e936b96a3"
EARLY_UID_HASH = "1d39bcb3f52ae19e5e783b2d1ad3ef5c27befd2f5a29b2937fba2668832d0716"
ALL_IMAGE_HASH = "8fff1c699b199cfc57834a98fb56496ce1cd0f11df595edf31b0d7a1bcab63cf"
NIBBLE = (4,9,15,0,5,10,14,1,6,11,13,2,7,12,3,8)
ALPHABET = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
CATEGORIES = {"ark": 0, "sword": 1, "y": 2, "-": 4, "disc": 5}


def read_manifest(path):
    sections = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            name = line[1:-1]
            if name in sections:
                raise ValueError("duplicate section")
            sections[name] = []
        else:
            sections[name].append(line)
    numbers = []
    for item in "".join(sections["ranges"]).split(","):
        parts = [int(v) for v in item.split("-")]
        numbers.extend(range(parts[0], parts[-1]+1))
    if len(numbers) != 506 or sorted(set(numbers)) != numbers:
        raise ValueError("unexpected code catalog")
    uids = base64.b64decode("".join(sections["uids"]), validate=True)
    if len(uids) != 493*6 or hashlib.sha256(uids).hexdigest() != UID_HASH:
        raise ValueError("original UID manifest mismatch")
    early_uids = base64.b64decode("".join(sections["early_uids"]), validate=True)
    if len(early_uids) != 13*6 or hashlib.sha256(early_uids).hexdigest() != EARLY_UID_HASH:
        raise ValueError("early UID manifest mismatch")
    combined_uids = early_uids + uids
    if len({combined_uids[i:i+6] for i in range(0, len(combined_uids), 6)}) != 506:
        raise ValueError("duplicate catalog UID")
    if sum(n < 28652 for n in numbers) != 13:
        raise ValueError("unexpected early entry count")
    labels = {}
    for line in sections["labels"]:
        code, category, label = line.split("\t", 2)
        if code in labels or int(code,36) not in numbers or category not in CATEGORIES or len(label.encode()) > 59:
            raise ValueError("invalid label: " + line)
        labels[code] = (CATEGORIES[category], label)
    if len(labels) != 506 or set(labels) != {code36(n) for n in numbers}:
        raise ValueError("catalog classification mismatch")
    counts = {cat: sum(c == cat for c, _ in labels.values()) for cat in CATEGORIES.values()}
    if counts != {0: 330, 1: 8, 2: 129, 4: 34, 5: 5}:
        raise ValueError("unexpected category counts")
    daily_codes = " ".join(sections["daily"]).split()
    daily = set(daily_codes)
    if len(daily_codes) != 40 or len(daily) != 40 or not daily <= labels.keys():
        raise ValueError("unexpected daily catalog")
    if any(int(code, 36) < 28652 for code in daily):
        raise ValueError("daily entry has no archived image")
    if {cat: sum(labels[c][0] == cat for c in daily) for cat in CATEGORIES.values()} != {0: 13, 1: 8, 2: 14, 4: 0, 5: 5}:
        raise ValueError("unexpected daily category counts")
    return numbers, uids, early_uids, labels, daily


def code36(n):
    return "".join(ALPHABET[n//k%36] for k in (1296,36,1))


# AES-128 for offline catalog generation only. No crypto code is added to the
# firmware. The AES known-answer test and complete original-image SHA-256 are
# mandatory to guard against errors in reconstruction.
def xtime(x):
    return ((x << 1) ^ (0x11b if x & 128 else 0)) & 255


def gf_mul(a,b):
    result = 0
    while b:
        if b & 1:
            result ^= a
        a = xtime(a)
        b >>= 1
    return result


def sbox(x):
    inv = 1 if x else 0
    for _ in range(254):
        inv = gf_mul(inv,x)
    return inv ^ 0x63 ^ (lambda n: ((inv << n) | (inv >> (8-n))) & 255)(1) ^ (lambda n: ((inv << n) | (inv >> (8-n))) & 255)(2) ^ (lambda n: ((inv << n) | (inv >> (8-n))) & 255)(3) ^ (lambda n: ((inv << n) | (inv >> (8-n))) & 255)(4)


AES_S = tuple(sbox(x) for x in range(256))


def round_keys(key):
    expanded = list(key)
    rcon = 1
    while len(expanded) < 176:
        t = expanded[-4:]
        if len(expanded) % 16 == 0:
            t = [AES_S[t[1]] ^ rcon, AES_S[t[2]], AES_S[t[3]], AES_S[t[0]]]
            rcon = xtime(rcon)
        for byte in t:
            expanded.append(expanded[-16] ^ byte)
    return [expanded[i:i+16] for i in range(0,176,16)]


def aes_block(block, keys):
    state = [a^b for a,b in zip(block,keys[0])]
    for r in range(1,11):
        sub = [AES_S[x] for x in state]
        state = [sub[4*((c+i)%4)+i] for c in range(4) for i in range(4)]
        if r != 10:
            for i in range(0,16,4):
                a,b,c,d = state[i:i+4]
                v = a^b^c^d
                state[i:i+4] = [a^v^xtime(a^b), b^v^xtime(b^c), c^v^xtime(c^d), d^v^xtime(d^a)]
        state = [a^b for a,b in zip(state,keys[r])]
    return bytes(state)


def original_image(code, uid):
    first = hmac.digest(b"DKtjn3JAZc",uid,"sha256")
    second = hmac.digest(b"5g9D63n8Mt",bytes((NIBBLE[x>>4]<<4)|NIBBLE[x&15] for x in first),"sha256")
    iv = int.from_bytes(bytes(a^b for a,b in zip(second[24:]+uid+b"\0",second[:15]+b"\0")),"big")
    number = max(0, int(code,36)-28652)
    if not 0 <= number <= 9999:
        raise ValueError("no original image for " + code)
    plain = bytearray(48)
    plain[:7] = f"{number:04d}{code}".encode("ascii")
    plain[15] = sum(plain[:15]) & 255
    keys = round_keys(second[:16])
    stream = b"".join(aes_block(((iv+i)%(1<<128)).to_bytes(16,"big"),keys) for i in range(3))
    out = bytearray(180)
    out[:16] = uid[:3] + bytes([0x88^uid[0]^uid[1]^uid[2]]) + uid[3:] + bytes([uid[3]^uid[4]^uid[5]^uid[6],0x48,0,0]) + bytes.fromhex("E111120F")
    uri = b"\x04www.ywg.jp/"+code.encode("ascii")
    record = bytes([0xd1,1,len(uri),0x55])+uri
    ndef = bytes([3,len(record)])+record+b"\xfe"
    out[16:16+len(ndef)] = ndef
    out[108:112] = bytes.fromhex("BAB00101")
    out[112:160] = bytes(a^b for a,b in zip(plain,stream))
    out[160:172] = bytes.fromhex("000000BD0400001CC0000000")
    out[172:180] = second[28:]+bytes.fromhex("BEEF0000")
    return bytes(out)


def render(path):
    if aes_block(bytes.fromhex("00112233445566778899aabbccddeeff"),round_keys(bytes(range(16)))).hex() != "69c4e0d86a7b0430d8cdb78070b4c55a":
        raise ValueError("AES known-answer test failed")
    numbers,uids,early_uids,labels,daily = read_manifest(path)
    payloads,entries,images,all_images = [],[],[],[]
    early_index = 0
    source_uids = set()
    active_uids = set()
    repaired = set()
    for number in numbers:
        code = code36(number)
        category,label = labels.get(code,(4,""))
        index = len(payloads)
        if number < 28652:
            uid = b"\x04" + early_uids[early_index*6:early_index*6+6]
            early_index += 1
        else:
            archive_index = len(images)
            uid = b"\x04" + uids[archive_index*6:archive_index*6+6]
        image = original_image(code,uid)
        if number >= 28652:
            images.append(image)
        all_images.append(image)
        source_uids.add(uid)
        # ISO/IEC 14443-3 / NXP AN10927: UID3 must not be the
        # cascade tag 0x88 in a seven-byte UID. Preserve all other images.
        if uid[3] == 0x88:
            repaired.add(code)
            uid = uid[:3] + b"\x89" + uid[4:]
            image = original_image(code, uid)
        if uid[3] == 0x88 or uid in active_uids:
            raise ValueError("invalid or duplicate active UID: " + code)
        active_uids.add(uid)
        payloads.append(uid[1:]+image[112:160]+image[172:176])
        entries.append((code,category,label,index))
    if len(images)!=493 or hashlib.sha256(b"".join(images)).hexdigest()!=EXPECTED:
        raise ValueError("reconstructed original images do not match archived BINs")
    if len(all_images)!=506 or early_index!=13 or hashlib.sha256(b"".join(all_images)).hexdigest()!=ALL_IMAGE_HASH:
        raise ValueError("complete catalog image verification failed")
    if repaired != {"MBY", "MCL"} or len(source_uids) != 506 or len(active_uids) != 506:
        raise ValueError("unexpected UID repair set")
    lines = ["/* Generated by yw4_catalog_gen.py; do not edit. */", "static const uint8_t yw4_payloads[][58] = {"]
    for payload in payloads:
        lines.append("    {"+",".join(f"0x{x:02x}" for x in payload)+"},")
    lines += ["};", "const yw4_catalog_entry_t yw4_catalog[] = {"]
    for code,category,label,index in entries:
        lines.append('    {"'+code+'", '+json.dumps(label,ensure_ascii=False)+f", {index}, {category}, {int(code in daily)}"+'},')
    lines += ["};", "const size_t yw4_catalog_count = sizeof(yw4_catalog)/sizeof(yw4_catalog[0]);", ""]
    return "\n".join(lines)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=ROOT/"data/yw4_catalog_v220.txt")
    parser.add_argument("--out", type=Path, default=ROOT/"application/src/app/yokai/yw4_catalog.generated.inc")
    args=parser.parse_args()
    content=render(args.manifest)
    if not args.out.exists() or args.out.read_text(encoding="utf-8")!=content:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(content,encoding="utf-8")
    print("YW4 catalog: 506 entries; source archive SHA-256 verified; 2 reserved UID bytes repaired; 506 valid distinct UIDs")


if __name__ == "__main__":
    main()

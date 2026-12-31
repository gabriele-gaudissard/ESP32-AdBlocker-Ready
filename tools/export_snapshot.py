"""Export the bundled prefix-compressed domain snapshot to editable text."""
import argparse
import struct
import zlib
from pathlib import Path

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('snapshot',type=Path)
parser.add_argument('output',type=Path)
args=parser.parse_args()
raw=args.snapshot.read_bytes()
if len(raw)<42:raise ValueError('Snapshot too short')
h=struct.unpack('<9IH',raw[:38]);payload=raw[38:-4]
if h[0]!=0x314C4253 or zlib.crc32(payload)!=struct.unpack('<I',raw[-4:])[0]:raise ValueError('Invalid snapshot header or CRC')
names=[];previous=b'';pos=0
while pos<len(payload):
    if pos+2>len(payload):raise ValueError('Truncated prefix')
    match,size=payload[pos:pos+2];pos+=2
    if match>len(previous) or pos+size>len(payload):raise ValueError('Invalid prefix or length')
    previous=previous[:match]+payload[pos:pos+size];pos+=size;names.append(previous)
if len(names)!=h[1] or names!=sorted(set(names)) or sum(len(n)+1 for n in names)!=h[2]:raise ValueError('Snapshot count/order mismatch')
args.output.write_text('\n'.join(n.decode('ascii') for n in names)+'\n',encoding='ascii')
print(f'Exported {len(names)} entries; @ marks allow entries. Snapshot sentinel entries are retained.')

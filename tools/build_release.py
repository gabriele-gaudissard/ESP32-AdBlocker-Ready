"""Package compiled Arduino outputs and a clean, seeded filesystem for N16R8.

No live device files are read. Run only after compiling the checked-out source.
"""
import argparse,hashlib,json,re,shutil,struct,subprocess,zipfile,zlib
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'firmware/ESP32_AdBlocker'
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build-dir',required=True,type=Path)
parser.add_argument('--mklittlefs',required=True,type=Path)
parser.add_argument('--out',type=Path,default=ROOT/'dist')
args=parser.parse_args();out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
if (SRC/'telegramSecrets.h').exists():raise ValueError('Refusing to package a credentialed Telegram build as a public release')
version=re.search(r'#define APP_VER "([^"]+)"',(SRC/'appGlobals.h').read_text(encoding='utf-8')).group(1)
if not re.fullmatch(r'\d+\.\d+\.\d+',version):raise ValueError('Public release must use a stable major.minor.patch version')
app=(args.build_dir/'ESP32_AdBlocker.ino.bin').read_bytes()
if app[0]!=0xe9 or len(app)>=0x330000 or version.encode() not in app:raise ValueError('Wrong application image')
preset=json.loads((SRC/'extras/distribution/preset.json').read_text())
for key in ['ST_SSID','ST_Pass','ST_ip','ST_gw','Auth_Name','Auth_Pass','AP_Pass']:
    if preset['defaults'][key]!='':raise ValueError('Portable defaults must not contain credentials or a static network identity')
seed_dir=SRC/'extras/distribution/factory_fs'
if {p.relative_to(seed_dir).as_posix() for p in seed_dir.rglob('*') if p.is_file()}!={'data/blsnap.bin','data/custom.txt'}:raise ValueError('Unexpected factory filesystem content')
raw=(seed_dir/'data/blsnap.bin').read_bytes();header=struct.unpack('<9IH',raw[:38]);payload=raw[38:-4]
if header[0]!=0x314c4253 or header[3:5]!=(0,0) or zlib.crc32(payload)!=struct.unpack('<I',raw[-4:])[0]:raise ValueError('Invalid or non-sanitized snapshot')
fs_image=args.build_dir/'factory_littlefs.bin'
subprocess.run([str(args.mklittlefs.resolve()),'-c',str(seed_dir),'-b','4096','-p','256','-s',str(0x980000),str(fs_image)],check=True)
fs=fs_image.read_bytes();assert len(fs)==0x980000
factory=bytearray(b'\xff')*0x1000000
segments={0:'ESP32_AdBlocker.ino.bootloader.bin',0x8000:'ESP32_AdBlocker.ino.partitions.bin',0xe000:'boot_app0.bin',0x10000:'ESP32_AdBlocker.ino.bin'}
for offset,name in segments.items():
    data=(args.build_dir/name).read_bytes();factory[offset:offset+len(data)]=data
factory[0x670000:0xff0000]=fs
assert len(factory)==0x1000000 and factory[0x9000:0xe000]==b'\xff'*0x5000
assert factory[0x340000:0x670000]==b'\xff'*0x330000 and factory[0xff0000:]==b'\xff'*0x10000
table=factory[0x8000:0x8c00];partitions={}
for offset in range(0,len(table),32):
    magic=struct.unpack_from('<H',table,offset)[0]
    if magic==0xebeb:
        assert hashlib.md5(table[:offset]).digest()==table[offset+16:offset+32];break
    assert magic==0x50aa
    _,_,_,address,size,label,_=struct.unpack('<HBBII16sI',table[offset:offset+32]);partitions[label.rstrip(b'\0').decode()]=[address,size]
assert partitions['app0']==[0x10000,0x330000] and partitions['app1']==[0x340000,0x330000] and partitions['spiffs']==[0x670000,0x980000]
name='ESP32_AdBlocker_S3_N16R8_OTA.bin'
(out/name).write_bytes(app);(out/'ESP32_AdBlocker_S3_N16R8_FACTORY_USB.bin').write_bytes(factory)
manifest={'schema':1,'project':'ESP32-AdBlocker-Ready','version':version,'chip':'esp32s3','board':'ESP32-S3-N16R8','flash_bytes':16777216,'configuration_schema':13,
          'notes':'Shared configured time zone with automatic DST, persistent pauses, unified web/optional Telegram controls, GitHub OTA, and retained settings.',
          'ota':{'name':name,'size':len(app),'sha256':hashlib.sha256(app).hexdigest(),'url':f'https://github.com/gabriele-gaudissard/ESP32-AdBlocker-Ready/releases/download/v{version}/{name}'}}
(out/'firmware-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
shutil.copy2(ROOT/'tools/flash.py',out/'flash.py');shutil.copy2(ROOT/'README.md',out/'README.md')
shutil.copy2(SRC/'extras/distribution/preset.json',out/'preset.json')
with zipfile.ZipFile(out/'ESP32_AdBlocker_Case_V4.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted((ROOT/'case').rglob('*')):
        if p.is_file() and '__pycache__' not in p.parts:z.write(p,'case/'+p.relative_to(ROOT/'case').as_posix())
with zipfile.ZipFile(out/'ESP32_AdBlocker_Source.zip','w',zipfile.ZIP_DEFLATED) as z:
    for p in sorted(ROOT.rglob('*')):
        if p.is_file() and not any(n in p.relative_to(ROOT).parts for n in ['.git','build','dist','__pycache__','.venv']):z.write(p,'ESP32-AdBlocker-Ready/'+p.relative_to(ROOT).as_posix())
assets=[p for p in out.iterdir() if p.is_file() and p.name!='SHA256SUMS.txt']
(out/'SHA256SUMS.txt').write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.name+'\n' for p in sorted(assets)),encoding='ascii')
print(json.dumps({'version':version,'ota_bytes':len(app),'factory_bytes':len(factory),'factory_credentials_empty':True,'snapshot_crc_valid':True,'partitions_verified':True},indent=2))

#!/usr/bin/env python3
"""Install NOTE4 manager only after verifying the original device backup."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from device_backup import digest, check_security, esptool, SIZE, LOCAL, ICLOUD, NAS, check_mount

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--port',required=True)
p.add_argument('--backup',type=Path,required=True)
p.add_argument('--build',type=Path,default=Path('local/build'))
p.add_argument('--initialize-manager',action='store_true',help='Erase manager NVS on first install; clears saved access and Wi-Fi configuration')
a=p.parse_args();os.umask(0o077)
manifest=json.loads((a.backup/'manifest.json').read_text())
check_mount()
for root in [LOCAL,ICLOUD,NAS]:
 image=root/a.backup.name/'original.flash.bin'
 if image.stat().st_size!=SIZE or digest(image)!=manifest['sha256']:raise RuntimeError('Original backup copy mismatch')
if not manifest['independent_reads_match']:raise RuntimeError('Two independent matching reads required')
check_security(esptool(a.port,'get-security-info'))
current=esptool(a.port,'flash-id')
pattern=r'MAC:\s*([0-9a-f:]{17})'
old=re.search(pattern,(a.backup/'device.txt').read_text(),re.I)
new=re.search(pattern,current,re.I)
if not old or not new or old.group(1).lower()!=new.group(1).lower():raise RuntimeError('Different device; refusing flash')
if not re.search(r'(Detected flash size:\s*16\s*MB|Flash size:\s*16\s*MB)',current,re.I):raise RuntimeError('Flash size mismatch')
files=[('0x0',a.build/'bootloader/bootloader.bin'),('0x8000',a.build/'partition_table/partition-table.bin'),('0x10000',a.build/'note4_manager.bin')]
for _,file in files:
 if not file.is_file():raise RuntimeError('Missing build image')
with tempfile.TemporaryDirectory() as temp:
 if a.initialize_manager:
  blank=Path(temp)/'manager-nvs.bin';blank.write_bytes(b'\xff'*0x6000);files.insert(2,('0x9000',blank))
 args=[part for address,file in files for part in [address,str(file)]]
 log=esptool(a.port,'write-flash','--flash-mode','dio','--flash-size','16MB','--flash-freq','80m',*args)
 # esptool validates every written segment with a flash MD5 check.
 (a.build/'flash-install.log').write_text(log)
 (a.build/'SHA256SUMS').write_text(''.join(f'{digest(f)}  {f.name}\n' for _,f in files if f.parent!=Path(temp)))
 subprocess.run([sys.executable,'-m','esptool','--chip','esp32s3','--port',a.port,'--after','hard-reset','run'],check=True,stdout=subprocess.DEVNULL)
print('Manager images written and verified. Hardware acceptance remains pending.')

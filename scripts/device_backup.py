#!/usr/bin/env python3
"""Fail-closed NOTE4 full-flash backup/restore. Run with the esptool venv Python."""
import argparse
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys

SIZE = 16 * 1024 * 1024
CONFIG = Path(__file__).resolve().parents[1] / 'local/backup-targets.json'
if not CONFIG.is_file():
    raise SystemExit('Missing local/backup-targets.json. Copy config/backup-targets.example.json '
                     'there and set your private backup locations.')
TARGETS = json.loads(CONFIG.read_text())
LOCAL, ICLOUD, NAS = (Path(TARGETS[key]).expanduser() for key in ('local', 'icloud', 'nas'))

def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def esptool(port, *args):
    run = subprocess.run([sys.executable, '-m', 'esptool', '--chip', 'esp32s3',
                          '--port', port, '--baud', '230400', '--after', 'no-reset', *args],
                         capture_output=True, text=True, timeout=1800)
    if run.returncode:
        raise RuntimeError('esptool failed: ' + run.stdout[-1600:] + run.stderr[-800:])
    return run.stdout

def check_security(info):
    # Refuse unknown output rather than infer that security is disabled.
    if not re.search(r'Secure Boot:\s*Disabled', info, re.I):
        raise RuntimeError('Secure boot state is enabled or unknown; no flash operation allowed.')
    if not re.search(r'Flash Encryption:\s*Disabled', info, re.I):
        raise RuntimeError('Flash encryption state is enabled or unknown; no flash operation allowed.')

def check_mount():
    mounts = subprocess.check_output(['mount'], text=True)
    pattern = TARGETS.get('nasMountPattern')
    if not pattern or not re.search(pattern, mounts, re.M):
        raise RuntimeError('Expected NAS backup share is not mounted. No local substitute created.')

def partitions(image):
    data = image.read_bytes()[0x8000:0x9000]
    result = []
    for pos in range(0, len(data), 32):
        record = data[pos:pos+32]
        if record[:2] != b'\xaa\x50':
            break
        _, kind, subtype, offset, size, label, flags = struct.unpack('<HBBII16sI', record)
        result.append(dict(type=kind, subtype=subtype, offset=offset, size=size,
                           label=label.rstrip(b'\x00').decode('ascii', errors='replace'), flags=flags))
    if not result:
        raise RuntimeError('No standard partition table at 0x8000; inspect manually before flashing.')
    return result

def backup(port):
    check_mount()
    stamp = dt.datetime.now().astimezone().strftime('%Y%m%d-%H%M%S')
    target = LOCAL / stamp
    target.mkdir(parents=True, mode=0o700, exist_ok=False)
    security = esptool(port, 'get-security-info')
    (target / 'security.txt').write_text(security)
    check_security(security)
    identity = esptool(port, 'flash-id')
    (target / 'device.txt').write_text(identity)
    if not re.search(r'(Detected flash size:\s*16\s*MB|Flash size:\s*16\s*MB)', identity, re.I):
        raise RuntimeError('Expected 16 MB flash; inspect device before continuing.')
    for name in ['original.flash.bin', 'verification.flash.bin']:
        output = esptool(port, 'read-flash', '0', str(SIZE), str(target / name))
        (target / (name + '.read.log')).write_text(output)
        if (target / name).stat().st_size != SIZE:
            raise RuntimeError('Incomplete flash read.')
    sha = digest(target / 'original.flash.bin')
    if sha != digest(target / 'verification.flash.bin'):
        raise RuntimeError('Independent reads differ. Do not flash; preserve both reads for investigation.')
    manifest = dict(schema=1, model='NOTE4 monochrome', size=SIZE, sha256=sha,
                    captured_at=stamp, partitions=partitions(target / 'original.flash.bin'),
                    independent_reads_match=True, icloud_remote_sync='not verified',
                    restore_test='pending', esptool_version='5.1.0')
    (target / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    (target / 'SHA256SUMS').write_text(f'{sha}  original.flash.bin\n{sha}  verification.flash.bin\n')
    (target / 'RESTORE.md').write_text(
        '# Private NOTE4 recovery\n\nContains private device credentials. Do not publish.\n\n'
        'Use scripts/device_backup.py restore --port PORT --backup THIS_DIRECTORY '
        '--confirm-same-device with the esptool Python environment.\n'
        'This verifies hashes, security and the current device identity, then restores '
        'the complete image and verifies the flash. Never use --force or modify eFuses.\n'
        'After boot, verify the official mini-program connection and image push.\n')
    for root in [ICLOUD, NAS]:
        if root == NAS:
            check_mount()
        root.mkdir(parents=True, exist_ok=True)
        destination = root / stamp
        shutil.copytree(target, destination)
        for file in target.iterdir():
            if digest(file) != digest(destination / file.name):
                raise RuntimeError('Backup copy verification failed.')
    print(json.dumps(dict(backup=str(target), copies_verified=3, sha256=sha,
                          icloud_remote_sync='not verified')))

def restore(port, target, confirmed):
    if not confirmed:
        raise RuntimeError('--confirm-same-device is required for a destructive restore.')
    manifest = json.loads((target / 'manifest.json').read_text())
    image = target / 'original.flash.bin'
    if image.stat().st_size != SIZE or digest(image) != manifest['sha256']:
        raise RuntimeError('Backup hash/size mismatch.')
    check_security(esptool(port, 'get-security-info'))
    current = esptool(port, 'flash-id')
    pattern = r'MAC:\s*([0-9a-f:]{17})'
    old = re.search(pattern, (target / 'device.txt').read_text(), re.I)
    new = re.search(pattern, current, re.I)
    if not old or not new or old.group(1).lower() != new.group(1).lower():
        raise RuntimeError('Device identity mismatch or unavailable; refusing restore.')
    esptool(port, 'write-flash', '0', str(image))
    esptool(port, 'verify-flash', '0', str(image))
    print('Original flash restored and verified. Boot/mini-program validation remains required.')

if __name__ == '__main__':
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['backup', 'restore'])
    parser.add_argument('--port', required=True)
    parser.add_argument('--backup', type=Path)
    parser.add_argument('--confirm-same-device', action='store_true')
    args = parser.parse_args()
    if args.action == 'backup':
        backup(args.port)
    elif args.backup:
        restore(args.port, args.backup, args.confirm_same_device)
    else:
        parser.error('--backup is required for restore')

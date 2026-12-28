#!/usr/bin/env python3
"""Verify a key-free IZ2S application package without opening any device.

The former full-device --flash command has been removed. M5Launcher deployment
requires a separate, reviewed plan derived from that device's verified backup.
key_blob() remains available only as an in-memory helper for the offline planner.
"""
import argparse
import base64
import binascii
import hashlib
import json
from pathlib import Path
import struct
import zlib

KEY_NAMES = ('aes_kek_generation_source', 'aes_key_generation_source', 'master_key_00', 'master_key_12')
PAYLOAD_BYTES = 0x200000
APP_MAX_BYTES = 0x100000
REQUIREMENTS = {'applicationMaxBytes': APP_MAX_BYTES,
                'payloadPartitionLabel': 'iz2s_payload', 'payloadBytes': PAYLOAD_BYTES,
                'keysPartitionLabel': 'iz2s_keys', 'keysRecordBytes': 76,
                'keysPartitionMinBytes': 0x1000}


def key_blob(path):
    values = {}
    for line in Path(path).read_text().splitlines():
        if '=' not in line or line.lstrip().startswith('#'):
            continue
        key, value = (part.strip() for part in line.split('=', 1))
        if key in KEY_NAMES:
            try:
                decoded = bytes.fromhex(value)
            except ValueError:
                raise ValueError(f'Invalid key: {key}') from None
            if len(decoded) != 16:
                raise ValueError(f'Invalid key length: {key}')
            values[key] = decoded
    if any(key not in values for key in KEY_NAMES):
        raise ValueError('Key file is missing required LDN key fields')
    body = struct.pack('<4sHH', b'CIVK', 1, 0) + b''.join(values[key] for key in KEY_NAMES)
    return body + struct.pack('<I', zlib.crc32(body) & 0xffffffff)


def validate_application(data):
    """Reject bootloaders, other chips, truncated images and appended data."""
    if (not 24 <= len(data) <= APP_MAX_BYTES or data[0] != 0xe9
            or not 1 <= data[1] <= 16 or data[23] != 1
            or struct.unpack_from('<H', data, 12)[0] != 9):
        raise ValueError('Expected an ESP32-S3 application image of at most 1 MiB')
    position, checksum = 24, 0xef
    for index in range(data[1]):
        if position + 8 > len(data):
            raise ValueError('Truncated application segment header')
        _, size = struct.unpack_from('<II', data, position)
        position += 8
        if size > len(data) - position:
            raise ValueError('Truncated application segment')
        segment = data[position:position + size]
        if index == 0 and (len(segment) < 256 or struct.unpack_from('<I', segment)[0] != 0xabcd5432
                           or segment[48:80].split(b'\0', 1)[0] != b'iz2s-esp32'):
            raise ValueError('Image is not the IZ2S application (bootloader images are forbidden)')
        for byte in segment:
            checksum ^= byte
        position += size
    checksum_at = position + 15 - position % 16
    end = checksum_at + 1
    if end + 32 != len(data) or data[checksum_at] != checksum:
        raise ValueError('Application checksum or encoded size mismatch')
    if data[end:] != hashlib.sha256(data[:end]).digest():
        raise ValueError('Application embedded SHA-256 mismatch')


def validate_payload(data):
    if len(data) != PAYLOAD_BYTES:
        raise ValueError('Expected the compact 2 MiB IZ2S payload')
    footer = data[-64:]
    if (footer[:8] != b'IZ2SPAY1' or struct.unpack_from('<II', footer, 8) != (1, len(data))
            or any(footer[48:]) or footer[16:48] != hashlib.sha256(data[:-64]).digest()):
        raise ValueError('Payload checksum/footer mismatch')
    blobs = {}
    for name, offset, capacity in (('template', 0, 0x180000), ('installer', 0x180000, 0x7ffc0)):
        length = struct.unpack_from('<I', data, offset)[0]
        if not length or length % 4 or length + 4 > capacity:
            raise ValueError('Invalid payload blob length: ' + name)
        try:
            decoded = base64.b64decode(data[offset + 4:offset + 4 + length], validate=True)
        except binascii.Error:
            raise ValueError('Invalid payload blob encoding: ' + name) from None
        if not decoded:
            raise ValueError('Empty payload blob: ' + name)
        blobs[name] = {'offset': offset, 'capacity': capacity, 'bytes': len(decoded),
                       'sha256': hashlib.sha256(decoded).hexdigest(), 'encodedBytes': length + 4}
    return blobs


def validate_release(directory):
    """Return verified metadata only; never construct or execute a write plan."""
    directory = Path(directory).resolve()
    target = directory / 'package-manifest.json'
    if target.is_symlink() or not target.is_file():
        raise ValueError('Missing regular package-manifest.json; old flash packages are unsupported')
    manifest = json.loads(target.read_text())
    fields = {'format', 'board', 'chip', 'flashBytes', 'version', 'deployment',
              'requiresDeviceSpecificPlan', 'cardputerSdRequired', 'keysIncluded',
              'hardwareValidated', 'bootRevision', 'requirements', 'files'}
    if set(manifest) != fields:
        raise ValueError('Unexpected package metadata; fixed flash offsets are forbidden')
    if (manifest['format'] != 'iz2s.esp32.package.v2' or manifest['board'] != 'cardputer-adv'
            or manifest['chip'] != 'esp32s3' or manifest['flashBytes'] != 0x800000
            or manifest['version'] != '0.7.0-OriginalLoader'
            or manifest['deployment'] != 'preserve-existing-M5Launcher'
            or manifest['requiresDeviceSpecificPlan'] is not True
            or manifest['cardputerSdRequired'] is not False or manifest['keysIncluded'] is not False
            or manifest['hardwareValidated'] is not False or not isinstance(manifest['bootRevision'], str)
            or not manifest['bootRevision'] or manifest['requirements'] != REQUIREMENTS):
        raise ValueError('Not a key-free Cardputer ADV M5Launcher application package')
    expected = {'firmware.bin': 'application', 'payload.bin': 'payload'}
    files = manifest['files']
    if (not isinstance(files, list) or len(files) != 2 or any(not isinstance(item, dict) for item in files)
            or {item.get('file') for item in files} != set(expected)):
        raise ValueError('Unexpected package file list')
    allowed = set(expected) | {'package-manifest.json', 'flash.py', 'bundle.json',
                              'build-record.json', 'switch-sd', 'README.md', 'licenses', 'SHA256SUMS.txt'}
    if any(p.name not in allowed or p.is_symlink() for p in directory.iterdir()):
        raise ValueError('Unexpected package contents; private keys/plans and flash-system images are forbidden')
    checksums = directory / 'SHA256SUMS.txt'
    if not checksums.is_file() or checksums.is_symlink():
        raise ValueError('Missing regular SHA256SUMS.txt inventory')
    inventory = {}
    for line in checksums.read_text().splitlines():
        if len(line) < 67 or line[64:66] != '  ':
            raise ValueError('Malformed package checksum inventory')
        digest, name = line[:64], line[66:]
        if (len(digest) != 64 or any(c not in '0123456789abcdef' for c in digest)
                or name in inventory or name == 'SHA256SUMS.txt'
                or name.startswith('/') or any(p in ('', '.', '..') for p in name.split('/'))):
            raise ValueError('Invalid package checksum entry')
        inventory[name] = digest
    actual = {}
    for path in directory.rglob('*'):
        if path.is_symlink():
            raise ValueError('Package must not contain symbolic links')
        if path.is_file() and path != checksums:
            name = path.relative_to(directory).as_posix()
            if path.name.lower().endswith('.keys') or path.name.lower() == 'keys.bin':
                raise ValueError('Private keys are forbidden in a public package')
            actual[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != inventory:
        raise ValueError('Package checksum inventory mismatch')
    for item in files:
        if set(item) != {'file', 'role', 'bytes', 'sha256'} or item['role'] != expected[item['file']]:
            raise ValueError('Unexpected image metadata; physical offsets are forbidden')
        path = directory / item['file']
        if path.is_symlink() or not path.is_file():
            raise ValueError('Package image is not a regular file')
        data = path.read_bytes()
        if len(data) != item['bytes'] or hashlib.sha256(data).hexdigest() != item['sha256']:
            raise ValueError('Package image checksum/size mismatch: ' + item['file'])
        (validate_application if item['role'] == 'application' else validate_payload)(data)
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package', type=Path)
    parser.add_argument('--check', action='store_true', help='Validate only (also the default)')
    args = parser.parse_args()
    manifest = validate_release(args.package)
    print('Verified key-free IZ2S ESP32 app/payload package. No device was opened or written.')
    print('M5Launcher installation requires a reviewed device-specific plan from a fresh backup.')
    for item in manifest['files']:
        print(f"{item['file']}: {item['bytes']} bytes ({item['role']})")


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, TypeError, OSError) as exc:
        raise SystemExit(str(exc)) from None

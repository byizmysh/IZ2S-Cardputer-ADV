#!/usr/bin/env python3
"""Plan an in-place IZ2S update from a fresh device dump; never write a device.

Only existing IZ2S app/payload partitions can change. No new layout, key input,
OTA selector, erase command, or application removal is supported.
"""
import argparse
import hashlib
import json
from pathlib import Path
import stat
from flash import validate_application, validate_payload, validate_release
from launcher_layout import FLASH_BYTES, TABLE_OFFSET, TABLE_BYTES, parse_table, inspect_image


def sha(data):
    return hashlib.sha256(data).hexdigest()


def prepare_update(before, app, payload):
    if len(before) != FLASH_BYTES:
        raise ValueError('Expected a fresh complete 8 MiB backup')
    parts = parse_table(before[TABLE_OFFSET:TABLE_OFFSET + TABLE_BYTES])
    by_name = {part.label: part for part in parts}
    if not any(p.type == 0 and p.subtype == 0x20 for p in parts):
        raise ValueError('Existing M5Launcher test partition is required')
    if not {'IZ2S-CIV7', 'iz2s_payload', 'iz2s_keys'} <= by_name.keys():
        raise ValueError('Existing dedicated IZ2S partitions are required; do not repartition')
    slot, store, keys = (by_name[n] for n in ('IZ2S-CIV7', 'iz2s_payload', 'iz2s_keys'))
    if slot.type != 0 or slot.ota_slot is None or slot.protected_reasons or slot.flags:
        raise ValueError('IZ2S app must be an unencrypted OTA partition')
    if (store.type, store.subtype, store.size, store.flags) != (1, 0x40, 0x200000, 0):
        raise ValueError('Unexpected dedicated payload partition')
    if (keys.type, keys.subtype, keys.size, keys.flags) != (1, 0x40, 0x1000, 0):
        raise ValueError('Unexpected dedicated keys partition')
    current = inspect_image(before[slot.offset:slot.end])
    if not current.get('valid') or current.get('descriptor', {}).get('project') != 'iz2s-esp32':
        raise ValueError('Existing app is not a verified IZ2S image')
    validate_application(app)
    validate_payload(payload)
    if len(app) > slot.size:
        raise ValueError('Application exceeds the existing IZ2S slot; stop, do not repartition')
    after = bytearray(before)
    writes = []
    for name, part, data in [('application-slot.bin', slot, app.ljust(slot.size, b'\xff')),
                              ('payload.bin', store, payload)]:
        if data == before[part.offset:part.end]:
            continue
        after[part.offset:part.end] = data
        writes.append((name, part.offset, data))
    # Explicit byte comparison of every complementary range, including gaps.
    cursor = 0
    preserved = []
    for _, offset, data in sorted(writes, key=lambda row: row[1]):
        assert after[cursor:offset] == before[cursor:offset]
        if offset > cursor:
            preserved.append({'offset': cursor, 'bytes': offset - cursor, 'sha256': sha(before[cursor:offset])})
        cursor = offset + len(data)
    assert after[cursor:] == before[cursor:]
    if cursor < FLASH_BYTES:
        preserved.append({'offset': cursor, 'bytes': FLASH_BYTES - cursor, 'sha256': sha(before[cursor:])})
    report = {'format': 'iz2s.existing-partitions-update.v1', 'flashBytes': FLASH_BYTES,
              'beforeSha256': sha(before), 'afterSha256': sha(after),
              'partitionTableSha256': sha(before[TABLE_OFFSET:TABLE_OFFSET + TABLE_BYTES]),
              'appBytes': len(app), 'appSlotBytes': slot.size,
              'writes': [{'file': name, 'offset': offset, 'bytes': len(data), 'sha256': sha(data)}
                         for name, offset, data in writes],
              'preservedRanges': preserved, 'partitionTableChanged': False,
              'otaDataChanged': False, 'keysChanged': False, 'deviceWritten': False}
    return report, writes, bytes(after)


def regular(path):
    if path.is_symlink() or not stat.S_ISREG(path.stat().st_mode):
        raise ValueError('Input must be a regular file, not a device or symlink')
    return path.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--backup', required=True, type=Path)
    parser.add_argument('--release', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    validate_release(args.release)
    report, writes, after = prepare_update(regular(args.backup),
        regular(args.release / 'firmware.bin'), regular(args.release / 'payload.bin'))
    args.out.mkdir(mode=0o700)
    for name, data in [('expected-after.bin', after),
                       ('plan.json', (json.dumps(report, indent=2) + '\n').encode())] + [(n,d) for n,_,d in writes]:
        with (args.out / name).open('xb') as target:
            target.write(data)
        (args.out / name).chmod(0o600)
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()

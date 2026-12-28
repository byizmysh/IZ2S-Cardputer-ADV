#!/usr/bin/env python3
"""Inspect an offline 8 MiB Cardputer flash dump without exposing private data.

No device access, writing, repartitioning, or boot selection is performed.
Only partition metadata, app descriptors, hashes, and OTA selector fields are
reported. NVS, filesystem contents, credentials and keys are never decoded.
"""
import argparse
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import stat
import struct
import zlib

FLASH_BYTES = 0x800000
TABLE_OFFSET = 0x8000
TABLE_BYTES = 0x1000
TABLE_DATA_BYTES = 0xc00
ENTRY = struct.Struct('<HBBII16sI')
MD5_PREFIX = b'\xeb\xeb' + b'\xff' * 14
ERASED_ENTRY = b'\xff' * 32


@dataclass(frozen=True)
class Partition:
    label: str
    type: int
    subtype: int
    offset: int
    size: int
    flags: int = 0

    @property
    def end(self):
        return self.offset + self.size

    @property
    def ota_slot(self):
        return self.subtype - 0x10 if self.type == 0 and 0x10 <= self.subtype <= 0x1f else None

    @property
    def protected_reasons(self):
        reasons = []
        names = {'nvs', 'nvs_keys', 'otadata', 'coredump', 'phy_init', 'launcher', 'm5launcher'}
        if self.label.casefold() in names:
            reasons.append('protected-label')
        if self.type == 1 and self.subtype in {0, 1, 2, 3, 4, 5}:
            reasons.append('system-data-subtype')
        if self.type == 0 and self.subtype == 0x20:
            reasons.append('test-app-launcher')
        if self.type == 0 and self.subtype == 0:
            reasons.append('factory-app')
        return reasons


def validate_partitions(partitions, flash_size=FLASH_BYTES):
    if not partitions:
        raise ValueError('Empty partition table')
    labels, ota_slots = set(), set()
    for p in partitions:
        if not isinstance(p, Partition):
            raise ValueError('Expected Partition records')
        try:
            label = p.label.encode('ascii')
        except (AttributeError, UnicodeEncodeError):
            raise ValueError('Partition labels must be printable ASCII') from None
        if not 1 <= len(label) <= 16 or any(c < 32 or c > 126 for c in label):
            raise ValueError('Invalid partition label')
        if p.label in labels:
            raise ValueError('Duplicate partition label: ' + p.label)
        labels.add(p.label)
        if any(not isinstance(value, int) or isinstance(value, bool)
               for value in (p.type, p.subtype, p.offset, p.size, p.flags)):
            raise ValueError('Partition numeric fields must be integers')
        if not 0 <= p.type <= 255 or not 0 <= p.subtype <= 255 or not 0 <= p.flags <= 0xffffffff:
            raise ValueError('Partition type/subtype/flags out of range')
        if p.offset < TABLE_OFFSET + TABLE_BYTES or p.size <= 0 or p.end > flash_size:
            raise ValueError('Partition overlaps boot/table area or exceeds flash: ' + p.label)
        if p.offset % 0x1000 or p.size % 0x1000 or (p.type == 0 and p.offset % 0x10000):
            raise ValueError('Unaligned partition: ' + p.label)
        if p.ota_slot is not None:
            if p.ota_slot in ota_slots:
                raise ValueError('Duplicate OTA subtype')
            ota_slots.add(p.ota_slot)
    previous_end = TABLE_OFFSET + TABLE_BYTES
    for p in sorted(partitions, key=lambda row: row.offset):
        if p.offset < previous_end:
            raise ValueError('Overlapping partitions: ' + p.label)
        previous_end = p.end


def parse_table(data, flash_size=FLASH_BYTES, require_md5=True):
    """Return entries in table order; verify MD5 over preceding entry bytes.

    The final 1 KiB of a 4 KiB sector may hold a secure-boot signature. It is
    preserved by the dump, not decoded or re-created by this helper.
    """
    if len(data) not in (TABLE_DATA_BYTES, TABLE_BYTES):
        raise ValueError('Partition table must be a 3 KiB table or 4 KiB sector')
    entries, md5_seen, ended = [], False, False
    table = data[:TABLE_DATA_BYTES]
    for offset in range(0, TABLE_DATA_BYTES, ENTRY.size):
        raw = table[offset:offset + ENTRY.size]
        if ended:
            if raw != ERASED_ENTRY:
                raise ValueError('Non-erased data after table terminator')
            continue
        if raw == ERASED_ENTRY:
            ended = True
            continue
        if raw[:2] == MD5_PREFIX[:2]:
            if raw[:16] != MD5_PREFIX or raw[16:] != hashlib.md5(table[:offset]).digest():
                raise ValueError('Partition table MD5 mismatch')
            md5_seen, ended = True, True
            continue
        magic, kind, subtype, start, size, label_bytes, flags = ENTRY.unpack(raw)
        if magic != 0x50aa:
            raise ValueError('Invalid partition entry magic')
        label, separator, padding = label_bytes.partition(b'\0')
        if separator and padding.strip(b'\0'):
            raise ValueError('Invalid partition label padding')
        try:
            name = label.decode('ascii')
        except UnicodeDecodeError:
            raise ValueError('Partition label is not ASCII') from None
        entries.append(Partition(name, kind, subtype, start, size, flags))
    if require_md5 and not md5_seen:
        raise ValueError('Partition table MD5 record is missing')
    if not ended:
        raise ValueError('Partition table has no terminator')
    validate_partitions(entries, flash_size)
    return entries


def encode_table(partitions, flash_size=FLASH_BYTES, table_size=TABLE_BYTES):
    """Pure encoder, not a write plan. Never recreates secure-boot signatures."""
    validate_partitions(partitions, flash_size)
    if table_size not in (TABLE_DATA_BYTES, TABLE_BYTES):
        raise ValueError('Invalid table size')
    encoded = b''.join(ENTRY.pack(0x50aa, p.type, p.subtype, p.offset, p.size,
                                 p.label.encode('ascii').ljust(16, b'\0'), p.flags)
                       for p in partitions)
    if len(encoded) + 32 > TABLE_DATA_BYTES:
        raise ValueError('Too many partition entries')
    encoded += MD5_PREFIX + hashlib.md5(encoded).digest()
    return encoded.ljust(table_size, b'\xff')


def inspect_image(data):
    """Bounded ESP image parsing; size excludes secure-boot signature trailers."""
    try:
        if len(data) < 24 or data[0] != 0xe9 or not 1 <= data[1] <= 16 or data[23] not in (0, 1):
            raise ValueError('No supported ESP application image header')
        position, checksum, first_segment = 24, 0xef, None
        for index in range(data[1]):
            if position + 8 > len(data):
                raise ValueError('Truncated segment header')
            _, size = struct.unpack_from('<II', data, position)
            position += 8
            if position + size > len(data):
                raise ValueError('Segment exceeds partition')
            segment = data[position:position + size]
            if index == 0:
                first_segment = segment
            for byte in segment:
                checksum ^= byte
            position += size
        checksum_at = position + 15 - position % 16
        end = checksum_at + 1
        if end > len(data) or data[checksum_at] != checksum:
            raise ValueError('ESP image checksum mismatch')
        digest_ok = None
        if data[23]:
            if end + 32 > len(data) or data[end:end + 32] != hashlib.sha256(data[:end]).digest():
                raise ValueError('ESP image SHA256 mismatch')
            end += 32
            digest_ok = True
        result = {'valid': True, 'chipId': struct.unpack_from('<H', data, 12)[0],
                  'encodedImageBytes': end, 'checksumVerified': True,
                  'appendedSha256Verified': digest_ok,
                  'imageSha256': hashlib.sha256(data[:end]).hexdigest(),
                  'trailingPartitionBytesErased': not data[end:].strip(b'\xff'),
                  'sizeExcludesSignaturesAndPartitionData': True}
        if len(first_segment) >= 256 and struct.unpack_from('<I', first_segment)[0] == 0xabcd5432:
            def field(start, size):
                return first_segment[start:start + size].split(b'\0', 1)[0].decode('utf-8', 'replace')
            result['descriptor'] = {'version': field(16, 32), 'project': field(48, 32),
                                    'idfVersion': field(112, 32)}
        return result
    except ValueError as exc:
        return {'valid': False, 'error': str(exc)}


def inspect_otadata(data, partitions):
    """Report standard ESP-IDF selectors, not a claim about a custom bootloader."""
    slots = {p.ota_slot: p.label for p in partitions if p.ota_slot is not None}
    entries = []
    if len(data) < 0x2000:
        return {'error': 'OTA data needs two 4 KiB sectors', 'bootSelectionVerified': False}
    count = len(slots)
    contiguous = set(slots) == set(range(count))
    for offset in (0, 0x1000):
        raw = data[offset:offset + 32]
        seq = struct.unpack_from('<I', raw)[0]
        state, crc = struct.unpack_from('<II', raw, 24)
        crc_ok = crc == (zlib.crc32(raw[:4], 0xffffffff) & 0xffffffff)
        valid = seq != 0xffffffff and state not in (3, 4) and crc_ok
        row = {'relativeOffset': offset, 'sequence': seq, 'state': state,
               'crcVerified': crc_ok, 'standardSelectorValid': valid}
        if valid and count and contiguous:
            slot = ((seq - 1) & 0xffffffff) % count
            row.update({'slotWithCurrentCount': slot, 'labelWithCurrentCount': slots[slot]})
        entries.append(row)
    valid_indices = [i for i, row in enumerate(entries) if row['standardSelectorValid']]
    selected = max(valid_indices, key=lambda i: entries[i]['sequence']) if valid_indices else None
    return {'otaAppCount': count, 'otaSlotsContiguous': contiguous, 'entries': entries,
            'standardSelectedRecord': selected, 'bootSelectionVerified': False,
            'warning': 'Changing OTA app count changes (ota_seq - 1) % count. Preserve or deliberately update selection; custom Launcher boot behavior is not inferred.'}


def inspect_flash(data, require_md5=True):
    if len(data) != FLASH_BYTES:
        raise ValueError('Expected an exact 8 MiB flash dump')
    table = data[TABLE_OFFSET:TABLE_OFFSET + TABLE_BYTES]
    parts = parse_table(table, require_md5=require_md5)
    inventory, protected = [], []
    for label, offset, size in (('bootloader-area', 0, TABLE_OFFSET),
                                ('partition-table-sector', TABLE_OFFSET, TABLE_BYTES)):
        protected.append({'label': label, 'offset': offset, 'size': size,
                          'sha256': hashlib.sha256(data[offset:offset + size]).hexdigest(),
                          'reason': 'fixed-system-range'})
    for index, p in enumerate(parts):
        content = data[p.offset:p.end]
        row = {'tableIndex': index, 'label': p.label, 'type': p.type, 'subtype': p.subtype,
               'offset': p.offset, 'size': p.size, 'end': p.end, 'flags': p.flags,
               'sha256': hashlib.sha256(content).hexdigest(), 'erased': not content.strip(b'\xff'),
               'protected': bool(p.protected_reasons), 'protectedReasons': p.protected_reasons}
        if p.type == 0:
            row['image'] = inspect_image(content)
        if p.ota_slot is not None:
            row['otaSlot'] = p.ota_slot
        if p.type == 1 and p.subtype == 0:
            row['otaSelection'] = inspect_otadata(content, parts)
        inventory.append(row)
    free, start = [], TABLE_OFFSET + TABLE_BYTES
    for p in sorted(parts, key=lambda row: row.offset):
        if p.offset > start:
            free.append({'offset': start, 'size': p.offset - start,
                         'erased': not data[start:p.offset].strip(b'\xff')})
        start = p.end
    if start < FLASH_BYTES:
        free.append({'offset': start, 'size': FLASH_BYTES - start,
                     'erased': not data[start:].strip(b'\xff')})
    return {'format': 'iz2s.launcher-flash-inventory.v1', 'flashBytes': len(data),
            'sha256': hashlib.sha256(data).hexdigest(), 'partitionTableOffset': TABLE_OFFSET,
            'md5Required': require_md5,
            'md5Verified': any(table[at:at + 16] == MD5_PREFIX for at in range(0, TABLE_DATA_BYTES, 32)),
            'protectedRanges': protected,
            'partitionTableSignatureAreaNonErased': bool(table[TABLE_DATA_BYTES:].strip(b'\xff')),
            'partitions': inventory, 'unallocatedRanges': free,
            'unallocatedBytes': sum(row['size'] for row in free),
            'writePlan': None,
            'notes': ['Unallocated does not mean safe to erase; non-erased gaps may contain data.',
                      'Image size is informational; retain full partitions, signature trailers and data.',
                      'OTA subtypes and selector CRC/sequence must be reviewed before changing app count.']}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dump', type=Path, help='Existing offline flash dump, never a device')
    parser.add_argument('--allow-legacy-no-md5', action='store_true')
    args = parser.parse_args()
    info = args.dump.stat()
    if not stat.S_ISREG(info.st_mode) or info.st_size != FLASH_BYTES:
        parser.error('Input must be a regular 8 MiB dump file; device nodes are refused')
    print(json.dumps(inspect_flash(args.dump.read_bytes(), not args.allow_legacy_no_md5), indent=2))


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError) as exc:
        raise SystemExit(str(exc)) from None

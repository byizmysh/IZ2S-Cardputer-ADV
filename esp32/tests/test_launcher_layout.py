import hashlib
from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from launcher_layout import (Partition, FLASH_BYTES, TABLE_OFFSET, TABLE_BYTES,
                             encode_table, parse_table, inspect_flash, inspect_image, inspect_otadata)


def partitions():
    return [Partition('nvs', 1, 2, 0x9000, 0x5000),
            Partition('otadata', 1, 0, 0xe000, 0x2000),
            Partition('app0', 0, 0x20, 0x10000, 0x150000),
            Partition('coredump', 1, 3, 0x160000, 0x10000),
            Partition('old-app', 0, 0x10, 0x170000, 0x100000)]


def image():
    header = bytearray(24)
    header[0], header[1], header[23] = 0xe9, 1, 1
    struct.pack_into('<H', header, 12, 9)
    descriptor = bytearray(256)
    struct.pack_into('<I', descriptor, 0, 0xabcd5432)
    descriptor[16:20], descriptor[48:52] = b'1.2\0', b'App\0'
    data = bytes(header) + struct.pack('<II', 0x3c000020, len(descriptor)) + descriptor
    checksum = 0xef
    for byte in descriptor:
        checksum ^= byte
    data += bytes(15 - len(data) % 16) + bytes([checksum])
    return data + hashlib.sha256(data).digest()


class LauncherLayoutTests(unittest.TestCase):
    def test_exact_md5_round_trip(self):
        table = encode_table(partitions())
        self.assertEqual(len(table), TABLE_BYTES)
        at = len(partitions()) * 32
        self.assertEqual(table[at:at + 16], b'\xeb\xeb' + b'\xff' * 14)
        self.assertEqual(table[at + 16:at + 32], hashlib.md5(table[:at]).digest())
        self.assertEqual(encode_table(parse_table(table)), table)

    def test_corrupt_md5_and_missing_md5_fail(self):
        table = bytearray(encode_table(partitions()))
        table[32 * len(partitions()) + 31] ^= 1
        with self.assertRaisesRegex(ValueError, 'MD5 mismatch'):
            parse_table(table)
        table[32 * len(partitions()):32 * (len(partitions()) + 1)] = b'\xff' * 32
        with self.assertRaisesRegex(ValueError, 'MD5 record is missing'):
            parse_table(table)
        self.assertEqual(parse_table(table, require_md5=False), partitions())

    def test_duplicate_overlapping_unaligned_and_outside_entries_fail(self):
        invalid = [Partition('nvs', 1, 0x40, 0x300000, 0x1000),
                   Partition('overlap', 1, 0x40, 0x20000, 0x1000),
                   Partition('unaligned', 0, 0x11, 0x271000, 0x1000),
                   Partition('outside', 1, 0x40, FLASH_BYTES, 0x1000),
                   Partition('boot', 1, 0x40, 0x8000, 0x1000),
                   Partition('duplicate-ota', 0, 0x10, 0x300000, 0x10000)]
        for part in invalid:
            with self.subTest(label=part.label), self.assertRaises(ValueError):
                encode_table(partitions() + [part])

    def test_protection_uses_both_labels_and_subtypes(self):
        self.assertTrue(Partition('renamed-system', 1, 2, 0x9000, 0x3000).protected_reasons)
        self.assertTrue(Partition('NVS', 1, 0x40, 0x9000, 0x3000).protected_reasons)
        self.assertTrue(Partition('arbitrary-launcher', 0, 0x20, 0x10000, 0x10000).protected_reasons)
        self.assertTrue(Partition('M5Launcher', 0, 0x10, 0x10000, 0x10000).protected_reasons)
        self.assertFalse(Partition('ordinary-app', 0, 0x10, 0x10000, 0x10000).protected_reasons)

    def test_inventory_hashes_private_data_without_exposing_it(self):
        dump = bytearray(b'\xff' * FLASH_BYTES)
        dump[TABLE_OFFSET:TABLE_OFFSET + TABLE_BYTES] = encode_table(partitions())
        private_marker = b'PRIVATE_NVS_CONTENT_NEVER_PRINT'
        dump[0x9000:0x9000 + len(private_marker)] = private_marker
        report = inspect_flash(dump)
        self.assertNotIn(private_marker.decode(), str(report))
        self.assertEqual(report['partitions'][0]['sha256'], hashlib.sha256(dump[0x9000:0xe000]).hexdigest())
        self.assertEqual(report['protectedRanges'][0]['offset'], 0)
        self.assertEqual(report['unallocatedRanges'], [{'offset': 0x270000, 'size': 0x590000, 'erased': True}])
        self.assertIsNone(report['writePlan'])
        with self.assertRaises(ValueError):
            inspect_flash(dump[:-1])

    def test_image_extent_descriptor_and_checksums(self):
        data = image()
        result = inspect_image(data + b'\xff' * 64)
        self.assertTrue(result['valid'])
        self.assertEqual(result['encodedImageBytes'], len(data))
        self.assertEqual(result['descriptor']['project'], 'App')
        self.assertTrue(result['trailingPartitionBytesErased'])
        damaged = bytearray(data)
        damaged[-1] ^= 1
        self.assertFalse(inspect_image(damaged)['valid'])
        self.assertFalse(inspect_image(data[:40])['valid'])
        self.assertFalse(inspect_image(data + b'not-padding')['trailingPartitionBytesErased'])

    def test_ota_count_change_and_crc_are_reported_without_selecting_boot(self):
        data = bytearray(b'\xff' * 0x2000)
        for at in (0, 0x1000):
            struct.pack_into('<I', data, at, 58)
            struct.pack_into('<I', data, at + 28, zlib.crc32(data[at:at + 4], 0xffffffff))
        apps = [Partition('app' + str(i), 0, 0x10 + i, 0x10000 + i * 0x10000, 0x10000) for i in range(4)]
        report = inspect_otadata(data, apps)
        self.assertEqual(report['entries'][0]['slotWithCurrentCount'], 1)
        self.assertEqual(inspect_otadata(data, apps[:3])['entries'][0]['slotWithCurrentCount'], 0)
        self.assertFalse(report['bootSelectionVerified'])
        data[28] ^= 1
        self.assertFalse(inspect_otadata(data, apps)['entries'][0]['crcVerified'])
        self.assertNotIn('slotWithCurrentCount', inspect_otadata(data, apps[1:])['entries'][1])


if __name__ == '__main__':
    unittest.main()

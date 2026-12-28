import hashlib
from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from launcher_layout import Partition, encode_table
from update_plan import prepare_update
from flash_fixtures import make_flash, make_image, make_payload


def image(size=256):
    data = bytearray(make_image(size))
    data[32 + 48:32 + 80] = b'iz2s-esp32'.ljust(32, b'\0')
    checksum = 0xef
    for value in data[32:32 + size]:
        checksum ^= value
    data[-33] = checksum
    data[-32:] = hashlib.sha256(data[:-32]).digest()
    return bytes(data)


class UpdatePlanTests(unittest.TestCase):
    def setUp(self):
        self.parts = [Partition('nvs',1,2,0x9000,0x5000), Partition('otadata',1,0,0xe000,0x2000),
            Partition('app0',0,0x20,0x10000,0x150000), Partition('yaosre',0,0x10,0x170000,0xf0000),
            Partition('wifip1',0,0x11,0x260000,0x200000), Partition('auditres',1,0x40,0x460000,0xb0000),
            Partition('IZ2S-CIV7',0,0x12,0x510000,0xd0000),
            Partition('iz2s_payload',1,0x40,0x5e0000,0x200000),
            Partition('iz2s_keys',1,0x40,0x7e0000,0x1000)]
        self.before = bytearray(make_flash(self.parts,sequence=60))
        old = image()
        self.before[0x510000:0x510000+len(old)] = old
        self.payload = make_payload()

    def test_only_app_payload_change_and_all_other_bytes_preserved(self):
        report,writes,after=prepare_update(bytes(self.before),image(1024),self.payload)
        self.assertEqual([(n,o) for n,o,_ in writes],[('application-slot.bin',0x510000),('payload.bin',0x5e0000)])
        self.assertEqual(after[:0x510000],self.before[:0x510000])
        self.assertEqual(after[0x7e0000:],self.before[0x7e0000:])
        self.assertFalse(report['otaDataChanged'])
        self.assertEqual(report['afterSha256'],hashlib.sha256(after).hexdigest())

    def test_unchanged_payload_not_written(self):
        self.before[0x5e0000:0x7e0000]=self.payload
        _,writes,_=prepare_update(bytes(self.before),image(1024),self.payload)
        self.assertEqual([n for n,_,_ in writes],['application-slot.bin'])

    def test_oversized_app_refused(self):
        with self.assertRaisesRegex(ValueError,'exceeds'):
            prepare_update(bytes(self.before),image(0xd0000),self.payload)

    def test_unknown_installed_app_and_corrupt_backup_refused(self):
        self.before[0x510000]=0
        with self.assertRaisesRegex(ValueError,'Existing app'):
            prepare_update(bytes(self.before),image(),self.payload)
        with self.assertRaisesRegex(ValueError,'complete'):
            prepare_update(bytes(self.before[:-1]),image(),self.payload)

    def test_renamed_or_wrong_payload_partition_refused(self):
        self.parts[-2]=Partition('storage',1,0x40,0x5e0000,0x200000)
        self.before[0x8000:0x9000]=encode_table(self.parts)
        with self.assertRaisesRegex(ValueError,'dedicated'):
            prepare_update(bytes(self.before),image(),self.payload)

if __name__ == '__main__':
    unittest.main()

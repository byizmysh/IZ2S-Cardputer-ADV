import base64
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib

TOOLS = Path(__file__).resolve().parents[1] / 'tools'
sys.path.insert(0, str(TOOLS))
from flash import (KEY_NAMES, REQUIREMENTS, key_blob, validate_release,
                   validate_application, validate_payload)
from layout import ESP32, load_board, generated
from package import package, validated_kit


def sha(data):
    return hashlib.sha256(data).hexdigest()


def application():
    header = bytearray(24)
    header[0:2] = b'\xe9\x01'
    struct.pack_into('<H', header, 12, 9)
    header[23] = 1
    segment = bytearray(256)
    struct.pack_into('<I', segment, 0, 0xabcd5432)
    segment[48:58] = b'iz2s-esp32'
    checksum = 0xef
    for byte in segment:
        checksum ^= byte
    data = header + struct.pack('<II', 0x3c000020, len(segment)) + segment
    data.extend(bytes(15 - len(data) % 16))
    data.append(checksum)
    return bytes(data) + hashlib.sha256(data).digest()


def payload():
    data = bytearray(b'\xff' * 0x200000)
    for offset, raw in ((0, b'synthetic save template'), (0x180000, b'synthetic installer')):
        encoded = base64.b64encode(raw)
        struct.pack_into('<I', data, offset, len(encoded))
        data[offset + 4:offset + 4 + len(encoded)] = encoded
    data[-64:] = struct.pack('<8sII32s16s', b'IZ2SPAY1', 1, len(data),
                            hashlib.sha256(data[:-64]).digest(), bytes(16))
    return bytes(data)


def checksums(directory):
    entries = [(p.relative_to(directory).as_posix(), p.read_bytes())
               for p in directory.rglob('*') if p.is_file() and p != directory / 'SHA256SUMS.txt']
    (directory / 'SHA256SUMS.txt').write_text(''.join(sha(data) + '  ' + name + '\n'
                                                  for name, data in sorted(entries)))


def release(directory):
    entries = [('firmware.bin', 'application', application()), ('payload.bin', 'payload', payload())]
    files = []
    for name, role, data in entries:
        (directory / name).write_bytes(data)
        files.append({'file': name, 'role': role, 'bytes': len(data), 'sha256': sha(data)})
    manifest = {'format': 'iz2s.esp32.package.v2', 'board': 'cardputer-adv', 'chip': 'esp32s3',
                'flashBytes': 0x800000, 'version': '0.7.0-OriginalLoader',
                'deployment': 'preserve-existing-M5Launcher', 'requiresDeviceSpecificPlan': True,
                'cardputerSdRequired': False, 'keysIncluded': False, 'hardwareValidated': False,
                'bootRevision': 'test-boot', 'requirements': REQUIREMENTS, 'files': files}
    (directory / 'package-manifest.json').write_text(json.dumps(manifest))
    checksums(directory)
    return manifest


def bundle(directory):
    kit = directory / 'switch-sd'
    kit.mkdir()
    contents = {'INSTALL.txt': b'test instructions', 'IZ2SCIV.Civ7Save': b'test save',
                'iz2sciv-core-sd.zip': b'test runtime archive', 'SHA256SUMS.txt': b'test inventory'}
    compatibility = {'format': 'iz2s.install-kit.v1', 'saveBootRevision': 'test-boot',
                     'runtimeFingerprint': sha((ESP32.parent / 'engines/iz2sciv-core/load-game-runtime/package-manifest.json').read_bytes()),
                     'files': {name: {'bytes': len(data), 'sha256': sha(data)}
                               for name, data in contents.items() if name != 'SHA256SUMS.txt'}}
    contents['compatibility.json'] = json.dumps(compatibility).encode()
    for name, data in contents.items():
        (kit / name).write_bytes(data)
    data = payload()
    (directory / 'storage.bin').write_bytes(data)
    manifest = {'format': 'iz2s.esp32.bundle.v2', 'board': 'cardputer-adv', 'version': '0.7.0',
                'storageFormat': 'iz2s.flash-payload.v1', 'cardputerSdRequired': False,
                'baselineCommit': 'test', 'bootRevision': 'test-boot',
                'layoutSha256': sha((ESP32 / 'board.json').read_bytes()),
                'blobs': validate_payload(data),
                'storage': {'file': 'storage.bin', 'bytes': len(data), 'sha256': sha(data)},
                'compatibility': 'switch-sd/compatibility.json',
                'sdKit': {name: {'bytes': len(data), 'sha256': sha(data)} for name, data in contents.items()},
                'keysIncluded': False, 'hardwareValidated': False}
    (directory / 'bundle.json').write_text(json.dumps(manifest))
    return manifest


class ToolsTests(unittest.TestCase):
    def test_package_rejects_extra_files_and_modified_sd_archives(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp)
            manifest = bundle(source)
            kit = source / 'switch-sd'
            (kit / 'prod.keys').write_text('synthetic test marker, not keys')
            with self.assertRaisesRegex(ValueError, 'Unexpected SD kit files'):
                validated_kit(source, manifest)
            (kit / 'prod.keys').unlink()
            (kit / 'iz2sciv-core-sd.zip').write_bytes(b'damaged')
            with self.assertRaisesRegex(ValueError, 'checksum mismatch'):
                validated_kit(source, manifest)

    def test_generated_layout_is_current(self):
        for path, content in generated(load_board()).items():
            self.assertEqual(path.read_text(), content)

    def test_rejects_overlapping_partitions(self):
        board = load_board()
        board['partitions'][2]['offset'] = 0x9000
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'board.json'
            path.write_text(json.dumps(board))
            with self.assertRaises(ValueError):
                load_board(path)

    def test_keys_are_encoded_with_crc_without_extra_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'synthetic.keys'
            path.write_text('\n'.join(f'{name} = ' + '00' * 16 for name in KEY_NAMES) + '\nunrelated = ff\n')
            blob = key_blob(path)
            self.assertEqual(len(blob), 76)
            self.assertEqual(blob[:8], b'CIVK\x01\x00\x00\x00')
            self.assertEqual(struct.unpack('<I', blob[-4:])[0], zlib.crc32(blob[:-4]))
            path.write_text('master_key_00 = 00\n')
            with self.assertRaises(ValueError):
                key_blob(path)

    def test_release_rejects_physical_offsets(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            manifest = release(directory)
            self.assertTrue(validate_release(directory)['requiresDeviceSpecificPlan'])
            manifest['files'][0]['offset'] = 0x10000
            (directory / 'package-manifest.json').write_text(json.dumps(manifest))
            checksums(directory)
            with self.assertRaisesRegex(ValueError, 'physical offsets'):
                validate_release(directory)
            del manifest['files'][0]['offset']
            manifest['keysOffset'] = 0x610000
            (directory / 'package-manifest.json').write_text(json.dumps(manifest))
            checksums(directory)
            with self.assertRaisesRegex(ValueError, 'fixed flash offsets'):
                validate_release(directory)

    def test_release_rejects_corruption_and_private_or_system_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            release(directory)
            (directory / 'firmware.bin').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'checksum inventory'):
                validate_release(directory)
            release(directory)
            for name in ('keys.bin', 'prod.keys', 'bootloader.bin', 'partition-table.bin', 'plan.json'):
                (directory / name).write_bytes(b'synthetic test marker')
                checksums(directory)
                with self.assertRaisesRegex(ValueError, 'Unexpected package contents'):
                    validate_release(directory)
                (directory / name).unlink()
            checksums(directory)
            (directory / 'licenses').mkdir()
            (directory / 'licenses/keys.bin').write_bytes(b'synthetic marker')
            checksums(directory)
            with self.assertRaisesRegex(ValueError, 'Private keys'):
                validate_release(directory)

    def test_image_and_payload_internal_checksums(self):
        validate_application(application())
        broken = bytearray(application())
        broken[12] = 0
        with self.assertRaises(ValueError):
            validate_application(broken)
        with self.assertRaises(ValueError):
            validate_application(application() + b'\xff')
        validate_payload(payload())
        broken = bytearray(payload())
        broken[700] ^= 1
        with self.assertRaisesRegex(ValueError, 'footer'):
            validate_payload(broken)
        broken = bytearray(payload())
        broken[-1] = 1
        with self.assertRaisesRegex(ValueError, 'footer'):
            validate_payload(broken)

    def test_full_device_cli_is_removed(self):
        for option in (['--flash'], ['--port', 'never-open'], ['--keys', 'never-read']):
            result = subprocess.run([sys.executable, str(TOOLS / 'flash.py'), 'not-a-package', *option],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertIn('unrecognized arguments', result.stderr)

    def test_package_is_app_only_and_honors_build_record(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build, source, out = root / 'build', root / 'bundle', root / 'release'
            build.mkdir()
            source.mkdir()
            (build / 'iz2s-esp32.bin').write_bytes(application())
            (build / 'keys.bin').write_bytes(b'must never be copied')
            (build / 'bootloader.bin').write_bytes(b'must never be copied')
            bundle(source)
            record = {'format': 'iz2s.esp32.build.v1', 'idfVersion': 'ESP-IDF v6.1',
                      'sources': {}, 'images': {}, 'privateExtra': 'must never be copied'}
            with patch('package.verify_record', return_value=record) as verify, \
                 patch('package.verify_original_bundle') as original:
                result = package(build, source, out)
                verify.assert_called_once_with(build)
                original.assert_called_once()
            self.assertEqual(result['format'], 'iz2s.esp32.package.v2')
            self.assertEqual(validate_release(out), result)
            self.assertFalse(any((out / name).exists() for name in
                                 ('keys.bin', 'bootloader.bin', 'partition-table.bin', 'board.json', 'flash-manifest.json')))
            self.assertNotIn('privateExtra', json.loads((out / 'build-record.json').read_text()))
            with patch('package.verify_record', side_effect=ValueError('stale build')):
                with self.assertRaisesRegex(ValueError, 'stale build'):
                    package(build, source, root / 'rejected')
            self.assertFalse((root / 'rejected').exists())


if __name__ == '__main__':
    unittest.main()

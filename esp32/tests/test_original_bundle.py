import base64
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import zlib
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from original_bundle import BASELINE, verify_original_bundle


def identity(data):
    return {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}


class OriginalBundleTests(unittest.TestCase):
    def test_decodes_actual_payload_image_and_rejects_each_changed_artifact(self):
        standalone = b'original standalone test fixture'
        stage = b'eval(str(inflate(B64("' + base64.b64encode(zlib.compress(standalone, wbits=-15)) + b'"))));'
        installer = ('window.__cfsPersistInstaller.offer(' + json.dumps({'stage': stage.decode()}) + ');').encode()
        blobs = {'standalone': standalone, 'stage': stage, 'installer': installer,
                 'template': b'original template fixture', 'save': b'original save fixture'}
        manifest = {'baselineCommit': BASELINE, 'blobs': {'template': {'offset': 0}, 'installer': {'offset': 1024}}}
        storage = bytearray(b'\xff' * 4096)
        for name in ('template', 'installer'):
            offset = manifest['blobs'][name]['offset']
            encoded = base64.b64encode(blobs[name])
            struct.pack_into('<I', storage, offset, len(encoded))
            storage[offset + 4:offset + 4 + len(encoded)] = encoded
        with tempfile.TemporaryDirectory() as tmp:
            reference = Path(tmp) / 'reference.json'
            expected = {'baselineCommit': BASELINE, **{name: identity(data) for name, data in blobs.items()}}
            reference.write_text(json.dumps(expected))
            with patch('original_bundle.REFERENCE', reference):
                result = verify_original_bundle(storage, manifest, {'IZ2SCIV.Civ7Save': blobs['save']})
                self.assertEqual(len(result), 5)
                for name in blobs:
                    broken = {**expected, name: identity(b'other bytes')}
                    reference.write_text(json.dumps(broken))
                    with self.assertRaisesRegex(ValueError, 'baseline mismatch: ' + name):
                        verify_original_bundle(storage, manifest, {'IZ2SCIV.Civ7Save': blobs['save']})
                reference.write_text(json.dumps(expected))
                with self.assertRaisesRegex(ValueError, 'baseline revision differs'):
                    verify_original_bundle(storage, {**manifest, 'baselineCommit': 'other'}, {'IZ2SCIV.Civ7Save': blobs['save']})

"""Reject non-PC saves/bootstrap in a release even if its own inventory matches."""
import base64
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import zlib

REFERENCE = Path(__file__).resolve().parents[1] / 'original-070.json'
BASELINE = 'iz2s-0.7.0-stock-kaihen-20261219.1-console2'


def verify_original_bundle(storage, manifest, sd_files):
    expected = json.loads(REFERENCE.read_text())
    if expected['baselineCommit'] != BASELINE or manifest['baselineCommit'] != BASELINE:
        raise ValueError('Original PC 0.7.0 baseline revision differs')
    blobs = {}
    for name in ('template', 'installer'):
        offset = manifest['blobs'][name]['offset']
        length, = struct.unpack_from('<I', storage, offset)
        blobs[name] = base64.b64decode(storage[offset + 4:offset + 4 + length], validate=True)
    # esbuild can emit either a string or a template literal. Parse as syntax
    # with Acorn, never eval bootstrap/native code while packaging on the PC.
    parsed = subprocess.run(['node', str(Path(__file__).with_name('verify-original.mjs')),
                             '--bootstrap-stage'], input=blobs['installer'], capture_output=True)
    if parsed.returncode:
        raise ValueError('Original installer stage could not be parsed')
    blobs['stage'] = parsed.stdout
    encoded = re.search(rb'B64\("([A-Za-z0-9+/=]+)"\)', blobs['stage'])
    if not encoded:
        raise ValueError('Original stage decoder missing')
    blobs['standalone'] = zlib.decompress(base64.b64decode(encoded[1], validate=True), -15)
    blobs['save'] = sd_files['IZ2SCIV.Civ7Save']
    for name, data in blobs.items():
        actual = {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
        if actual != expected[name]:
            raise ValueError('PC 0.7.0 baseline mismatch: ' + name)
    return {name: expected[name] for name in blobs}

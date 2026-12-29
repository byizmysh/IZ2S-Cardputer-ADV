#!/usr/bin/env python3
"""Assemble a key-free app/payload package that preserves M5Launcher."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

from flash import REQUIREMENTS, validate_release, validate_application, validate_payload
from layout import ESP32, load_board
from build_record import verify_record
from original_bundle import verify_original_bundle


def sha(data):
    return hashlib.sha256(data).hexdigest()


def validated_kit(bundle, manifest):
    expected = {'INSTALL.txt', 'IZ2SCIV.Civ7Save', 'SHA256SUMS.txt', 'compatibility.json', 'iz2sciv-core-sd.zip'}
    directory = bundle / 'switch-sd'
    if directory.is_symlink() or set(manifest.get('sdKit', {})) != expected or {p.name for p in directory.iterdir()} != expected:
        raise ValueError('Unexpected SD kit files; recreate the bundle')
    files = {}
    for name in sorted(expected):
        source = directory / name
        if source.is_symlink() or not source.is_file():
            raise ValueError('SD kit contains a non-regular file')
        data = source.read_bytes()
        record = manifest['sdKit'][name]
        if len(data) != record['bytes'] or sha(data) != record['sha256']:
            raise ValueError('SD kit checksum mismatch: ' + name)
        files[name] = data
    compatibility = json.loads(files['compatibility.json'])
    if compatibility.get('format') != 'iz2s.install-kit.v1' or compatibility.get('saveBootRevision') != manifest['bootRevision']:
        raise ValueError('SD kit boot revision differs from the storage bundle')
    if set(compatibility['files']) != expected - {'compatibility.json', 'SHA256SUMS.txt'}:
        raise ValueError('Invalid SD kit compatibility inventory')
    for name, record in compatibility['files'].items():
        if len(files[name]) != record['bytes'] or sha(files[name]) != record['sha256']:
            raise ValueError('SD kit differs from its compatibility inventory')
    runtime = ESP32.parent / 'engines/iz2sciv-core/load-game-runtime/package-manifest.json'
    if compatibility['runtimeFingerprint'] != sha(runtime.read_bytes()):
        raise ValueError('SD kit is not paired with this IZ2S runtime')
    return files


def regular_bytes(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError('Package source is not a regular file: ' + str(path))
    return path.read_bytes()


def package(build, bundle, output):
    board = load_board()
    record = verify_record(build)
    manifest = json.loads(regular_bytes(bundle / 'bundle.json'))
    bundle_fields = {'format', 'board', 'version', 'storageFormat', 'cardputerSdRequired',
                     'baselineCommit', 'bootRevision', 'layoutSha256', 'blobs', 'storage',
                     'compatibility', 'sdKit', 'keysIncluded', 'hardwareValidated'}
    if (set(manifest) != bundle_fields or manifest.get('format') != 'iz2s.esp32.bundle.v2'
            or manifest.get('board') != board['id'] or manifest.get('version') != '0.7.1'
            or manifest.get('keysIncluded') is not False or manifest.get('cardputerSdRequired') is not False
            or manifest.get('storageFormat') != 'iz2s.flash-payload.v1'
            or manifest.get('compatibility') != 'switch-sd/compatibility.json'):
        raise ValueError('Not a key-free IZ2S ADV 0.7.1 compact flash bundle')
    if manifest['layoutSha256'] != sha((ESP32 / 'board.json').read_bytes()):
        raise ValueError('Bundle was built for a different payload layout')
    storage = regular_bytes(bundle / 'storage.bin')
    if manifest['storage'] != {'file': 'storage.bin', 'bytes': len(storage), 'sha256': sha(storage)}:
        raise ValueError('Storage bundle is damaged')
    if manifest['blobs'] != validate_payload(storage):
        raise ValueError('Payload blobs differ from their build inventory')
    app = regular_bytes(build / 'iz2s-esp32.bin')
    validate_application(app)
    sd_files = validated_kit(bundle, manifest)
    verify_original_bundle(storage, manifest, sd_files)
    # Copy an explicit allowlist into a new staging directory. Never copy a
    # build tree, private planner directory, partition table, or key file.
    contents = {'firmware.bin': app, 'payload.bin': storage,
                'flash.py': regular_bytes(ESP32 / 'tools/flash.py'),
                'README.md': regular_bytes(ESP32 / 'README.md')}
    contents['bundle.json'] = (json.dumps(manifest, indent=2) + '\n').encode()
    public_record = {key: record[key] for key in ('format', 'idfVersion', 'sources', 'images')}
    contents['build-record.json'] = (json.dumps(public_record, indent=2) + '\n').encode()
    for name, data in sd_files.items():
        contents['switch-sd/' + name] = data
    license_sources = [(path, path.name) for path in
                       (ESP32 / 'firmware/components/iz2s_installer').glob('LICENSE*.txt')]
    upstream = ESP32 / 'upstream/civ-autoloader'
    license_sources += [(upstream / 'LICENSE', 'Civ-Autoloader-MIT.txt'),
                        (upstream / 'THIRD_PARTY_NOTICES.md', 'Civ-Autoloader-NOTICES.md'),
                        (upstream / 'packages/userland/civswitch/LICENSE', 'CivSwitch-MIT.txt'),
                        (ESP32.parent / 'engines/iz2sciv-core/LICENSE', 'IZ2SCiv-MIT.txt'),
                        (ESP32.parent / 'engines/iz2sciv-core/connection/LICENSES/Gezine-MIT.txt', 'OriginalLoader-Gezine-MIT.txt'),
                        (ESP32 / 'THIRD_PARTY_NOTICES.md', 'IZ2S-ESP32-NOTICES.md')]
    for source, name in license_sources:
        contents['licenses/' + name] = regular_bytes(source)
    release = {'format': 'iz2s.esp32.package.v2', 'board': board['id'], 'chip': board['chip'],
               'flashBytes': board['flashBytes'], 'version': '0.7.1-OriginalLoader',
               'deployment': 'preserve-existing-M5Launcher', 'requiresDeviceSpecificPlan': True,
               'cardputerSdRequired': False, 'keysIncluded': False, 'hardwareValidated': False,
               'bootRevision': manifest['bootRevision'], 'requirements': REQUIREMENTS,
               'files': [{'file': name, 'role': role, 'bytes': len(contents[name]),
                          'sha256': sha(contents[name])}
                         for name, role in (('firmware.bin', 'application'), ('payload.bin', 'payload'))]}
    contents['package-manifest.json'] = (json.dumps(release, indent=2) + '\n').encode()
    if output.exists() or output.is_symlink():
        raise ValueError('Output already exists; choose a new package directory')
    with tempfile.TemporaryDirectory(prefix='.iz2s-package-', dir=output.parent) as tmp:
        staging = Path(tmp) / 'release'
        staging.mkdir()
        for name, data in contents.items():
            target = staging / name
            target.parent.mkdir(exist_ok=True)
            target.write_bytes(data)
        (staging / 'SHA256SUMS.txt').write_text(''.join(
            sha(data) + '  ' + name + '\n' for name, data in sorted(contents.items())))
        validate_release(staging)
        staging.rename(output)
    print(output)
    return release


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--bundle', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    package(args.build.resolve(), args.bundle.resolve(), args.out.resolve())


if __name__ == '__main__':
    main()

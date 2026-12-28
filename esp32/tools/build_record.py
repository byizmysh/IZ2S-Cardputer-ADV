"""Bind packaged firmware to the sources and images of a successful build."""
import hashlib
import json
import os
from pathlib import Path

ESP32 = Path(__file__).resolve().parents[1]
IMAGES = ('iz2s-esp32.bin', 'bootloader/bootloader.bin', 'partition_table/partition-table.bin')


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def source_hashes(root=ESP32):
    result = {name: sha(root / name) for name in ('board.json', 'original-070.json')}
    for name in ('tools/build.py', 'tools/original_loader.py', 'tools/build_record.py',
                 '../engines/iz2sciv-core/connection/payloads/core.js',
                 '../engines/iz2sciv-core/connection/compress.js',
                 '../engines/iz2sciv-core/connection/original-loader.cjs',
                 '../engines/iz2sciv-core/tools/persist-build.mjs',
                 '../engines/iz2sciv-core/tools/persist-install.mjs',
                 '../engines/iz2sciv-core/tools/bundle.mjs',
                 '../engines/iz2sciv-core/tools/iz2s-runtime.mjs',
                 '../engines/iz2sciv-core/tools/console-theme.cjs',
                 '../engines/iz2sciv-core/src/core/console-frame.cjs',
                 '../engines/iz2sciv-core/persist/save-codec.js',
                 '../engines/iz2sciv-core/persist/save_template.bin',
                 '../engines/iz2sciv-core/boot-revision.json',
                 '../engines/iz2sciv-core/load-game-runtime/package-manifest.json'):
        result[name] = sha(root / name)
    for parent in ('firmware', 'upstream'):
        for directory, folders, names in os.walk(root / parent):
            folders[:] = [name for name in folders if name not in {'build', 'node_modules', '__pycache__', '.git'}]
            for name in sorted(names):
                path = Path(directory) / name
                if path.suffix not in {'.c', '.h', '.cpp', '.py', '.js', '.mjs', '.cjs', '.json', '.txt', '.csv', '.defaults', '.cmake'}:
                    continue
                result[path.relative_to(root).as_posix()] = sha(path)
    return dict(sorted(result.items()))


def write_record(build, idf_version):
    record = {'format': 'iz2s.esp32.build.v1', 'idfVersion': idf_version,
              'sources': source_hashes(), 'images': {name: sha(build / name) for name in IMAGES}}
    target = build / 'iz2s-build-record.json'
    target.write_text(json.dumps(record, indent=2) + '\n')
    return record


def verify_record(build):
    record = json.loads((build / 'iz2s-build-record.json').read_text())
    if record.get('format') != 'iz2s.esp32.build.v1' or record.get('sources') != source_hashes():
        raise ValueError('Firmware sources changed after the build; rerun esp32/tools/build.py')
    if record.get('images') != {name: sha(build / name) for name in IMAGES}:
        raise ValueError('Firmware images differ from the successful build')
    return record

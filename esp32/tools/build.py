#!/usr/bin/env python3
"""Build Cardputer ADV firmware with an activated ESP-IDF 6.1 environment."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
from build_record import write_record

ESP32 = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=ESP32 / 'build')
    args = parser.parse_args()
    args.build_dir = args.build_dir.resolve()
    args.build_dir.mkdir(parents=True, exist_ok=True)
    idf_path = os.environ.get('IDF_PATH')
    if not idf_path:
        parser.error('Activate ESP-IDF 6.1 first: source /path/to/esp-idf/export.sh')
    idf = Path(idf_path) / 'tools/idf.py'
    version = subprocess.check_output([sys.executable, str(idf), '--version'], text=True).strip()
    if not re.search(r'^ESP-IDF v6\.1(?:[.-]|$)', version, re.MULTILINE):
        parser.error('The pinned LDN transport requires ESP-IDF 6.1; found ' + version)
    subprocess.run([sys.executable, str(ESP32 / 'tools/layout.py'), '--check'], check=True)
    subprocess.run([sys.executable, str(ESP32 / 'tools/original_loader.py')], check=True)
    subprocess.run([sys.executable, str(idf), '-C', str(ESP32 / 'firmware'),
                    '-B', str(args.build_dir),
                    '-D', 'SDKCONFIG=' + str(args.build_dir / 'sdkconfig'), 'build'], check=True)
    write_record(args.build_dir.resolve(), version)


if __name__ == '__main__':
    main()

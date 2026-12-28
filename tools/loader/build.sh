#!/bin/sh
# Build self-contained IZ2S ADV loaders. Requires Go 1.22+ and the firmware
# and payload at the repository root.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

if [ ! -f firmware.bin ] || [ ! -f payload.bin ]; then
  echo "Build firmware.bin and payload.bin first (esp32/tools/build.py)." >&2
  exit 1
fi
if [ ! -f tools/loader/assets/esptool-js.js ]; then
  echo "tools/loader/assets/esptool-js.js is missing. Install esptool-js and copy bundle.js." >&2
  exit 1
fi

cp -f firmware.bin tools/loader/assets/firmware.bin
cp -f payload.bin tools/loader/assets/payload.bin

OUT="$ROOT/dist/loaders"
rm -rf "$OUT"
mkdir -p "$OUT/linux-x64" "$OUT/linux-arm64" "$OUT/windows-x64" "$OUT/macos"

build() {
  os=$1; arch=$2; output=$3
  (cd tools/loader && GOOS="$os" GOARCH="$arch" CGO_ENABLED=0 \
    go build -trimpath -ldflags="-s -w" -o "$output" .)
}

echo "Building Linux x64..."
build linux amd64 "$OUT/linux-x64/iz2s-adv-loader"
echo "Building Linux arm64..."
build linux arm64 "$OUT/linux-arm64/iz2s-adv-loader"
echo "Building Windows x64..."
build windows amd64 "$OUT/windows-x64/IZ2S-ADV-Loader.exe"
echo "Building macOS..."
build darwin amd64 "$OUT/macos/iz2s-adv-loader-amd64"
build darwin arm64 "$OUT/macos/iz2s-adv-loader-arm64"
if command -v llvm-lipo >/dev/null 2>&1; then
  llvm-lipo -create -output "$OUT/macos/iz2s-adv-loader" \
    "$OUT/macos/iz2s-adv-loader-amd64" "$OUT/macos/iz2s-adv-loader-arm64"
elif command -v lipo >/dev/null 2>&1; then
  lipo -create -output "$OUT/macos/iz2s-adv-loader" \
    "$OUT/macos/iz2s-adv-loader-amd64" "$OUT/macos/iz2s-adv-loader-arm64"
else
  cp "$OUT/macos/iz2s-adv-loader-amd64" "$OUT/macos/iz2s-adv-loader"
fi
rm -f "$OUT/macos/iz2s-adv-loader-amd64" "$OUT/macos/iz2s-adv-loader-arm64"
chmod +x "$OUT/linux-x64/iz2s-adv-loader" "$OUT/linux-arm64/iz2s-adv-loader" "$OUT/macos/iz2s-adv-loader"

for dir in linux-x64 linux-arm64 windows-x64 macos; do
  cp tools/loader/LOADER-README.txt "$OUT/$dir/README.txt"
  cp -R tools/loader/licenses "$OUT/$dir/licenses"
done

echo "Creating ZIP archives..."
python3 - "$OUT" <<'PY'
import stat
import sys
import zipfile
from pathlib import Path

out = Path(sys.argv[1])
platforms = [
    ('linux-x64', 'IZ2S-ADV-Loader-Linux-x64.zip'),
    ('linux-arm64', 'IZ2S-ADV-Loader-Linux-arm64.zip'),
    ('windows-x64', 'IZ2S-ADV-Loader-Windows-x64.zip'),
    ('macos', 'IZ2S-ADV-Loader-macOS.zip'),
]
for folder, archive in platforms:
    source = out / folder
    target = out / archive
    with zipfile.ZipFile(target, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        info = zipfile.ZipInfo(folder + '/', date_time=(2026, 12, 28, 0, 0, 0))
        info.create_system = 3
        info.external_attr = (stat.S_IFDIR | 0o755) << 16
        info.compress_type = zipfile.ZIP_STORED
        z.writestr(info, b'')
        for path in sorted(source.rglob('*')):
            rel = path.relative_to(source).as_posix() + ('/' if path.is_dir() else '')
            if path.is_dir():
                info = zipfile.ZipInfo(folder + '/' + rel, date_time=(2026, 12, 28, 0, 0, 0))
                info.create_system = 3
                info.external_attr = (stat.S_IFDIR | 0o755) << 16
                info.compress_type = zipfile.ZIP_STORED
                z.writestr(info, b'')
                continue
            assert path.is_file() and not path.is_symlink(), path
            info = zipfile.ZipInfo(folder + '/' + rel, date_time=(2026, 12, 28, 0, 0, 0))
            info.create_system = 3
            mode = 0o755 if path.stat().st_mode & 0o111 else 0o644
            info.external_attr = (stat.S_IFREG | mode) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, path.read_bytes())
    with zipfile.ZipFile(target) as z:
        assert z.testzip() is None
PY

echo "Done:"
find "$OUT" -maxdepth 2 -type f | sed "s|^$OUT/||" | sort

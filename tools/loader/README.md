# IZ2S ADV desktop loader

A tiny local web app for a full IZ2S ADV install on a Cardputer ADV.
The Go binary embeds the firmware, payload, bootloader, partition tables and
browser UI, serves them on `127.0.0.1`, and opens the default browser. The
browser performs the USB flashing through the Web Serial API with esptool-js.

No Python, Node.js, drivers or internet connection are required at runtime.
Chrome, Edge or another Chromium browser is required because Firefox and
Safari do not provide Web Serial.

## Install modes

The loader always performs a full install; there is no incremental update
mode.

- **M5Launcher preserved** — when the standard Cardputer ADV M5Launcher is
  detected at `app0` (`0x10000`, `0x150000`, subtype `test`), the loader
  keeps the existing bootloader, NVS, otadata, `app0` and coredump. The
  remaining flash is reassigned to IZ2S:
  - `IZ2S-CIV7`, app `ota_0`, `0x170000`, `0x48F000`
  - `iz2s_payload`, data `0x40`, `0x5FF000`, `0x200000`
  - `iz2s_keys`, data `0x40`, `0x7FF000`, `0x1000`
  All other apps/data (YaOS, WiFi Audit, etc.) are erased.
- **Clean 8 MiB layout** — when M5Launcher is not found, the loader writes
  its bundled ESP-IDF 6.1 bootloader and partition table:
  - `nvs`, `0x9000`, `0x6000` (kept, not erased)
  - `phy_init`, `0xF000`, `0x1000`
  - `IZ2S-CIV7`, app `factory`, `0x10000`, `0x5EF000`
  - `iz2s_payload`, data `0x40`, `0x5FF000`, `0x200000`
  - `iz2s_keys`, data `0x40`, `0x7FF000`, `0x1000`

The user's own `prod.keys` is required in both modes and is converted in the
browser into the 76-byte `CIVK` key record.

## Build

From the repository root:

```sh
./tools/loader/build.sh
```

The script copies `firmware.bin` and `payload.bin` into `assets/`, builds:

- Linux x86_64
- Linux aarch64
- Windows x86_64
- macOS universal (x86_64 + arm64 when `llvm-lipo`/`lipo` is available)

and writes ZIP archives to `dist/loaders/`. The archives preserve executable
Unix permissions for Linux and macOS binaries.

The Go build uses only the standard library and cross-compiles with
`CGO_ENABLED=0`.

## Layout

```text
main.go                          local HTTP server and /api/meta
assets/index.html                UI
assets/style.css
assets/app.js                    Web Serial + esptool-js workflow
assets/keys.mjs                  prod.keys parser + CIVK key-record builder
assets/esptool-js.js             bundled esptool-js 0.5.6 browser module
assets/bootloader.bin            ESP-IDF 6.1 bootloader for the clean layout
assets/partition-m5launcher.bin  M5Launcher-preserving partition table
assets/partition-full.bin        clean 8 MiB partition table
assets/firmware.bin              copied by build.sh
assets/payload.bin               copied by build.sh
layouts/*.csv                    source CSV for the two partition tables
LOADER-README.txt                end-user instructions shipped in archives
build.sh
```

`assets/bootloader.bin` is produced by `esp32/tools/build.py`; refresh it if
the ESP-IDF toolchain or bootloader configuration changes.

## Safety model

- The loader reads the current partition table and scans `app0`/test apps for
  M5Launcher markers (`LauncherWifiKey!`, `bmorcelli`, `launcherhub.net`).
- A non-standard M5Launcher layout is rejected rather than overwritten.
- The user must tick an explicit destructive-install confirmation box before
  Install becomes available.
- The loader writes a partition table, application, payload and a 76-byte
  CIVK key record built from the user's `prod.keys`. No `prod.keys` or key
  values are embedded in the binary, logs or HTTP server.
- It reads every written range back and verifies SHA-256/bytes before a hard
  reset.
- It only serves local files and has no telemetry.

The key-record builder is covered by:

```sh
node tools/loader/test-keys.mjs
```

## Third-party

`assets/esptool-js.js` is the browser bundle from
[espressif/esptool-js](https://github.com/espressif/esptool-js) 0.5.6,
Apache-2.0, with a local compatibility patch: trace logging is a no-op unless
tracing is enabled, and `readFlash` uses at most 4 in-flight packets (both
match later upstream fixes). The loader also requests the 64 KiB Web Serial
buffer explicitly, because Chrome's default 255-byte buffer drops bytes during
large high-baud readbacks such as the 2 MiB payload verification. The license
text is in `assets/LICENSE-esptool-js.txt`.
The bundle also contains pako (MIT/Zlib).

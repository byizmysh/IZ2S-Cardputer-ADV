# IZ2S ADV 0.7.1 for M5Stack Cardputer ADV

[Downloads](#downloads) · [Installation](#installation) · [Updates](#updating-through-launcher) · [Troubleshooting](#troubleshooting) · [For developers](#for-developers) · [Authors](#authors-upstream-work-and-licenses)

**IZ2S ADV** is firmware for the M5Stack Cardputer ADV. Run the installer on your computer to flash the firmware. Then use the Cardputer to install the **DualBoot (IZ2S + KaiHEN)** loader on your Nintendo Switch 2 through a local wireless lobby (WIRELESS/LDN) in **Civilization VII**.

> [!WARNING]
> The desktop installer always performs a full install. Depending on the partition layout, it may erase **all data on your Cardputer**. Back up your Cardputer and the console’s microSD card before you start.

<p align="center">
  ☕ <strong>If you like my work, you can buy me a coffee.</strong> Thank you for your support!
</p>

<p align="center">
  <img src=".github/support.png" width="740" alt="Donation QR codes for USDT (TRC-20), DOGE, ETH and BTC">
</p>

<p align="center">
  <strong>USDT TRC-20:</strong> <code>TXsLnDZqmFHopHpwuuboubTQwfdQDmEyQt</code><br>
  <strong>DOGE:</strong> <code>D7fGmiXNNKNYi9J3aV3tyAfzk78Dz9zGbd</code><br>
  <strong>ETH:</strong> <code>0xaFE5B930ED9C233aBaEeFD7F08b5eD95041D6033</code><br>
  <strong>BTC:</strong> <code>bc1qyrudksxgh7r6va5r26ee9gnpqlemmz06peeq84</code>
</p>

---

## Downloads

Download **two separate ZIP files**. Choose the [Switch 2 microSD package](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip) and one installer for your computer.

| Operating system | Download | Size |
| --- | --- | ---: |
| Windows x64 | [`IZ2S-ADV-Loader-Windows-x64.zip`](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/download/v0.7.1/IZ2S-ADV-Loader-Windows-x64.zip) | 4.62 MB |
| macOS (Intel and Apple Silicon) | [`IZ2S-ADV-Loader-macOS.zip`](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/download/v0.7.1/IZ2S-ADV-Loader-macOS.zip) | 8.9 MB |
| Linux x64 | [`IZ2S-ADV-Loader-Linux-x64.zip`](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/download/v0.7.1/IZ2S-ADV-Loader-Linux-x64.zip) | 4.55 MB |
| Linux ARM64 | [`IZ2S-ADV-Loader-Linux-arm64.zip`](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/download/v0.7.1/IZ2S-ADV-Loader-Linux-arm64.zip) | 4.27 MB |

**SHA-256 checksums** · [Switch 2 microSD package](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/SHA256SUMS.txt) · [Desktop installers](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/download/v0.7.1/SHA256SUMS.txt)

### Requirements

- A **Cardputer ADV** with an ESP32-S3FN8 and 8 MiB of flash, plus a USB-C data cable.
- A **computer** with Chrome, Edge, or another Chromium browser that supports [Web Serial](https://github.com/whatwg/serial). Once you have the archives, the installer works offline.
- A **Nintendo Switch 2**, a microSD card, and **Civilization VII version 1.0.0**.
- **Your own `prod.keys` file**. It is not included.

<details>
<summary>Which fields does <code>prod.keys</code> need?</summary>

The file must contain all four fields below. Each value must be 16 bytes, written as 32 hexadecimal characters.

- `aes_kek_generation_source`
- `aes_key_generation_source`
- `master_key_00`
- `master_key_12`

</details>

## Installation

### 1. Prepare the Switch 2 microSD card

Download [`iz2sciv-core-sd.zip`](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip) (86.6 MB) from the [IZ2S Platform 0.7.0 release](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0). This is the same microSD package used by IZ2S-Panel. It includes IZ2S and [KaiHEN 20261219.1](https://github.com/SeanHeuc/kaihen/releases/tag/20261219.1) and comes separately from the ADV installer.

If the card already contains IZ2S, check the [upgrade instructions in the release notes](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0) first. Do not merge files from different versions.

Extract the contents of the archive directly to the root of the Switch 2 microSD card. Keep your `Nintendo/` folder and personal files. Check that the card has the following layout.

```text
microSD/
├── iz2s/
├── kaihen/
├── switch/
└── hbmenu.nro
```

Do not leave the ZIP on the card or put its contents inside an extra folder. The desktop installer does not use the Cardputer’s microSD slot.

### 2. Run the desktop installer

Extract the [archive for your operating system](#downloads).

**Windows** - run `IZ2S-ADV-Loader.exe`.

**Linux and macOS** - open a terminal in the extracted folder and run the following commands.

```sh
chmod +x ./iz2s-adv-loader
./iz2s-adv-loader
```

The installer opens a local page on `127.0.0.1` in your default browser. If the browser lacks Web Serial support, copy the full address from the terminal into Chrome or Edge. Keep the installer window open until installation finishes.

### 3. Enter bootloader mode

1. Turn off the Cardputer.
2. Press and hold **G0**.
3. Connect the Cardputer to your computer with the USB-C cable.
4. Release **G0**.

A blank screen is normal in bootloader mode.

### 4. Install the firmware on the Cardputer

Click **Connect ADV** in the browser and select the Cardputer’s serial port. Check the detected partition layout.

| Message | What will happen |
| --- | --- |
| **M5Launcher preserved** | The installer keeps M5Launcher, the existing bootloader, NVS, `otadata`, and `coredump`. It erases the other application and data partitions and assigns their space to IZ2S. |
| **Clean 8 MiB layout** | The installer found no M5Launcher. It erases all previous firmware and data, writes its own bootloader, and creates a new partition table. |

If the installer detects a nonstandard M5Launcher layout, it stops without overwriting the device.

1. Read the erase warning. If your backup is ready and you want to proceed, check the confirmation box.
2. Select your file under **Your prod.keys**. The browser processes it locally. Only a 76-byte CIVK record is written to the Cardputer. The browser does not send key values to the local server or write them to logs.
3. Click **Install**. Keep the cable connected during writing and verification.
4. Wait for the green **Done** message.

### 5. Transfer the save to Nintendo Switch 2

1. Unplug the USB cable and turn on the Cardputer normally.
2. On the console, select **HOME → System Settings → System → Language → English**.
3. In **Civilization VII 1.0.0**, create one fresh lobby using **Multiplayer → Wireless → Create Game → Host Lobby**.
4. Leave the lobby open. Press **Enter** on the Cardputer and wait for the transfer to finish.
5. On the console, press **HOME**, then **X** to close the game.
6. Reopen **Civilization VII** and choose **Load Game**.

`IZ2SCIV.Civ7Save` is a separate copy of the save the Cardputer sends wirelessly. You do not need to copy it to the microSD card or delete any personal saves.

<details>
<summary>Preview the Cardputer ADV menu</summary>

[![IZ2S ADV menu on the Cardputer](./esp32/reports/ui-preview/adv-midnight-menu.png)](./esp32/reports/ui-preview/adv-midnight-menu.png)

</details>

## Troubleshooting

| Problem | What to do |
| --- | --- |
| The browser cannot find the Cardputer | Check that the cable supports data. Close other programs using the serial port and [re-enter bootloader mode](#3-enter-bootloader-mode). |
| An unsupported browser opens | [Open the local page](#2-run-the-desktop-installer) in Chrome or Edge. |
| Linux reports `Permission denied` on the serial port | Add your account to `dialout` (Debian/Ubuntu) or `uucp` (Arch), then sign out and back in. |
| macOS cannot open the installer | Check [execute permissions](#2-run-the-desktop-installer). If Gatekeeper blocks the file, verify its source and choose **Open** from the file’s context menu if available. |
| Nonstandard M5Launcher layout | Back up the device and restore the standard Cardputer ADV layout. |
| The installer rejects `prod.keys` | Check all four field names and value lengths against the [requirements](#requirements). |
| Firmware, payload, or key verification fails | Reconnect the Cardputer in bootloader mode and retry installation. Keep it connected until **Done** appears. |
| The Cardputer cannot find the console | Check that the console language is English and exactly one fresh **Wireless** lobby is open. |
| The console freezes | Hold **Power** for **15 seconds**, then [repeat the save transfer](#5-transfer-the-save-to-nintendo-switch-2). |

## Updating through Launcher

After the first full desktop install, you can update **just the application** through [bmorcelli/Launcher](https://github.com/bmorcelli/Launcher). This method keeps the existing partition layout and does not write keys.

1. Extract `IZ2S-ADV-0.7.1.bin` from `dist/launcher/IZ2S-ADV-0.7.1-Launcher.zip`. This archive is a local build artifact and is not tracked by Git.
2. Copy the BIN file to the **Cardputer’s own microSD card**.
3. On the Cardputer, choose **Launcher → SD → Install** and select the BIN file.

## For developers

<details>
<summary>Compatibility and file validation</summary>

The DualBoot save supports [IZ2S 0.7.0](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0) with [KaiHEN 20261219.1](https://github.com/SeanHeuc/kaihen/releases/tag/20261219.1) and compatible KaiHEN rebuilds such as KaiHEN 1.0.0.

The save checks `/kaihen/bin/bootstrap.bin` or legacy `/kaihen/bootstrap.bin` structurally. `ro/main` and `core/main` are validated as NSO images without pinning one fixed size or SHA-256, and `game/main` uses its file header. Compatible KaiHEN rebuilds therefore do not require a new launch save.

</details>

<details>
<summary>Flash layout and verification</summary>

The installer identifies standard M5Launcher by an `app0` partition with subtype `test`, offset `0x10000`, and size `0x150000`. In this layout, IZ2S occupies the space from `0x170000` to the end of flash (`0x800000`). A clean install uses the bundled ESP-IDF 6.1 bootloader.

| Partition | With M5Launcher | Clean install |
| --- | --- | --- |
| `IZ2S-CIV7` | ≈ 4.56 MiB | `factory` at `0x10000`, ≈ 5.94 MiB |
| `iz2s_payload` | 2 MiB | 2 MiB at `0x5FF000` |
| `iz2s_keys` | 4 KiB | 4 KiB at `0x7FF000` |

The installer writes the partition table, firmware, payload, and CIVK record in `iz2s_keys`. It then reads back and verifies every written range.

The installer uses a 64 KiB Web Serial buffer, limits `readFlash` to four in-flight requests, and guards trace logging.

</details>

<details>
<summary>Build from source</summary>

You need [Node.js](https://github.com/nodejs/node) 20.20+, [Python](https://github.com/python/cpython) 3, [ESP-IDF](https://github.com/espressif/esp-idf) 6.1, [Go](https://github.com/golang/go) 1.22+, and a verified IZ2S 0.7.0 install kit. Run these commands from the [repository](https://github.com/byizmysh/IZ2S-Cardputer-ADV) root. Replace the `/path/to/…` placeholders with your local paths.

**Build the firmware and verify the package**

```sh
npm ci --prefix engines/iz2sciv-core

export IDF_TOOLS_PATH=/path/to/idf-tools
. /path/to/esp-idf-v6.1/export.sh
export IZ2S_SD_ROOT=/path/to/extracted-stock-sd

node esp32/tools/prepare-bundle.mjs /tmp/adv-bundle \
  --install-kit /path/to/verified-0.7.0-kit
python3 esp32/tools/build.py --build-dir /tmp/adv-build
python3 esp32/tools/package.py --build /tmp/adv-build \
  --bundle /tmp/adv-bundle --out /path/to/release
python3 esp32/tools/flash.py /path/to/release --check
```

[The `flash.py` script](./esp32/tools/flash.py) only verifies the package. It does not connect to a device.

**Build desktop installers for all supported systems**

```sh
./tools/loader/build.sh
```

[The build script](./tools/loader/build.sh) copies `firmware.bin` and `payload.bin`, uses `bootloader.bin` and the partition tables from [`tools/loader/assets/`](./tools/loader/assets/), and writes ZIP archives to `dist/loaders/`. The macOS build is a universal binary for both architectures.

**Run host checks**

```sh
npm run check
```

</details>

<details>
<summary>Plan a partial update for an existing installation</summary>

This is a separate developer workflow. Each update requires a fresh full flash dump from the target device and a new private update plan. Generate the plan with [`update_plan.py`](./esp32/tools/update_plan.py).

```sh
python3 esp32/tools/update_plan.py \
  --backup /path/to/fresh-full-dump.bin \
  --release /path/to/release --out /path/to/private-plan
```

The plan covers only changed application and payload ranges. After writing, read back the entire flash and confirm that it matches `expected-after.bin` before resetting the device.

</details>

<details>
<summary>Repository layout</summary>

| Directory | Contents |
| --- | --- |
| [`esp32/firmware/`](./esp32/firmware/) | Cardputer ADV firmware |
| [`esp32/tools/`](./esp32/tools/) | Build, packaging, and update planning tools |
| [`esp32/tests/`](./esp32/tests/) | Host checks for the firmware and desktop installer |
| [`engines/`](./engines/) | IZ2S 0.7.0 dependencies |
| [`tools/loader/`](./tools/loader/) | Desktop installer source code |
| [`tools/loader/layouts/`](./tools/loader/layouts/) | Partition table CSV files |
| [`docs/`](./docs/) | Screenshots |
| `dist/` | Local build artifacts excluded from Git |

</details>

## Authors, upstream work and licenses

**IZMYSH ([@byizmysh](https://github.com/byizmysh))** develops [IZ2S ADV](https://github.com/byizmysh/IZ2S-Cardputer-ADV) and maintains its integration with [IZ2S Platform](https://github.com/byizmysh/IZ2S-Platform) for the M5Stack Cardputer ADV.

- **Gezine** wrote the original remote JavaScript loader, codec, and persistent installer in [CivSwitch](https://github.com/Gezine/CivSwitch) (MIT). **ItsNerisma (Nerisma)** developed [CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS) for filesystem access.
- **Kinnay (Yannik Marchand)** wrote the [LDN library](https://github.com/Kinnay/LDN) for local wireless communication (GPL-3.0).
- **SeanHeuc and contributors** developed the ESP32 transport for [Civ-Autoloader](https://github.com/SeanHeuc/Civ-Autoloader) (MIT). IZ2S ADV uses this transport on the Cardputer ADV.
- **ouncebrew and contributors** develop [KaiHEN](https://github.com/ouncebrew/kaihen). **SeanHeuc and contributors** maintain the [fork included in the IZ2S 0.7.0 microSD package](https://github.com/SeanHeuc/kaihen/releases/tag/20261219.1).
- **M5Stack** designed the [Cardputer ADV](https://github.com/m5stack/M5Cardputer). **bmorcelli and contributors** maintain [Launcher](https://github.com/bmorcelli/Launcher), which supports application updates from the Cardputer’s microSD card.
- **Espressif and contributors** developed [esptool-js](https://github.com/espressif/esptool-js) for flashing ESP32 devices over Web Serial ([Apache-2.0](./tools/loader/assets/LICENSE-esptool-js.txt)).
- **Vitaly Puzrin and Andrei Tuputcyn** wrote [pako](https://github.com/nodeca/pako), the JavaScript compression library bundled with IZ2S ADV (MIT/Zlib).

Unless stated otherwise, IZMYSH’s original code for IZ2S ADV is licensed under [GPL-2.0-or-later](./LICENSE). Third-party components retain their own licenses. See the [third-party notices](./esp32/THIRD_PARTY_NOTICES.md) and [license texts](./LICENSES/) for attribution and terms.

## Disclaimer

The project contains no Nintendo keys, game files, private dumps, or pirated material. Use only your own keys and saves. The author is not responsible for console bans, data loss, or warranty issues.

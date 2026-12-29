# IZ2S ADV 0.7.1

IZ2S ADV 0.7.1 is a loader firmware and desktop installer for the **M5Stack Cardputer ADV** (ESP32-S3FN8, 8 MiB flash). It installs the IZ2S 0.7.0 DualBoot save to a Nintendo Switch 2 over an existing WIRELESS/LDN lobby.

## Release assets

All desktop loader archives in this release are ZIP files.

| Platform | File |
| --- | --- |
| Linux x64 | `IZ2S-ADV-Loader-Linux-x64.zip` |
| Linux arm64 | `IZ2S-ADV-Loader-Linux-arm64.zip` |
| Windows x64 | `IZ2S-ADV-Loader-Windows-x64.zip` |
| macOS (Intel and Apple Silicon) | `IZ2S-ADV-Loader-macOS.zip` |

Verify the downloaded archives against `SHA256SUMS.txt`.

## Required Switch SD package

You must download the latest **`iz2sciv-core-sd.zip`** from the IZ2S Platform releases page:

**https://github.com/byizmysh/IZ2S-Platform/releases**

The desktop loader does not include the Switch SD package. Extract `iz2sciv-core-sd.zip` to the root of the Switch microSD card and keep the existing `Nintendo` folder and personal files.

## What's new in 0.7.1

- Compatibility fix for newer KaiHEN builds, including KaiHEN 1.0.0: `ro/main` and `hen/main` are now validated structurally as NSO images instead of requiring one fixed size and SHA-256. Compatible KaiHEN rebuilds no longer require a matching launch save update just to pass SD verification.
- Bootstrap validation remains structural for both `/kaihen/bin/bootstrap.bin` and legacy `/kaihen/bootstrap.bin`; `game/main` continues to use its header check.
- Firmware, payload, launcher and desktop loaders are rebuilt as version 0.7.1 with the updated IZ2SCiv loader.
- Includes the 0.7.0 desktop loader fixes: ZIP archives, a 64 KiB Web Serial buffer, guarded trace logging, and max 4 in-flight `readFlash` packets for reliable verification of the 2 MiB payload.
- Full install preserves a standard M5Launcher installation and its bootloader, NVS, otadata, and coredump; otherwise it creates a clean 8 MiB layout.
- The loader writes firmware, payload, and the 76-byte CIVK key record, then verifies every written range before reset.

## Installation

1. **Prepare the Switch SD card.** Download the latest `iz2sciv-core-sd.zip` from https://github.com/byizmysh/IZ2S-Platform/releases and extract it to the root of the Switch microSD card.
2. **Download the desktop loader** for your computer from the table above and extract the ZIP archive.
3. **Put the Cardputer ADV into loader mode.** Turn it off, hold **G0**, connect the USB-C data cable, then release **G0**. The screen stays blank.
4. **Run the loader.** On Windows, run `IZ2S-ADV-Loader.exe`. On Linux or macOS:

   ```sh
   chmod +x ./iz2s-adv-loader
   ./iz2s-adv-loader
   ```

5. **Open the local page** in Chrome, Edge, or another Chromium browser with Web Serial support. Keep the loader window open.
6. **Install IZ2S ADV.** Click **Connect ADV**, select the serial port, review the detected layout and erase warning, tick the confirmation box, choose your own `prod.keys` file, and click **Install**. Wait for the **Done** message and do not disconnect USB during writing or verification.
7. **Transfer the save to the Switch.** Turn the ADV on normally, set the Switch language to English (**HOME -> System Settings -> System -> Language -> English**), open a fresh WIRELESS lobby in Civilization VII 1.0.0 (**Multiplayer -> Wireless -> Create Game -> Host Lobby**), and press **Enter** on the ADV. After the transfer, close the game with **HOME -> X**, reopen Civilization VII 1.0.0, and choose **Load Game**.

## Notes

- Full install erases data outside the preserved M5Launcher partitions. Back up anything you want to keep before installing.
- Your own `prod.keys` is required with `aes_kek_generation_source`, `aes_key_generation_source`, `master_key_00`, and `master_key_12`. Keys are parsed locally in the browser and are not included in any release archive.
- The desktop loader is local-only, serves files on `127.0.0.1`, and does not use the internet.
- Firmware, desktop loaders, and packages in this release are version 0.7.1.

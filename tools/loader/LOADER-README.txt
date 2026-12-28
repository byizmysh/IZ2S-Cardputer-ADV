IZ2S ADV Loader 0.7.0
=====================

What this does
--------------
Performs a full install of IZ2S ADV 0.7.0 on an M5Stack Cardputer ADV
(ESP32-S3FN8, 8 MiB flash) over USB.

The loader reads the current partition table and detects M5Launcher:

M5Launcher found (standard Cardputer ADV layout):
  - Preserved: existing bootloader, NVS, otadata, app0 (M5Launcher) and
    coredump.
  - Reassigned to IZ2S: 0x170000-0x800000.
      IZ2S-CIV7 app   ~4.56 MiB (OTA slot)
      iz2s_payload     2.00 MiB
      iz2s_keys        4 KiB
  - Erased: all app/data partitions outside M5Launcher.

M5Launcher not found:
  - Writes its own ESP-IDF 6.1 bootloader and a clean 8 MiB partition table.
  - IZ2S-CIV7 factory app  ~5.94 MiB at 0x10000
  - iz2s_payload             2.00 MiB at 0x5FF000
  - iz2s_keys                4 KiB at 0x7FF000
  - Erased: the complete previous flash layout (everything).

In both modes the loader writes firmware, payload and a 76-byte CIVK key
record built from YOUR prod.keys, reads all written ranges back and verifies
them before resetting the ADV.

No prod.keys file is included in this archive.

Requirements
------------
- M5Stack Cardputer ADV (ESP32-S3FN8, 8 MiB flash).
- A data-capable USB-C cable.
- Google Chrome, Microsoft Edge or another Chromium browser with Web Serial.
- Your own prod.keys file with these four fields:
  aes_kek_generation_source, aes_key_generation_source, master_key_00,
  master_key_12.

Full install is destructive: other apps and data are erased according to
the mode above. Read the on-screen warning and tick the confirmation box.

Put the ADV into loader mode
----------------------------
1. Turn the ADV off.
2. Hold the G0 button.
3. Connect USB.
4. Release G0. The ADV screen stays blank. This is normal.

Run the loader
--------------
- Linux: chmod +x iz2s-adv-loader && ./iz2s-adv-loader
- macOS: right-click -> Open the first time, or:
  chmod +x iz2s-adv-loader && ./iz2s-adv-loader
- Windows: double-click IZ2S-ADV-Loader.exe

The loader starts a local page on 127.0.0.1 and opens it in your browser.
Keep the terminal window open while installing.

Install
-------
1. Click "Connect ADV" and choose the serial port.
2. The loader detects M5Launcher or selects the clean 8 MiB layout.
3. Read the warning and tick the confirmation box.
4. Select your own prod.keys in "Your prod.keys". The file is parsed locally
   in the browser; only the 76-byte CIVK record is written. Key values are
   never logged, uploaded or sent to the local server.
5. Click "Install".
6. Wait for the progress bar and the green "Done" message. Do not unplug
   the ADV while it is writing or verifying.

After installation
------------------
1. Unplug USB and turn the ADV on normally.
2. On Switch: HOME -> System Settings -> System -> Language -> English.
3. Open a fresh WIRELESS lobby:
   Civilization VII 1.0.0 -> Multiplayer -> Wireless -> Create Game -> Host Lobby.
4. On the ADV, press Enter to install the save.
5. After the transfer: HOME -> X to close Civ 7, then
   Civilization VII 1.0.0 -> Load Game.
6. If the console freezes: hold Power for 15 seconds and repeat.

The IZ2S SD kit is separate from this loader. Copy the matching
iz2sciv-core-sd.zip to the Switch SD card before using the ADV loader.

Troubleshooting
---------------
- No serial port: use a data cable, turn the ADV off, hold G0, connect USB,
  release G0, close other serial tools, and use Chrome/Edge.
- Linux permission denied: add your user to dialout (Debian/Ubuntu) or
  uucp (Arch) and log in again.
- macOS cannot open the binary: right-click -> Open, or run chmod +x.
- "M5Launcher was found ... not the standard layout": the loader refused to
  overwrite a non-standard M5Launcher layout. Back up the device and restore
  the standard Cardputer ADV M5Launcher partition table first.
- "prod.keys is missing..." or "Key ... must be 32 hexadecimal characters":
  choose a prod.keys file that contains the four required 16-byte fields.
- "firmware verification failed", "payload verification failed" or
  "keys verification failed": reconnect the ADV and install again.

This program is local-only: it serves the embedded files on 127.0.0.1 and
does not upload anything. No telemetry. The prod.keys file is processed in
the browser and is written only to the connected ADV over USB.

# IZ2S ADV 0.7.1 for M5Stack Cardputer ADV

The current variant is OriginalLoader TCP. Transfer uses the existing
WIRELESS/LDN connection. The common DualBoot save and subsequent Load Game
match IZ2S 0.7.0, reference
`iz2s-0.7.0-stock-kaihen-20261219.1-console2`.
The ADV microSD card is not used. The Switch SD card is compatible with the
stock Panel 0.7.0.

The kaiHEN bootstrap on the SD card is validated structurally, without
comparing a fixed size and SHA-256: `/kaihen/bin/bootstrap.bin` and the legacy
`/kaihen/bootstrap.bin` are accepted. Since ADV 0.7.1, `ro/main` and `core/main`
are also validated as NSO images instead of by fixed size and SHA-256, while
`game/main` uses its header. Compatible KaiHEN rebuilds, including KaiHEN
1.0.0, do not require a new save.

Hardware results from 5 December 2026 apply to the 0.5.0 build and do not
confirm the 0.7.0 or 0.7.1 build. The 0.7.1 build needs a separate check on the
device and Switch.

## Controls

- Enter — start the common DualBoot save installation immediately.
- Esc/Backspace — cancel discovery/connection and return to the main screen.
  Cancellation is closed after transfer starts; a late Esc explains why.
- 1/2/3 and the arrow keys are kept as harmless aliases: in 0.7.0 there is one
  common DualBoot package and one first screen, so they only keep the menu active.
- T — switch the theme in any phase.
- G0 — start while idle or request cancellation during work.
- USB commands: `ldn` / `boot`, `cancel`, `state`, `log d|i|w|e`.

The first screen shows the **DualBoot (IZ2S + KaiHEN)** mode, the console
language (`HOME > System Settings > System > Language > English`), and creating
a fresh WIRELESS lobby (`Civilization VII 1.0.0 > Multiplayer > Wireless >
Create Game > Host Lobby`). After `SAVE VERIFIED` the screen asks you to close
Civ 7 through `HOME > X`, then open `Civilization VII 1.0.0 > Load Game`; if
the console freezes, hold `Power` for 15 seconds and repeat.

In 0.7.0 one unified DualBoot package replaces the three previous variants.
The startup mode (`DualBoot`, `IZ2S`, or `KaiHEN`) is selected on the console
itself through **On startup** / **DualBoot Settings**, not on the ADV. The
firmware does not write the selected mode to the save or to the ADV SD card.

`SAVE VERIFIED` means a completed, verified write. `RESULT UNKNOWN` means the
final reply was lost; the save state must be checked on the Switch. Delivery
alone does not confirm a successful write.

## Build

Node.js 20.20+, Python 3, ESP-IDF **6.1**, and the generator dependencies are
required:

```sh
npm ci --prefix engines/iz2sciv-core
```

The complete PC Panel and SD builder are not part of this repository. Packaging
needs a verified IZ2S 0.7.0 install kit containing `INSTALL.txt`,
`IZ2SCIV.Civ7Save`, `SHA256SUMS.txt`, `compatibility.json`, and
`iz2sciv-core-sd.zip`. This is a PC build input, not content for the ADV card.
Checksums, version, and compatibility with the stock runtime are verified.

Extract `iz2sciv-core-sd.zip` from this kit into a separate PC directory and
pass its root through `IZ2S_SD_ROOT`. The generator reads four stock files from
it (`bootstrap.bin` under `kaihen/bin/`, `ro/main`, `core/main`, `game/main`).
The build input is checked by SHA-256 and format against the 0.7.0 manifest;
on the console the bootstrap, `ro/main` and `core/main` are validated
structurally, including the legacy `/kaihen/bootstrap.bin` path. The Switch
runtime binaries themselves are not part of the ADV repository.

Example from the repository root, using new output directories:

```sh
export IDF_TOOLS_PATH=/path/to/idf-tools
. /path/to/esp-idf-v6.1/export.sh
export IZ2S_SD_ROOT=/path/to/extracted-stock-sd
node esp32/tools/prepare-bundle.mjs /tmp/adv-bundle \
  --install-kit /path/to/verified-0.7.0-kit
python3 esp32/tools/build.py --build-dir /tmp/adv-build
python3 esp32/tools/package.py --build /tmp/adv-build \
  --bundle /tmp/adv-bundle --out /path/to/new-release
python3 esp32/tools/flash.py /path/to/new-release --check
```

The build verifies standalone, stage, bootstrap, template, and save export
against `esp32/original-070.json`. Packaging re-checks the payload and that the
images match the sources. Tracked source changes require a rebuild. A prepared
SD kit is copied unchanged. SD kit creation and KaiHEN downloads are performed
in the original Panel, not in this repository.

```sh
npm run check
```

The command runs layout, Python tooling, packaging, stock loader, and ADV
component checks, including ASan/UBSan. These checks use local simulations;
they do not connect to a Switch or ADV.

Only the manifest and source provenance of the external runtime are kept in
`engines/iz2sciv-core/load-game-runtime/`. The manifest is preserved in full
because its hash binds the save to the SD kit. Binary licenses are in the stock
SD kit itself. `npm run check` also requires `IZ2S_SD_ROOT`.
`persist-install.mjs` is kept as an unchanged reference for the ADV generator;
its separate PC CLI is not used here.

## Updating an existing ADV installation

M5Launcher, the partition table, OTA selection, NVS, keys, other applications,
and the microSD card must be preserved. `flash.py --check` only verifies the
package and writes nothing. Updating requires a fresh full dump of the specific
device and a new private plan generated by `esp32/tools/update_plan.py`. An old
plan is never reused.

Before writing, all 8 MiB are read again and compared with the fresh dump. Only
ranges of the existing application and changed payload from the verified plan
are written. Before restart, the full readback must match `expected-after.bin`
byte for byte. On mismatch, the operation stops before reset. Application slot
overflow is fixed by reducing the build, without repartitioning.

Do not use `idf.py flash`, `erase-flash`, a full flash image, or a build
partition table. Dumps, keys, and private plans are kept outside the
repository. The initial repartitioning tool was removed from ADV-fast.

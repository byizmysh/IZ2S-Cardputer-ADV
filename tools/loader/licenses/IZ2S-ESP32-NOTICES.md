# IZ2S ESP32: code origins and licenses

Based on `byizmysh/IZ2S-Platform`, adapted for IZ2S 0.7.0
(`iz2s-0.7.0-stock-kaihen-20261219.1-console2`).
Existing sources and console runtime files retain their licenses.

The ESP32 transport is adapted from
[SeanHeuc/Civ-Autoloader](https://github.com/SeanHeuc/Civ-Autoloader), commit
`92e5a2d55f2ef3d6d5749eebe0a0aaa248bdc94e`.

| Component | Origin and license |
| --- | --- |
| LDN transport | CivSwitchLDN and Kinnay, GPL-3.0; original notices preserved |
| Wi-Fi association patch | pokeldn, AGPL-3.0 |
| Civ-Autoloader JavaScript and build tools | MIT, Sean; see included LICENSE |
| Primary loader and compress.js | Stock IZ2S 0.7.0 / CivSwitch, MIT Gezine; `engines/iz2sciv-core/connection/LICENSES/Gezine-MIT.txt`; only the network receive path is changed |
| CivSwitch bootstrap | MIT, Gezine; `upstream/civ-autoloader/packages/userland/civswitch/LICENSE` |
| Console save installer IZ2SCiv | MIT; reused from `engines/iz2sciv-core` |
| New UI, theme, and board code | Licenses are stated in SPDX headers of the component files |
| ESP-IDF | Apache-2.0; framework and toolchain are installed separately |

When redistributing the firmware, preserve the GPL/AGPL notices and provide the
corresponding sources. The MIT license of individual components does not
automatically apply to the whole firmware. The console SD package retains the
licenses of the original IZ2S 0.7.0 and official KaiHEN 20261219.1.

Branch changes: installation service with a separate state API, native
LCD/TCA8418 interface, independent palettes, flash adapter for
`iz2s_payload`/`iz2s_keys`, IZ2S installation package, strict final ACK
handling, and local tools for preparing selective writes. The installed
M5Launcher is used with its existing bootloader; their binaries are not
included in the new package.

The public package contains no keys. A private installation plan, `keys.bin`,
and the full expected flash image may contain them and are not part of the
release.

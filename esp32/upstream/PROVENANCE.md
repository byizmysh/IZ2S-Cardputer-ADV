# Pinned transport source

Source: <https://github.com/SeanHeuc/civ-autoloader>

Commit: `92e5a2d55f2ef3d6d5749eebe0a0aaa248bdc94e`.

Only the ESP32 transport and dependency licenses are vendored.
The CivSwitchFS/kaiHEN submodules and their autoloader save are
not part of this import. The save template and persistent installer are built
from the IZ2S 0.7.0 source retained in this repository.

`firmware/components/iz2s_installer/upstream` originates from upstream
`packages/firmware/esp32/main`; `transport.c` was named `main.c` upstream.
`upstream/civ-autoloader` retains the upstream license and credit notices.
The historical UDP receiver, its assembler and duplicate userland sources
were removed from ADV-fast. The current generator uses the original IZ2S
loader and compressor in `engines/iz2sciv-core/connection`.

Local adaptations:

- Start the transport as a service and expose a thread-safe status snapshot and
  explicit install request. Keep display, keyboard and themes out of this core.
- Read layout constants from the Cardputer ADV 8 MiB board manifest; enlarge
  the installer blob region for the IZ2S bootstrap.
- Report transfer and console verification separately; success requires the
  original installer's final success message and a complete TCP response.
- Observe the full scan window and reject multiple visible LDN rooms before
  joining. Display IZ2S branding and default to informational logging.
- Preserve the original separate keys partition. No console keys are included.

The upstream transport includes CivSwitchLDN GPL-3.0-only code and a
pokeldn-derived AGPL-3.0 association patch. Its license texts are in
`firmware/components/iz2s_installer/`. The preserved upstream
`THIRD_PARTY_NOTICES.md` describes those boundaries. New installer integration
code is provided under AGPL-3.0-or-later; retained files keep their upstream
terms. The MIT userland code and original CivSwitch license remain alongside
their sources. The root IZ2S license is not a replacement for these terms.

Build toolchain: ESP-IDF **v6.1**, commit
`fff9895c82d744c7237be8847347bdd1b07c6643`. This is a deliberate pin: the LDN
transport uses ESP-IDF private Wi-Fi entry points and must be retested before
upgrading IDF. The firmware is not an Arduino or PlatformIO build.

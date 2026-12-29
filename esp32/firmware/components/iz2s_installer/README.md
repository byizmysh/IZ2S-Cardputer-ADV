# Original IZ2S 0.7.0 installer service

`iz2s_installer.h` is UI-independent. `request_install(IZ2S_MODE_FROM_SD)`
reserves busy immediately. The common PC save does not select an SD mode.
`request_cancel()` is idempotent and works before the worker takes the start.
Progress cannot clear busy or overwrite CANCELLING. The owner calls `finish()`
only after radio shutdown, callback drain and queue/ring reset.

Cancellation covers validation, scanning, association, address discovery, chat
and receiver readiness. Cancellable waits poll at most every 20 ms, excluding
noninterruptible driver/storage calls. `begin_transfer()` uses the same lock as
cancel and closes cancellation BEFORE the first TCP bootstrap byte. Late Esc
explains why cancellation is unavailable and continues waiting for the result.
Multiple visible lobbies fail closed. Nothing starts at power-on.

G0 release at idle starts the common save; while busy it cancels that attempt.
A gesture spanning completion cannot start a new one. USB `ldn` / `boot`,
`cancel`, `state` remain supported. Old `ldn MODE` syntax cannot claim to choose
a mode. Busy start commands are rejected, not queued; reboot is blocked while
busy. T remains independent of installer state. Keyboard Enter starts the
single DualBoot install directly. The one-screen UI shows the 0.7.0 DualBoot
package; digits and arrows only keep the menu active. The SD kit must already
be on Switch SD. Every UI start calls `request_install(IZ2S_MODE_FROM_SD)`;
no mode is put into the TCP programs, the bootstrap or the save. The LCD
labels the package as DualBoot, not a verified console setting.

## Original PC loader over the existing WIRELESS lobby

`original-loader.cjs` pins the IZ2S 0.7.0 PC `payloads/core.js` and `compress.js` and applies the unchanged 0.7.0 console presentation.
The only adaptation after the console presentation is four network statements
in `remote_js_loader`: two network resets are suppressed and two ordinary-IP
queries use the descriptive address `WIRELESS lobby`. The existing listener binds INADDR_ANY on TCP 9026.
No alternate receiver, access point, router or additional network is used.
All other loader code, native logger, primitives and timing remain original.
`original_loader.py` emits 24 chat fragments and `pc_commands.h`. Tests reverse
exactly those four substitutions and require byte-for-byte 0.7.0 PC source;
they compile the generated C literals and execute the actual chat decoder.

`ldn_tcp.c` attaches a standard lwIP Ethernet interface to the authenticated
LDN link using its assigned IP/MAC. ARP and TCP frames pass through that
interface. lwIP handles TCP checksums, ordering, retransmission and duplicate
segments. RX callbacks are gated and drained before synchronous netif removal;
all sockets close before radio shutdown and busy release. A new station MAC
and fresh sockets isolate later attempts. No network configuration is stored.

`pc-transfer.cjs` checks the pinned original `persist-install.mjs` and executes
its actual command-producing functions to generate these six wire programs:

1. Unmodified persist-bootstrap.js followed by the PC's Installer ready log.
2. Four original stageChunk commands: base64 offsets 0, 400000, 800000,
   1200000, lengths 400000 / 400000 / 400000 / 346308, with a fresh PC-style token.
3. Original installFromTemplate() with no arguments, its try/catch and finally
   dispose/delete, and the original success/error messages.

`pc_installer.c` sends those exact bytes via nonblocking TCP, with partial
writes, EOF framing and the original returned log. It waits up to 120 seconds
for the loader, uses the PC's 60-second command and 300-second install limits,
and retries only a template command (same token/index, at most three times).
The final installation command is never repeated after an uncertain result.

SAVE VERIFIED requires the exact complete original Installed message and
normal TCP EOF after the original commit/readback. Explicit Installation failed
or Error in payload is FAILED. Lost/truncated/timed-out final replies are
RESULT UNKNOWN; delivery alone is not success. Late Esc waits for the result.
Switch shows its original Awaiting payload, Executing payload, template,
write/verify and final logs. There is no added percentage display on Switch.
The original TCP logger also returns logs to ADV as on PC. No extra two-second
success delay is added. USB TIMING separates lobby, chat, readiness, delivery,
and final write/verify; it does not measure subsequent Load Game.

## Persistence and checks

The installed save uses the IZ2S 0.7.0 format with the patched loader validation: no Cardputer ID/mode
patch, extra KaiHEN sweep, UDP receiver or custom Load Game ending. The
startup mode and HEN14 loader receipts live on Switch SD. `original-070.json`
is checked when preparing and packaging, including the actual payload contents
and exported save.

`tests/run-host.sh` runs ASan/UBSan against control races, netif ownership,
close/restart and driver/allocation failures. `esp32/tests/original-loader.test.mjs` compiles the actual TCP
sender with ASan/UBSan and nonblocking socket mocks, captures all six programs,
and compares them to the original PC generator. Those exact programs execute
the original bootstrap/codec/installer with a simulated savedata backend,
including commit/readback failures and byte-for-byte PC output. Neither test
executes the native exploit or establishes real Switch/radio reliability.

Storage reads only `iz2s_payload` (2 MiB, SHA256 footer) and `iz2s_keys`
(4 KiB, CIVK CRC). No NVS, OTA selector, shared storage, partition table, eFuse
or microSD writes exist in the app. Wi-Fi uses RAM; PHY persistence is disabled.
Installer, storage, ui, board and theme retain separate responsibilities.

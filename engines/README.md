# Dependencies of the ADV firmware

These are retained inputs from IZ2S 0.7.0, not independent PC applications.
Their original licenses and notices remain in each subtree.

- `iz2sciv-core`: the 0.7.0 save sources, generator, console presentation,
  WIRELESS loader source and compatibility tests.
  `tools/persist-install.mjs` is a byte-pinned reference read by the ADV
  generator; its PC CLI is not a supported ADV entry point.
  `connection/original-loader.cjs` and `connection/compress.js` are the
  unchanged PC loader/compressor retained by IZ2S 0.7.0 and used to generate the chat payload.
- `iz2sciv-core/load-game-runtime`: only the runtime manifest, source paths and
  provenance. The four stock KaiHEN binary inputs are read from the extracted
  SD kit specified by `IZ2S_SD_ROOT`; build inputs are checked against the
  0.7.0 manifest. The console boot policy validates the bootstrap structurally
  and accepts `/kaihen/bin/bootstrap.bin` or the legacy `/kaihen/bootstrap.bin`;
  `ro/main` and `core/main` retain SHA-256 checks and `game/main` uses its
  header check. The binaries are not stored in this repository. Their licenses
  travel with that kit.

PC Panel, host network services, SD distribution assembly, examples and obsolete
firmware variants are intentionally absent. Use the root ADV instructions.

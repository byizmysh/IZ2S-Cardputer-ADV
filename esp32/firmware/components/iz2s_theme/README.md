# Theme core

`iz2s_theme.h` is a platform-independent presentation-data contract. `themes.c`
contains the Midnight and Paper palettes. A theme has an ID, a display name,
and RGB565 colors. It cannot change transport, payload selection, save paths,
confirmation policy, success criteria, or installation behavior.

The installer has no dependency on this component. The UI selects a theme
locally with **T** and may switch while an install is running. Theme selection
lasts until restart; no flash write or installer reset occurs when it changes.
Add a palette to `themes.c` to extend the catalog. All themes use the same
renderer, layout, font and input rules.

The pure host renderer and keyboard tests run with:

```sh
sh esp32/firmware/components/iz2s_ui/tests/run-host.sh
```

An optional existing output directory produces four PPM previews from the
same C renderer used on the device. These are rendered previews, not hardware
screenshots.

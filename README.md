# Zeal Sound FX Editor

Design Zeal Game Dev Kit (ZGDK) sound effects on the Zeal 8-bit Computer. The editor uses the 320×200 Zeal UI editor-suite theme and the ZGDK sequencer for playback.

## Build and run

Use a ZDE Software Collection that provides ZUI, and run these commands from the editor checkout. The ZGDK library must include the sweep sequencer and hardware-only sound initialization.

```sh
zde --no-tty deps install zos zvb coreutils zgdk zui
zde --no-tty cmake
```

If your catalog does not provide ZUI, clone [Zeal UI Library](https://github.com/zoul0813/zeal-ui-lib) alongside this checkout. With the other SDKs installed, run this from the parent directory so ZDE can see both checkouts.

```sh
zde --no-tty exec sh -ec '
    cmake -S zeal-ui-lib -B zeal-ui-lib/build/for-sound-editor
    cmake --build zeal-ui-lib/build/for-sound-editor --target zui_sdk
    export ZUI_PATH="$PWD/zeal-ui-lib/build/for-sound-editor/sdk"
    build_dir=$(mktemp -d /tmp/zsfe-build.XXXXXX)
    cmake -S zeal-sound-editor -B "$build_dir"
    cmake --build "$build_dir"
'
```

Copy `bin/zsfe.bin` to a writable Zeal disk and launch it from ZShell using the disk path, for example `T:/zsfe.bin`. Change to a writable drive first to save using relative paths. To build outside ZDE, configure with SDCC and GNU objcopy on `PATH` and set `ZOS_PATH`, `ZVB_SDK_PATH`, `ZGDK_PATH`, `COREUTILS_PATH` and `ZUI_PATH` to the installed SDK roots.

To open a file at launch, pass its path to the executable in ZShell.

```sh
./zsfe.bin effect.zsf
```

Paths retain the filename's case. The editor requires the ZUI SuiteTheme, Dropdown, and Forms components.

## Example effects

The build copies these files from [`examples/`](examples/) and the license to `bin/` alongside `zsfe.bin`. Copy the examples to your Zeal disk, then use **File → Open** or launch `./zsfe.bin jump.zsf` from the directory containing both files. Press **Space** to preview it.

| Effect | Segments | What it demonstrates |
| --- | ---: | --- |
| [Platformer jump](examples/jump.zsf) | 3 | A rising square-wave sweep with a short triangle tail. |
| [Arcade fire](examples/fire.zsf) | 4 | A descending noise burst with a brief square-wave punch. |
| [Car engine (advanced)](examples/engine.zsf) | 17 | A starter, uneven idle, two upshifts, and coast-down. This one-shot uses the SFX voice for about two seconds, depending on the frame cadence. |

## Edit an effect

The editor opens on a one-segment tone. Choose **New from preset** for a tone, sweep, or three-segment impact. Equal start and end frequencies give a steady tone. Different frequencies give a linear sweep. Chain up to 64 segments with different waveforms, pitches, and durations.

- **Up/Down** select a segment. **Left/Right** select its waveform, start Hz, end Hz, or duration.
- **Enter** cycles the waveform or opens the selected number. Use **Del** in a field to clear its current value.
- **Insert** adds a tone after the selection. **D** duplicates the selection. **Del** removes it. **[ / ]** move it earlier or later.
- **Space** plays or stops the effect. The pitch timeline shows segment lengths in frames and scales to the highest endpoint. The selected segment is gold.
- **O** opens a .zsf, **F2** saves, **A** saves to another path, and **X** exports a ZGDK header. **F10** opens the menus and **F1** opens keyboard help.

With the ZealOS `#MOUS` device, click a menu tab, preset, dialog button, or the Play button. Click a table cell to select it, then click it again to cycle the waveform or edit its value. Use the keyboard to enter paths and numbers.

Preview advances one ZGDK tick per VideoBoard frame. In a game, call `sfx_tick()` at the intended frame cadence. The SFX sequencer plays one effect at a time. If a game plays music alongside effects, reserve the selected SFX voice in the music.

## Use an export in ZGDK

An export named `impact.h` declares `static const sfx_seg sfx_impact[]` using `SFX_SEG` and `SFX_END`. The declaration uses the lowercased file stem, with punctuation replaced by underscores. Choose distinct stems for headers included by the same translation unit.

```c
#include "impact.h"

/* After sound_init_hardware() and any tracker reset. */
sfx_init(VOICE3, VOL_75);

/* When an impact occurs. */
sfx_play(sfx_impact);

/* Once per frame. */
sfx_tick();
```

See the [ZGDK sound documentation](https://github.com/zoul0813/zeal-game-dev-kit/blob/main/docs/Sound.md) for startup, priority playback and cleanup.

## ZSF version 1

A .zsf stores one editable effect. Integers wider than a byte are little-endian.

| Location | Bytes | Field |
| --- | ---: | --- |
| 0 | 3 | ASCII `ZSF` |
| 3 | 1 | Version, currently 1 |
| 4 | 1 | Segment count, 1–64 |
| Each segment +0 | 1 | Waveform. 0 square, 1 triangle, 2 sawtooth, 3 noise |
| Each segment +1 | 1 | Duration in frames, 1–255 |
| Each segment +2 | 2 | Start frequency, 0–22045 Hz |
| Each segment +4 | 2 | End frequency, 0–22045 Hz |

The file ends after the last segment. ZGDK's divider values and terminator are created for preview and by the exported macros.

When replacing a file, the editor keeps its original contents in a recovery copy until the write closes successfully. If a write fails, look for the same stem with `.bsf` for an effect, or `.hbk` for a header.

Run the host format checks with `sh tests/host.sh`.

## License

[Apache License 2.0](LICENSE).

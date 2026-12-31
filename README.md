# Zeal Sound FX Editor

Design Zeal Game Dev Kit (ZGDK) sound effects on the Zeal 8-bit Computer. The editor uses the 320×200 Zeal UI editor-suite theme and the ZGDK sequencer for playback.

![Zeal Sound FX Editor showing the pitch timeline and segment table for engine.zsf](examples/editor.png)

## Install and build

With [Zeal Development Environment (ZDE)](https://github.com/zoul0813/zeal-dev-environment) installed, run these commands from the editor checkout:

```sh
zde deps install zos zvb coreutils zgdk zui
zde cmake
```

## Update

From the editor checkout, pull the latest source, sync the dependencies, and rebuild:

```sh
git pull --ff-only
zde deps install zos zvb coreutils zgdk zui
zde cmake
```

Replace the executable on your TF card with the newly built copy from `bin/`.

## Run

Copy `bin/zsfe.bin` and the [example effects](examples/) to the same directory on a writable TF card. In ZShell, change to that directory and run:

```sh
./zsfe.bin jump.zsf
```

Press **Space** to play or stop the effect. Launch without an argument to start with a one-segment tone, or use **File → New from preset** to start from a tone, sweep, or impact.

## Example effects

The build copies the examples and license to `bin/` alongside `zsfe.bin`. Open an example from **File → Open** or pass its path at launch.

| Effect | Segments | What it demonstrates |
| --- | ---: | --- |
| [Platformer jump](examples/jump.zsf) | 3 | A rising square-wave sweep with a short triangle tail. |
| [Arcade fire](examples/fire.zsf) | 4 | A descending noise burst with a brief square-wave punch. |
| [Car engine (advanced)](examples/engine.zsf) | 17 | A starter, uneven idle, two upshifts, and coast-down. This one-shot uses the SFX voice for about two seconds, depending on the frame cadence. |

## Controls

Press **F10** to open the menus and **F1** for help. Use the arrow keys and Enter to choose a command, or click with a ZealOS `#MOUS` mouse. Use **F2** to save, **A** to save a copy, and **Q** to quit.

Equal start and end frequencies give a steady tone. Different frequencies give a linear sweep. Chain up to 64 segments with different waveforms, pitches, and durations.

- **Up/Down** select a segment. **Left/Right** select its waveform, start Hz, end Hz, or duration.
- **Enter** cycles the waveform or opens the selected number. Use **Del** in a field to clear its current value.
- **Insert** adds a tone after the selection. **D** duplicates the selection. **Del** removes it. **[ / ]** move it earlier or later.
- **Space** plays or stops the effect. The pitch timeline shows segment lengths in frames and scales to the highest endpoint. The selected segment is gold.
- **O** opens a `.zsf` file and **X** exports a ZGDK header.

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

## File format

A `.zsf` stores one editable effect. Integers wider than a byte are little-endian.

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

## Save and recovery

When replacing a file, the editor keeps its original contents in a recovery copy until the write closes successfully. If a write fails, look for the same stem with `.bsf` for an effect, or `.hbk` for a header.

## Test

Run the host format checks with `sh tests/host.sh`.

## License

[Apache License 2.0](LICENSE).

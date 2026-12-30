# Contributing

## Without writing code

spotiPSP was made on one PSP-3000. The other consoles were only seen in an
emulator, which does not show how fast a real PSP is, nor how good its Wi-Fi.
[Tell us how it went on yours](https://github.com/klNuno/spotiPSP/issues/new?template=1-feedback.yml),
even when everything worked: PSP-1000, 2000 and Go first, then unusual routers
and firmwares.

## Build and run

The README has the [build](../README.md#build) in three commands, on Linux,
macOS or WSL. For a change you want to see, use the development build:

```sh
sh tools/build.sh dev                   # build/dev/EBOOT.PBP
```

You need neither a PSP nor an account to work on it. `tools/build_emulator.sh`
builds a PPSSPP without a window that can pretend to be each console, and
`tools/demo.py` invents a library. One screen, saved as a picture:

```sh
python3 tools/psp.py run build/dev/EBOOT.PBP --seconds 5 --flag ui-demo=play --shot 4:player.png
```

| Folder | |
| --- | --- |
| `src`, `include` | The program: screens, network, sound output |
| `vendor/cspot` | The Spotify protocol and the player, changed for the PSP |
| `tests` | Tests that run on your computer, one script each |
| `tools` | Build, package, emulator checks, pictures and fonts |

## Before a pull request

CI builds the package and runs `tests/*.sh`. It does not run the emulator, so
run the checks that match your change yourself. The README lists them under
[Check a change](../README.md#build).

Say what you tested, and where. "Emulator only" is a good answer; "it works"
without a console is not.

There is no formatter: keep the style of the lines around yours.

## What a change has to respect

- A PSP-1000 has 24 MB for everything: bound each picture, answer and list.
- The sound comes first. Nothing on the screen may make it stop.
- Buttons only, and the same button does the same thing everywhere.
- The interface follows Spotify's. It has no themes and no visualizer.
- Certificates are always checked, and nothing about the account reaches a log.
- Pictures use invented songs, never someone's library or real covers.

## What is welcome

- Bug fixes, with a test when the bug can be reproduced in one.
- Results and fixes for the consoles nobody has tried yet.
- Less memory, less processor, a faster start, with the numbers before and after.

Open an issue before you write a new feature.

By sending a change you agree to license it under GPL-3.0-or-later, like the
rest.

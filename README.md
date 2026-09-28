# spotiPSP

A native Spotify player for the PSP, derived from [Spotivita](https://github.com/klNuno/spotivita) and cspot.

Targets PSP-2000, PSP-3000 and PSP Go with custom firmware and a Spotify Premium account. The current port runs in PPSSPP. Physical PSP playback, Wi-Fi stability, battery use and real decoding performance still need hardware validation. PSP-1000 and PSP Street are not supported by this build.

## Features

- Local Ogg Vorbis playback at 96 or 160 kbps, using the integer Tremor decoder.
- Liked Songs and playlists. Folder paths appear below playlist names.
- Search for songs, artists, albums and playlists. Artist results open popular tracks; albums and playlists open their tracks.
- Cover art, play/pause, previous/next and seeking.
- Spotify Connect observation, remote transport and transfer to this PSP.
- HTTPS with certificate and hostname verification using the bundled CA store.

The interface uses the PSP GPU directly at 480 by 272. Network calls run on workers. Metadata loads in groups of 50, playback queues in windows of 100, and the PCM ring occupies 256 KiB.

## Install on PSP

1. Extract the `spotiPSP` folder from the package into `PSP/GAME/` on the memory stick.
2. Configure a working Wi-Fi connection as network profile 1. WPA2 requires compatible custom firmware support. [wpa2psp](https://github.com/Kethen/wpa2psp) targets 6.61 PRO; its README points ARK users to ARK's integrated support. The emulator does not test this wireless connection.
3. Create `authBlob.json` with `tools/login.py`, or import an existing cspot/librespot credential file. Copy it beside `EBOOT.PBP`.
4. Launch spotiPSP from the PSP's Game menu.

Keep the `assets` folder beside `EBOOT.PBP`, including `cacert.pem`. The current build needs the extra memory available on a 64 MiB PSP. It requests a 32 MiB application heap and leaves memory available for network modules and threads.

## Controls

| Button | Action |
| --- | --- |
| Up / Down | Select a row |
| Cross | Open a list or play the selected track |
| Circle | Return to the library |
| Triangle | Search using the PSP keyboard |
| Square | Change search category, or switch 96 / 160 kbps outside search |
| Left / Right | Previous / next search page, or seek 10 seconds outside search |
| Start | Play / pause the active device |
| L / R | Previous / next track on the active device |
| Select | Transfer playback to this PSP |
| Home | Exit |

Changing audio quality applies when a track is loaded again. Unavailable Vorbis variants fall back between 96 and 160 kbps. The port does not select 320 kbps.

## Build

Use PSPDEV with curl, mbedTLS, zlib and pthread support. The tested toolchain is [PSPDEV v20260901](https://github.com/pspdev/pspdev/releases/tag/v20260901), GCC 15.2.0, with CMake 3.31.6.

```sh
export PSPDEV=/path/to/pspdev
sh tools/build.sh release
python3 tools/package.py
```

The executable is `build/release/EBOOT.PBP`. The package is `dist/spotiPSP.zip`. Build jobs default to two; set `BUILD_JOBS` to change that limit.

For the local command interface and diagnostic counters:

```sh
sh tools/build.sh dev
```

The release build leaves `SPOTIPSP_DEVKIT` off. Diagnostic builds read `command.json` and write `state.json` inside their application folder. They do not expose a network control server.

## Sign in

The helper uses Spotify OAuth in a browser and librespot to obtain reusable credentials. Install librespot first, then run:

```sh
python tools/login.py --out /path/to/PSP/GAME/spotiPSP/authBlob.json
```

It prints an authorization link. Open it on the computer running the helper. To import an existing cspot or librespot credential file instead:

```sh
python tools/login.py --import /path/to/credentials.json --out /path/to/authBlob.json
```

Treat `authBlob.json` as a password. Packaging uses an explicit file list and excludes credentials, caches and logs.

## Verify in PPSSPP

The Windows helper installs a pinned [PPSSPP 1.20.4](https://github.com/hrydgard/ppsspp/releases/tag/v1.20.4) build, checks its SHA-256 and runs it muted on a private desktop. Its memory stick stays under `build/ppsspp`. The renderer uses PPSSPP's software rasterizer so screenshots work without a visible window. This is an emulator test, not a hardware speed measurement.

```sh
python -m pip install -r tools/requirements.txt
python tools/setup_emulator.py
python tools/login.py
python tools/emulator.py run build/dev/EBOOT.PBP
python tools/pspctl.py wait
python tools/check_browsing.py
python tools/check_playback.py
python tools/check_key_failure.py
python tools/prepare_benchmark.py
python tools/pspctl.py bench
python tools/soak.py --seconds 1800
python tools/emulator.py stop
python tools/check_release.py
```

The soak test plays for 30 minutes at each bitrate. It checks real PCM progress, nonzero audio blocks, underruns, state updates, actual bitrate selection and queue advancement. It takes over playback on the signed-in Spotify account. The playback checker can also test a paused transfer to another device with `--remote DEVICE_ID`.

Use `python tools/check_playback.py --peer /path/to/librespot` to test remote playback controls against a disposable Connect receiver. Its pipe backend discards audio, its private cache lives under `.auth`, and the checker closes it on exit. This allows remote resume, pause and skip checks without playing sound on another device.

Reports and captures are written to `build/evidence`. `pspctl.py shot build/screen.png` captures the app's framebuffer. The dev build's `benchmark.json` reports decoding time for two synthetic 60-second Vorbis files.

The key-failure checker injects one refusal and then three refusals. It verifies a successful retry, a visible error after the bounded retry limit, and recovery on the next playback request. The injection is absent from release builds. Spotify can also refuse keys on a real Connect receiver, causing that receiver to skip tracks and fail the strict next/previous check.

The release checker boots the distribution binary, waits for authentication and the live library, checks that diagnostic state is absent, captures PSP video memory and closes its emulator.

On Linux, native regression tests check Connect queue replacement with AddressSanitizer and UndefinedBehaviorSanitizer, and preserve FIFO ordering among urgent network commands:

```sh
sh tests/player_state.sh
sh tests/net_worker.sh
```

Spotify's internal endpoints can change. The port reuses cspot's AP protocol and Spotivita's login5, spclient and pathfinder integrations. It is an independent project and is not affiliated with Spotify or Sony.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md).

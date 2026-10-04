# spotiPSP

A native Spotify player for the PSP, derived from [Spotivita](https://github.com/klNuno/spotivita) and cspot.

Targets PSP-2000, PSP-3000 and PSP Go with custom firmware and a Spotify Premium account. The current port runs in PPSSPP, with short playback reported on PSP-3000/ARK. Intermittent audio glitches, sustained hardware playback, Wi-Fi stability, battery use and real decoding performance still need validation. PSP-1000 and PSP Street are not supported by this build.

## Features

- Local Ogg Vorbis playback at 96 or 160 kbps, using the integer Tremor decoder.
- Liked Songs and playlists, sorted by Spotify order, A-Z, Z-A or folder path. Sorting retains the selected playlist; the preferred order survives a restart.
- Tracks inside lists, sorted by original Spotify order, title A-Z, title Z-A or artist. Selection and duplicate occurrences are retained; the preference survives a restart.
- Search for songs, artists, albums and playlists. Artist results open popular tracks; albums and playlists open their tracks.
- Cover art, play/pause, previous/next and seeking.
- Spotify Connect observation, remote transport and transfer to this PSP.
- Sign in from Spotify on a phone on the same Wi-Fi, with saved-account reconnect.
- HTTPS with certificate and hostname verification using the bundled CA store.

The interface uses the PSP GPU directly at 480 by 272, with one draw call per text string and a refresh target of about 30 frames per second. Network calls run on workers and reuse HTTPS connections. Normal browsing loads metadata in groups of 12, playback queues in windows of 100, and the PCM ring occupies 256 KiB. Audio primes with 64 KiB and rebuilds that reserve after starvation instead of resuming on each small block.

Browsing keeps a session cache of up to three track lists within 512 KiB and up to 256 metadata entries within 128 KiB. Track lists expire after two minutes and metadata after five. Returning to the library reuses its two-minute snapshot; Select refreshes it and clears the browsing caches. Account data is not cached on disk.

The first title/artist sort prepares the whole list in background batches of at most 32, showing progress while browsing and playback remain available. Bulk requests wait for the audio ring to refill. One complete title snapshot is cached for five minutes within 1 MiB; oversized snapshots are skipped. Square cycles back to Spotify order to cancel preparation. New playback uses the displayed order; a queue already playing keeps its existing order.

## Install on PSP

1. Extract the `spotiPSP` folder from the package into `PSP/GAME/` on the memory stick.
2. Configure a working Wi-Fi connection as network profile 1. WPA2 requires compatible custom firmware support. [wpa2psp](https://github.com/Kethen/wpa2psp) targets 6.61 PRO; its README points ARK users to ARK's integrated support. The emulator does not test this wireless connection.
3. Launch spotiPSP from the PSP's Game menu.
4. Connect your phone to the same Wi-Fi, open Spotify and play a song. Open the device picker and choose `spotiPSP`. The PSP authenticates and saves the account for future launches.

Keep the `assets` folder beside `EBOOT.PBP`, including `cacert.pem`. The current build needs the extra memory available on a 64 MiB PSP. It requests a 32 MiB application heap and leaves memory available for network modules and threads.

## Controls

| Button | Action |
| --- | --- |
| Up / Down | Select a row |
| Cross | Open a list or play the selected track |
| Circle | Return to the library |
| Triangle | Search using the PSP keyboard |
| Square | Cycle playlist sort in the library, change search category, or cycle title/artist sort in a track list |
| Left / Right | Previous / next search page, or seek 10 seconds outside search |
| Start | Play / pause the active device |
| L / R | Previous / next track on the active device |
| Select | Refresh the library and clear its caches, or open playback options outside the library |
| Home | Exit |

Playback options offer 96 / 160 kbps quality and transfer to this PSP. Use Up/Down and Cross to choose, Circle to close. Changing audio quality applies when a track is loaded again. Unavailable Vorbis variants fall back between 96 and 160 kbps. The port does not select 320 kbps.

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

The app advertises a Spotify Connect receiver while its sign-in screen is open. Select `spotiPSP` in Spotify on your phone to authorize the PSP. No password entry or computer helper is needed for this path. The pairing listener closes after receiving credentials, after ten minutes without a pairing, or when you return to the saved account.

The phone and PSP must share a local network that allows device discovery. Guest Wi-Fi isolation, blocked multicast and denied local-network permission in Spotify can prevent the PSP from appearing. Press Cross on the sign-in screen to restart pairing. Discovery, authorization and HTTPS browsing have been reported on PSP-3000/ARK. After an earlier playback shutdown, a subsequent one-minute test produced sound and remained stable; intermittent glitches still need hardware investigation.

A saved account reconnects after a five-second startup screen. Press Cross to continue immediately, or Square during that screen to pair another account. Circle returns to the saved account while pairing. Authentication failure offers retry and phone pairing. The existing account is replaced only after successful authentication.

Account API failure stops startup before the playback receiver is announced. For a rejected HTTPS certificate, keep the bundled CA file in place and press Cross to retry. The app reads the UTC RTC for certificate dates: kernel libc time reported a 1970 date on a PSP whose system menu showed the correct date. The application log records both clocks and HTTP failures. Certificate and hostname verification stay enabled.

To investigate networking without starting audio or receiving playback transfers, create an empty `network-only.flag` beside `EBOOT.PBP`. The app shows "Diagnostic mode: browsing only" after loading the account. Remove the file to restore playback. Each launch retains the preceding journal as `spotipsp.previous.log`.

If local discovery is unavailable, the optional computer helper uses Spotify OAuth in a browser and librespot to obtain reusable credentials. Install librespot first, then run:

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
python tools/check_usability.py
python tools/check_track_sort.py
python tools/check_playback.py
python tools/check_key_failure.py
python tools/check_sign_in.py
python tools/prepare_benchmark.py
python tools/pspctl.py bench
python tools/soak.py --seconds 1800
python tools/emulator.py stop
python tools/check_release.py
```

The soak test plays for 30 minutes at each bitrate. It checks real PCM progress, nonzero audio blocks, underruns, state updates, actual bitrate selection and queue advancement. It takes over playback on the signed-in Spotify account. The track-sort checker exercises normal Square input, duplicate-aware selection, warm title reuse, sorted playback, queue retention and the quality menu. The playback checker can also test a paused transfer to another device with `--remote DEVICE_ID`.

Use `python tools/check_playback.py --peer /path/to/librespot` to test remote playback controls against a disposable Connect receiver. Its pipe backend discards audio, its private cache lives under `.auth`, and the checker closes it on exit. This allows remote resume, pause and skip checks without playing sound on another device.

Reports and captures are written to `build/evidence`. `pspctl.py shot build/screen.png` captures the app's framebuffer. The dev build's `benchmark.json` reports decoding time for two synthetic 60-second Vorbis files.

The key-failure checker injects one refusal and then three refusals. It verifies a successful retry, a visible error after the bounded retry limit, and recovery on the next playback request. The injection is absent from release builds. Spotify can also refuse keys on a real Connect receiver, causing that receiver to skip tracks and fail the strict next/previous check.

The release checker boots the distribution binary, waits for authentication and the live library, checks that diagnostic state is absent, captures PSP video memory and closes its emulator. Run `check_sign_in.py` with no other private emulator active. It temporarily backs up the emulator's account, tests fresh encrypted pairing, retry, saving, switching/canceling and automatic reconnect, then restores the original credentials. It does not test phone discovery or change the physical memory stick.

On Linux, native regression tests check Connect queue replacement with AddressSanitizer and UndefinedBehaviorSanitizer, and preserve FIFO ordering among urgent network commands:

```sh
sh tests/player_state.sh
sh tests/net_worker.sh
sh tests/rtc_clock.sh
sh tests/browse_cache.sh
sh tests/psp_audio.sh
sh tests/pairing.sh
```

The pairing regression needs mbedTLS 2.x development headers and Python's `cryptography` package. It checks the encrypted handshake, MAC rejection, DNS records, HTTP fragmentation, request limits and idle-client expiry using synthetic credentials.

Spotify's internal endpoints can change. The port reuses cspot's AP protocol and Spotivita's login5, spclient and pathfinder integrations. It is an independent project and is not affiliated with Spotify or Sony.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md).

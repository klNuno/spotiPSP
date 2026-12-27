# spotiPSP

A native Spotify player for the PSP, derived from [Spotivita](https://github.com/klNuno/spotivita) and cspot.

It plays Spotify's 320 kbit/s Ogg Vorbis files on a PSP-2000, PSP-3000 or PSP Go with custom firmware. It needs a Spotify Premium account. PSP-1000 (32 MB of memory) and PSP Street (no Wi-Fi) cannot run it.

Sign-in, browsing and short playback were seen on a PSP-3000 with ARK. The current player, its interface and 320 kbit/s have only run in PPSSPP, which does not reproduce the speed of the PSP's processor, WPA2 or the battery. The [hardware test](#hardware-test) settles the speed question in one minute.

## Features

- Local playback at 320, 160 or 96 kbit/s. The app starts at 320. When Spotify has no file at that rate, it takes the nearest one.
- The look of Spotify: Home, Search, Your Library, the queue, and pages in the colour of their cover.
- Liked Songs and playlists, in Spotify's order, A to Z, Z to A or by folder. Songs inside a list, in the list's order, by title or by artist. The choice survives a restart.
- Search for songs, artists, albums and playlists.
- A queue with shuffle, repeat list and repeat song.
- Spotify Connect: see and control what plays on another device, or bring it to the PSP.
- Sign-in from the Spotify app of a phone on the same Wi-Fi. The account is saved.
- Titles in Latin, Greek, Cyrillic, Japanese and Korean. The last two use the PSP's own fonts.

## Install on PSP

1. Copy the `spotiPSP` folder of the package into `PSP/GAME/` on the memory stick, with its `assets` folder.
2. Set up Wi-Fi as network 1 in the PSP's settings. WPA2 needs custom firmware that supports it: ARK includes it, 6.61 PRO needs [wpa2psp](https://github.com/Kethen/wpa2psp). If songs stop, turn off WLAN Power Save in the PSP's Power Save Settings.
3. Start spotiPSP from the PSP's Game menu.
4. On a phone on the same Wi-Fi, play a song in Spotify, open its list of devices and pick `spotiPSP`.

Later starts use the saved account. To change it, press Square while the PSP connects to the Wi-Fi.

## Controls

| Button | In the lists | In the player |
| --- | --- | --- |
| Up, Down, stick | Choose a row. Up from the first song reaches the green play button | |
| Left | Open the menu: Home, Search, Your Library, Queue, Settings | Back 10 seconds |
| Left, Right inside a playlist | Jump four songs | |
| Right | | Forward 10 seconds |
| Cross | Open or play | Play or pause |
| Circle | Back, then the menu | Close the player |
| Square | Change the order, the kind of search, or shuffle in the queue | Shuffle |
| Triangle | Search | Repeat |
| Select | Open the player | Close the player |
| Start | Play or pause | Play or pause |
| L, R | Previous, next song | Previous, next song |

Sound quality, moving the music to this PSP, reloading the library and the hardware test are in Settings.

## Hardware test

Hold R while spotiPSP starts, or open Settings and choose Hardware test. It needs no Wi-Fi and no account. In about a minute it measures the decoder at the three bit rates, decryption, certificates, covers and the display, then plays 20 seconds of 320 kbit/s sound and asks whether it was clean. The results stay on screen and are saved in `PSP/GAME/spotiPSP/hardware-test.json`.

## Build

The toolchain is [PSPDEV v20260901](https://github.com/pspdev/pspdev/releases/tag/v20260901), with GCC 15.2.0 and CMake.

```sh
export PSPDEV=/path/to/pspdev
sh tools/build.sh release
python3 tools/package.py
```

This writes `build/release/EBOOT.PBP` and `dist/spotiPSP.zip`. `sh tools/build.sh dev` adds the command files the checks below use. `BUILD_JOBS` sets the number of jobs (2 by default). The first build also downloads mbedTLS and curl, with their checksums, and compiles only the parts the app uses (`tools/build_deps.sh`).

The fonts and icons in `assets/ui` are drawn by `tools/ui/bake.py`, the sounds in `assets/test` by `tools/make_audio.py`. Both are committed: a build needs neither.

## Check

Native tests, with the address and undefined behaviour sanitizers. `link` and the last five need the mbedTLS 2 headers, and `pairing` Python's `cryptography`:

```sh
for t in player_state player remote connection link net_worker rtc_clock browse_cache psp_audio psp_audio_output sockets semaphore api_retry \
         vorbis audio_chunk read_ahead audio_stream pairing random; do sh tests/$t.sh || break; done
```

`SANITIZE=-fsanitize=thread` looks for data races instead, in `player`, `link`, `read_ahead` and `audio_stream`.

`sh tools/cycles/run.sh build/audio` runs the decoder's MIPS code in a small model of the PSP's processor, with its caches, its slow multiplier and its FPU, and prints the share of 333 MHz each bit rate needs.

In the emulator, without window, sound, network or account:

```sh
sh tools/build_emulator.sh build/emulator
export PPSSPP_HEADLESS=$PWD/build/emulator/out/PPSSPPHeadless
pip install -r tools/requirements.txt
python3 tools/demo.py build/demo        # an invented library
python3 tools/check_ui.py               # menu, sorting, player, queue, saved choices
python3 tools/check_tls.py              # certificates, connections, waits and the Wi-Fi joined again
python3 tools/check_release.py          # the package, and its hardware test
python3 tools/psp.py run build/dev/EBOOT.PBP --seconds 5 --flag ui-demo=play --press 2:select --shot 4:player.png
```

With a signed-in account, and taking over its playback:

```sh
python3 tools/login.py --import /path/to/credentials.json
python3 tools/emulator.py run build/dev/EBOOT.PBP
python3 tools/check_playback.py         # --peer <librespot> adds a silent second device
python3 tools/check_key_failure.py
python3 tools/check_chunk_loss.py
python3 tools/soak.py --seconds 1800
python3 tools/emulator.py stop
python3 tools/check_sign_in.py
python3 tools/check_account_api.py
```

## Sign-in and security

The PSP announces itself on the local network only while the sign-in screen is open, for ten minutes at most. Meanwhile it writes one byte to each address of its network (the first three numbers of its own): on WPA2 the PSP hears nothing sent to everyone, so it has to speak first for a phone to reach it. A guest network that isolates its devices hides it from the phone. `authBlob.json` is worth a password: the package never contains it, nor any log.

Every HTTPS connection checks the certificate and the host name against `assets/cacert.pem`. Dates come from the PSP's clock: if it is wrong, certificates are refused.

An empty `network-only.flag` beside `EBOOT.PBP` keeps the app to browsing, without playback. The log of the previous start is kept as `spotipsp.previous.log`.

Without a phone, `python3 tools/login.py --out /path/to/authBlob.json` signs in through a browser with librespot.

Spotify's internal addresses can change. spotiPSP is not affiliated with Spotify or Sony.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md).

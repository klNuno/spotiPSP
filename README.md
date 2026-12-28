# spotiPSP

A Spotify player for the PSP. Your playlists, your liked songs, search, synced lyrics and 320 kbit/s, on the console itself: no phone and no computer once you are signed in.

<img src="docs/demo.webp" width="720" alt="A tour: Home, a playlist, its order, a song's menu, the library, the player, the lyrics, the light colours">

**[Download](https://github.com/klNuno/spotiPSP/releases)** or [build it](#build). There is no release yet. Until the first one, `spotiPSP.zip` is attached to each [finished build](https://github.com/klNuno/spotiPSP/actions/workflows/build.yml), for those signed in to GitHub.

The pictures come from the program running in PPSSPP, with invented songs.

## What you need

- A PSP with custom firmware. ARK is the one it is tested with.
- Spotify Premium.
- A 2.4 GHz Wi-Fi. WPA2 needs a firmware that supports it: ARK does, 6.61 PRO needs [wpa2psp](https://github.com/Kethen/wpa2psp).

| Console | |
| --- | --- |
| PSP-3000 | The one it is made on: sign-in, browsing and playback seen there |
| PSP-2000, PSP Go | The same memory and processor. Not tried |
| PSP-1000 | Fits in its 24 MB in the emulator, with a playlist of 3,764 songs open. Not tried on a real one |
| PSP Street | No Wi-Fi |

PPSSPP does not show how fast a real PSP is. The [hardware test](#hardware-test) measures yours in one minute.

## Install

1. Copy the `spotiPSP` folder to `PSP/GAME/` on the memory stick.
2. Set up your Wi-Fi in the PSP's own Network Settings, in Infrastructure Mode.
3. Start spotiPSP from the Game menu.
4. On a phone on the same Wi-Fi, play a song in Spotify, open its list of devices and choose `spotiPSP`.

The account is saved: this is done once. For another account, hold Square while spotiPSP starts.

## What it does

| | |
| --- | --- |
| ![Home](docs/home.png) | ![The full player](docs/player.png) |
| **Home.** Your playlists, those last played on this PSP first. | **Player.** Select raises it from anywhere. |
| ![Lyrics](docs/lyrics.png) | ![A playlist](docs/playlist.png) |
| **Lyrics.** Down in the player. They follow the song; choose a line and Cross plays from there. | **Playlists.** At once from the memory stick, then brought up to date. |
| ![The orders of a playlist](docs/sort.png) | ![The menu](docs/menu.png) |
| **Order.** Recently added, title, artist or album, both ways. Each playlist keeps its own. | **Menu.** Left, from any page, without leaving it. |
| ![What can be done with a song](docs/song.png) | ![The light colours](docs/light.png) |
| **A song.** Triangle: add it to the queue, go to its artist or its album. | **Dark or light.** In Settings. |

- 320, 160 or 96 kbit/s.
- A queue with shuffle, repeat list and repeat song.
- Search for songs, artists, albums and playlists.
- Spotify Connect: see and drive what plays on another device, or bring it to the PSP.
- Japanese and Korean titles, with the PSP's own fonts.
- Joins the Wi-Fi again when it drops, and goes on with the song.
- Pauses when the headphones come out or the console goes to sleep.
- Settings says when a newer version is out.

## Buttons

| Button | In the lists | In the player |
| --- | --- | --- |
| Up, Down, stick | Choose. Hold to go faster | Lyrics, then their lines |
| Left | The menu | Back 10 seconds |
| Right | What can be done with the song | Forward 10 seconds |
| Cross | Open, play | Play or pause, or play from the chosen line |
| Circle | Back, then the menu | Back to the cover, then to the lists |
| Triangle | What can be done with the song, or search | Repeat |
| Square | Order, kind of search, shuffle in the queue | Shuffle |
| Select | Open the player | Close it |
| Start | Play or pause | Play or pause |
| L, R | Start of the song then the one before, next song | The same |

## When something goes wrong

- Songs stop: turn off WLAN Power Save in the PSP's Power Save Settings, and move closer to the router.
- The phone does not list `spotiPSP`: a guest network hides devices from each other. Use the main one.
- "The date is wrong": set the PSP's clock. Secure connections depend on it.
- Anything else: `spotipsp.log`, beside the program, tells what happened. It never holds your account. The one of the start before is `spotipsp.previous.log`.

### Hardware test

Hold R while spotiPSP starts, or choose it in Settings. No Wi-Fi and no account needed. In about a minute it measures the decoder at the three bit rates, decryption, certificates, covers and the screen, then plays 20 seconds of 320 kbit/s sound and asks whether it was clean. The results are saved in `hardware-test.json`.

## Security

`authBlob.json`, beside the program, is worth a password: never share it. The package and the logs never contain it.

Every connection checks the certificate and the name of the server against `assets/cacert.pem`. The PSP announces itself on the local network only while the sign-in screen is open, for ten minutes at most. Meanwhile it writes one byte to each address of its network: on WPA2 the PSP hears nothing sent to everyone, so it has to speak first for a phone to find it.

Once per start, spotiPSP asks GitHub for the address of the latest release. Nothing about you or the console is sent.

Without a phone, `python3 tools/login.py --out /path/to/authBlob.json` signs in through a browser with librespot.

## Build

The toolchain is [PSPDEV v20260901](https://github.com/pspdev/pspdev/releases/tag/v20260901), with CMake.

```sh
export PSPDEV=/path/to/pspdev
sh tools/build.sh release
python3 tools/package.py                # dist/spotiPSP.zip
```

The first build downloads mbedTLS and curl, with their checksums, and compiles only the parts the program uses. Fonts, icons and test sounds are committed: `tools/ui/bake.py` and `tools/make_audio.py` made them.

<details>
<summary>Check a change</summary>

Native tests, with the address and undefined behaviour sanitizers. `.github/workflows/build.yml` runs them all; those of the network and the sound need the mbedTLS 2 headers, and `pairing` Python's `cryptography`:

```sh
sh tests/songs.sh                       # or any other of tests/*.sh
SANITIZE=-fsanitize=thread sh tests/player.sh        # data races: also link, read_ahead, audio_stream
```

In the emulator, without window, sound, network or account:

```sh
sh tools/build_emulator.sh build/emulator
export PPSSPP_HEADLESS=$PWD/build/emulator/out/PPSSPPHeadless
pip install -r tools/requirements.txt
sh tools/build.sh dev                   # adds the command files these use
python3 tools/demo.py build/demo        # an invented library
python3 tools/check_ui.py               # menu, orders, lyrics, player, queue, a PSP-1000's memory
python3 tools/check_library.py          # long lists and lost requests, from an invented Spotify
python3 tools/check_recovery.py         # what changes under the interface
python3 tools/check_tls.py              # certificates, connections, the Wi-Fi joined again
python3 tools/check_release.py          # the package, and its hardware test
python3 tools/tour.py                   # the film and the pictures of this page
```

`sh tools/cycles/run.sh build/audio` runs the decoder in a small model of the PSP's processor and prints the share of 333 MHz each bit rate needs.

With a signed-in account, and taking over its playback: `tools/login.py --import`, `tools/emulator.py run build/dev/EBOOT.PBP`, then `check_playback.py`, `check_key_failure.py`, `check_chunk_loss.py` or `soak.py`. `check_sign_in.py` and `check_account_api.py` start the emulator themselves.

An empty `network-only.flag` beside `EBOOT.PBP` keeps the program to browsing.

</details>

## Credits and license

The player is a port of [cspot](https://github.com/feelfreelinux/cspot), by way of [Spotivita](https://github.com/klNuno/spotivita). GPL-3.0-or-later: see [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md).

Not affiliated with Spotify or Sony. Spotify's internal addresses can change, and stop it from working.

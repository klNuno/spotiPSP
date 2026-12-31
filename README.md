# spotiPSP

Your Spotify Premium account on a PSP. Your playlists, your liked songs, search, synced lyrics and 320 kbit/s, on the console itself: no phone and no computer once you are signed in.

<img src="docs/demo.webp" width="720" alt="A tour: Home, a playlist, its order, a song's menu, the library, the player, the lyrics, the light colours">

> [!WARNING]
> spotiPSP is experimental, and it needs Spotify Premium.
>
> Even with Premium, your songs may not play. Spotify is closing players like this one to more and more accounts, old ones included, and nobody has found a way around it. You would still sign in and browse, then spotiPSP says that Spotify refuses the songs.
>
> Spotify has not approved this program: use it at your own risk.

Tried it? [Tell us how it went](https://github.com/klNuno/spotiPSP/issues/new/choose), even when everything worked. It was made on one PSP-3000, so every other console, router and account teaches us something.

**[Download](https://github.com/klNuno/spotiPSP/releases/latest)** `spotiPSP.zip`, or [build it](#build).

The pictures come from the program running in PPSSPP, with invented songs.

## What you need

- A PSP with custom firmware. ARK is the one it is tested with.
- A Premium account that Spotify still serves here, and only a try tells. Spotify is retiring the kind of device spotiPSP passes for: it [told a Volumio user](https://community.volumio.com/t/2026-spotify-plugin/77605/30) that only the accounts that played on one within the last year keep it, such as an older connected speaker or a player built on librespot. New accounts are refused, and [more and more of the others](https://github.com/librespot-org/librespot/issues/1649) too: [one from 2020](https://github.com/klNuno/spotiPSP/issues/7) is.
- A 2.4 GHz Wi-Fi, open, WEP, WPA or WPA2. No PSP can do WPA3 alone: choose WPA2/WPA3 on the router. WPA2 needs a firmware that supports it: ARK does, 6.61 PRO needs [wpa2psp](https://github.com/Kethen/wpa2psp).

| Console | |
| --- | --- |
| PSP-3000 | The one it is made on: sign-in, browsing and playback seen there |
| PSP-2000 | Whole player checked in an emulator that takes its place. Not tried on a real one |
| PSP Go | The same. On [a real one](https://github.com/klNuno/spotiPSP/issues/7), sign-in and the library work; no song could be tried |
| PSP-1000 | Checked in the emulator too, in its 24 MB, with a playlist of 3,764 songs open. Not tried on a real one |
| PSP Street | No Wi-Fi, so no music: it says so |

The emulator does not show how fast a real PSP is, nor how good its Wi-Fi. The [hardware test](#hardware-test) measures yours in one minute: hold R at the start. If you own one of those, [send us its results](https://github.com/klNuno/spotiPSP/issues/new?template=1-feedback.yml).

## Install

1. Unzip `spotiPSP.zip` and copy the `spotiPSP` folder to `PSP/GAME/` on the memory stick. To update, copy it over the old one: the account and the settings stay.
2. Start spotiPSP from the Game menu. If the PSP knows no Wi-Fi yet, Square opens its own window to add one.
3. On a phone on the same Wi-Fi, play a song, open the list of devices and choose `spotiPSP`.

The account is saved: this is done once. For another account, hold Square while spotiPSP starts.

## What it does

| | |
| --- | --- |
| ![Home](docs/home.png) | ![The full player](docs/player.png) |
| **Home.** What you played last, on the PSP or elsewhere, then your playlists. | **Player.** Select raises it from anywhere. Up likes the song. |
| ![Lyrics](docs/lyrics.png) | ![A playlist](docs/playlist.png) |
| **Lyrics.** Down in the player. They follow the song; choose a line and Cross plays from there. | **Playlists.** At once from the memory stick, then brought up to date. |
| ![The orders of a playlist](docs/sort.png) | ![The menu](docs/menu.png) |
| **Order.** Recently added, title, artist or album, both ways. Each playlist keeps its own. | **Menu.** Left, from any page, without leaving it. |
| ![What can be done with a song](docs/song.png) | ![The light colours](docs/light.png) |
| **A song.** Triangle: like it, add it to the queue, go to its artist or its album. | **Dark or light.** In Settings. |
| ![The equalizer](docs/equalizer.png) | ![A search](docs/search.png) |
| **Equalizer.** Five bands, or a curve ready made. | **Search.** Songs, artists, albums and playlists, with the PSP's keyboard. |

- 320, 160 or 96 kbit/s.
- Liked Songs: add one or take it out, from the player or from any list.
- A queue with shuffle, repeat list and repeat song. Triangle moves a song in it, or removes it.
- A sleep timer, by minutes or at the end of the playlist. The console also goes to sleep when nothing plays: after 10 minutes, or what you choose.
- See and drive what plays on another device, or bring it to the PSP.
- Japanese and Korean titles, with the PSP's own fonts.
- Joins the Wi-Fi again when it drops, and goes on with the song.
- Pauses when the headphones come out or the console goes to sleep. The remote of the PSP headphones works.
- Settings says when a newer version is out.

## Buttons

| Button | In the lists | In the player |
| --- | --- | --- |
| Up, Down, stick | Choose. Hold to go faster | Up likes the song. Down: lyrics, then their lines |
| Left | The menu | Back 10 seconds |
| Right | What can be done with the song | Forward 10 seconds |
| Cross | Open, play | Play or pause, or play from the chosen line |
| Circle | Back, then the menu | Back to the cover, then to the lists |
| Triangle | What can be done with the song, or search | Repeat |
| Square | Order, kind of search, shuffle in the queue | Shuffle |
| Select | Open the player | Close it |
| Start | Play or pause | Play or pause |
| L, R | Start of the song then the one before, next song | The same |

On a console where Circle confirms, as in Japan, Circle and Cross change places here too.

## When something goes wrong

- Songs stop: turn off WLAN Power Save in the PSP's Power Save Settings, and move closer to the router.
- The phone does not list `spotiPSP`: a guest network hides devices from each other. Use the main one.
- "Refused by Spotify": the account is one of those that Spotify no longer serves [in this kind of player](#what-you-need). Nothing on the PSP changes that, and another program built on librespot would get the same answer. Up to 0.1.1 the message was "No songs for this account".
- "Not Premium": Spotify plays nothing here for a free account.
- "The date is wrong": set the PSP's clock. Secure connections depend on it.
- Anything else: `spotipsp.log`, beside the program, tells what happened. It never holds your account, but it does name the songs you played. The one of the start before is `spotipsp.previous.log`. Attach both to a [bug report](https://github.com/klNuno/spotiPSP/issues/new?template=2-bug.yml).

### Hardware test

Hold R while spotiPSP starts, or choose it in Settings. No Wi-Fi and no account needed. In about a minute it measures the decoder at the three bit rates, decryption, certificates, covers and the screen, then plays 20 seconds of 320 kbit/s sound and asks whether it was clean. The results are saved in `hardware-test.json`.

## Security

`authBlob.json`, beside the program, is worth a password: never share it. The package and the logs never contain it.

Every connection checks the certificate and the name of the server against `assets/cacert.pem`. The PSP announces itself on the local network only while the sign-in screen is open, for ten minutes at most. Meanwhile it writes one byte to each address of its network: on WPA2 the PSP hears nothing sent to everyone, so it has to speak first for a phone to find it.

Once per start, spotiPSP asks GitHub for the address of the latest release. Nothing about you or the console is sent.

Without a phone, `python3 tools/login.py --out /path/to/authBlob.json` signs in through a browser with librespot.

## Build

The toolchain is [PSPDEV v20261203](https://github.com/pspdev/pspdev/releases/tag/v20261203), with CMake.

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
python3 tools/check_library.py          # long lists and lost requests, from an invented server
python3 tools/check_consoles.py         # each PSP, and what can go wrong there: headphones, sleep, Wi-Fi, memory stick
python3 tools/check_play.py             # songs from an invented access point, lost and damaged parts included
python3 tools/check_recovery.py         # what changes under the interface
python3 tools/check_tls.py              # certificates, connections, the Wi-Fi joined again
python3 tools/check_release.py          # the package, and its hardware test
python3 tools/tour.py                   # the film and the pictures of this page
```

`sh tools/cycles/run.sh build/audio` runs the decoder in a small model of the PSP's processor and prints the share of 333 MHz each bit rate needs, and the equalizer.

With a signed-in account, and taking over its playback: `tools/login.py --import`, `tools/emulator.py run build/dev/EBOOT.PBP`, then `check_playback.py`, `check_key_failure.py`, `check_chunk_loss.py` or `soak.py`. `check_sign_in.py` and `check_account_api.py` start the emulator themselves.

An empty `network-only.flag` beside `EBOOT.PBP` keeps the program to browsing.

</details>

## Contributing

Results from other consoles, bug reports and fixes are all welcome: [CONTRIBUTING.md](.github/CONTRIBUTING.md) says how. For a security problem, see [SECURITY.md](.github/SECURITY.md).

## Credits and license

The player is a port of [cspot](https://github.com/feelfreelinux/cspot), by way of [Spotivita](https://github.com/klNuno/spotivita).

Copyright (C) 2026 meetsu. cspot: Copyright (C) 2020 feelfreelinux & alufers. GPL-3.0-or-later: see [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md).

Not affiliated with Spotify or Sony. The addresses it uses are not public: they can change, and stop it from working.

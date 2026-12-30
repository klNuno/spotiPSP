# Third-party code and assets

spotiPSP is licensed under GPL-3.0-or-later: `LICENSE`.

Copyright (C) 2026 meetsu. cspot: Copyright (C) 2020 feelfreelinux & alufers.

Not affiliated with Spotify or Sony.

## Source of this program

https://github.com/klNuno/spotiPSP, at the tag of the version shown in Settings, with a `v` before it. It holds everything below, except the libraries of the last table.

## In the repository and in the program

| Component | Source | Version | License |
| --- | --- | --- | --- |
| Spotivita | [klNuno/spotivita](https://github.com/klNuno/spotivita) | `31062a7`: API, login5, catalog, protobuf parsing, Connect observer and worker model | GPL-3.0-or-later |
| cspot | [michal4132/cspot](https://github.com/michal4132/cspot) | `fedf7fcefafde024642f9dbdd9591828ac391b32`, modified: `vendor/cspot/CHANGES.md` | GPL-3.0-or-later, `licenses/cspot.txt` |
| cspot, older parts | [feelfreelinux/cspot](https://github.com/feelfreelinux/cspot) | `fe14a05`, modified, in `vendor/cspot/support` | GPL-3.0-or-later, `licenses/cspot.txt` |
| Protocol definitions, all but identical to librespot's | [librespot-org/librespot](https://github.com/librespot-org/librespot) | As cspot has them, in `vendor/cspot/protobuf` | MIT, `licenses/librespot.txt` |
| Tremor, low-memory branch | [Xiph.Org](https://gitlab.xiph.org/xiph/tremor) | `89a7534bf2e70112e0354452b17a78675ca92dbf`, multiplications, inverse MDCT and Huffman reading rewritten for the PSP | BSD-3-Clause, `licenses/Tremor.txt` |
| cJSON | [DaveGamble/cJSON](https://github.com/DaveGamble/cJSON) | 1.7.19 | MIT, `licenses/cJSON.txt` |
| nanopb | [nanopb/nanopb](https://github.com/nanopb/nanopb) | 0.4.9.3 | Zlib, `licenses/nanopb.txt` |
| stb_image | [nothings/stb](https://github.com/nothings/stb) | 2.34 | MIT or public domain, `licenses/stb.txt` |
| Figtree | [erikdkennedy/figtree](https://github.com/erikdkennedy/figtree) | 2.002, TTFs in `tools/ui`, drawn into `assets/ui/*.fnt` | OFL-1.1, `licenses/Figtree.txt` |
| Manrope | [googlefonts/manrope](https://github.com/googlefonts/manrope) | 4.505, the Cyrillic and Greek letters of the same files | OFL-1.1, `licenses/Manrope.txt` |
| Certificates | [Mozilla, extracted by curl](https://curl.se/docs/caextract.html) | Date in `assets/cacert.pem` | MPL-2.0, https://mozilla.org/MPL/2.0/ |

Spotivita began as a fork of cspot_vita by Michał Bogdziewicz (michal4132).

## Linked into the program

`tools/build_deps.sh` fetches the first two, with their checksums. The others come with [PSPDEV v20261203](https://github.com/pspdev/pspdev/releases/tag/v20261203).

| Component | Source | Version | License |
| --- | --- | --- | --- |
| Mbed TLS | [Archive](https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/v2.28.10.tar.gz) | 2.28.10, its network layer adapted in `tools/mbedtls_psp.c` | Apache-2.0 or GPL-2.0-or-later, `licenses/mbedTLS.txt` |
| curl | [Archive](https://github.com/curl/curl/releases/download/curl-7_64_1/curl-7.64.1.tar.gz) | 7.64.1 | curl, ISC for two files, `licenses/curl.txt` |
| pspsdk | [pspdev/pspsdk](https://github.com/pspdev/pspsdk) | `6958d673dc3f52e90c52e8f45ab079ec2941a04a` | BSD-3-Clause, `licenses/pspsdk.txt` |
| newlib | [pspdev/newlib](https://github.com/pspdev/newlib) | `2a0f1a4496dca7369475764b7955b30ada3df773` | BSD and others, `licenses/newlib.txt` |
| pthread-embedded | [pspdev/pthread-embedded](https://github.com/pspdev/pthread-embedded) | `47a5f4d2504810f5f61750e06abcc0e5c28b7962` | LGPL-2.0-or-later, `licenses/pthread-embedded.txt` |
| libstdc++ and libgcc | [pspdev/gcc](https://github.com/pspdev/gcc) | `1a33997924916ff5a6f61b64179ff9c8921f46c6` | GPL-3.0-or-later with the GCC Runtime Library Exception 3.1 |

## Not in the program

`tools/ppsspp/consoles.patch` changes [PPSSPP](https://github.com/hrydgard/ppsspp) 2.0.2 and is under its licence, GPL-2.0-or-later. PPSSPP and the compiler are downloaded apart. The messages generated from the protocol definitions are committed, so a build needs no protobuf generator.

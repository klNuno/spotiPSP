# Third-party code and assets

spotiPSP is licensed under GPL-3.0-or-later. Component notices below also apply.

| Component | Source | Version or snapshot | License |
| --- | --- | --- | --- |
| Spotivita application code | [klNuno/spotivita](https://github.com/klNuno/spotivita) | `31062a7`, API, login5, catalog, protobuf parsing, Connect observer and worker model | GPL-3.0-or-later through its cspot lineage |
| cspot | [michal4132/cspot](https://github.com/michal4132/cspot) | `fedf7fcefafde024642f9dbdd9591828ac391b32`, with the Spotivita patches and PSP changes | GPL-3.0-or-later, `vendor/cspot/LICENSE.md` |
| bell | [feelfreelinux/bell](https://github.com/feelfreelinux/bell) | `4beaacf8c917255b6ac8219e82bc7a3c920a9b62`, with platform changes | See retained component notices |
| Tremor low-memory Vorbis decoder | [Xiph.Org](https://gitlab.xiph.org/xiph/tremor) | `89a7534bf2e70112e0354452b17a78675ca92dbf` | BSD, `vendor/cspot/bell/tremor/COPYING` |
| cJSON | [DaveGamble/cJSON](https://github.com/DaveGamble/cJSON) | `203a0dec6ff06e3842fa23a1bc9825aecf56b381` | MIT, retained in source |
| nanopb | [nanopb/nanopb](https://github.com/nanopb/nanopb) | `16700641fed4514889cea6eec8df0c3d52c19a34` | zlib, `vendor/cspot/bell/nanopb/LICENSE.txt` |
| stb_image | [nothings/stb](https://github.com/nothings/stb) | Version recorded in the vendored header | MIT or public domain, notice in the header |
| Saira Semi Condensed | [Omnibus-Type/Saira](https://github.com/Omnibus-Type/Saira) | Static TTFs in `tools/ui`, drawn into `assets/ui/*.fnt` | SIL OFL 1.1, `licenses/Saira.txt` |
| Sofia Sans Semi Condensed | [lettersoup/Sofia-Sans](https://github.com/lettersoup/Sofia-Sans) | Static TTFs in `tools/ui`: the Cyrillic and Greek letters of the same files | SIL OFL 1.1, `licenses/SofiaSans.txt` |
| CA certificate bundle | [curl CA extract](https://curl.se/docs/caextract.html) | Date recorded in `assets/cacert.pem` | Mozilla CA store terms |

The PSP build links PSPDEV's curl, mbedTLS, zlib, newlib and PSP SDK libraries. Their upstream licenses apply. PPSSPP and the PSPDEV compiler are development tools downloaded separately and are not included in the application package.

The cspot snapshot keeps its generated protobuf messages so building the application does not require a protobuf generator. Tremor's multiplications, inverse MDCT and Huffman reading are rewritten for the PSP's processor. Other PSP-specific changes cover networking timeouts, thread stacks, PCM buffering, Connect transfer handling and bounded audio quality selection.

# The Vorbis decoder's kernels in Blood

**Verdict: Blood stays 2 to 4 % behind the best C, so the option is OFF. The work still pays: the new C decoder costs 38 % less than the one before it.**
Both versions share one algorithm, found while writing the Blood one, and give the same samples to the bit.
At 320 kbit/s the whole decode takes 5.44 % of a 333 MHz Allegrex in C and 5.56 % with the Blood kernels, against 8.77 % before.
These figures come from the cycle model in `tools/cycles`. No real PSP has run this code.

## Numbers

Whole decode, share of 333 MHz, low / mid / high estimate:

| | C before, `-O2` | Best C, `-O3` | Blood kernels, rest at `-O3` |
|---|---|---|---|
| 96 kbit/s | 6.39 / 6.98 / 9.29 | 3.47 / 3.94 / 5.61 | 3.60 / 4.09 / 5.79 |
| 160 kbit/s | 7.00 / 7.67 / 10.17 | 3.98 / 4.54 / 6.37 | 4.11 / 4.69 / 6.57 |
| 320 kbit/s | 8.01 / 8.77 / 11.50 | 4.78 / 5.44 / 7.46 | 4.90 / 5.56 / 7.61 |
| Decoder in the cycle model, text bytes | 97,096 | 126,328 | 126,864 |
| `EBOOT.PBP`, dev build | not built | 3,180,507 | 3,181,419 |
| Free memory in the hardware test | not measured | 21,550.5 KB | 21,550.0 KB |

`-O3` does not help the decoder before: 8.83 % mid at 320.

Moving the transform's 4 KB work buffer from static memory to the stack changed either side by up to 2 %, so a gap that small says little.

By function at 320 kbit/s, mid estimate, share of 333 MHz, measured before that move (totals 5.35 and 5.56). "Before" splits the work differently, so its rows are sums.

| | C before | Best C | Blood | Instructions, C / Blood (M) |
|---|---|---|---|---|
| Residue loop | 2.03 with its caller | 1.113 | **1.090** | 21.78 / 21.39 |
| Its caller, `vorbis_book_decodevv_add` | above | 0.423 | 0.445 | 7.59 / 7.57 |
| Transform, 2048 block | 3.31 for both blocks | **0.963** | 1.006 | 18.71 / 19.20 |
| Transform, 256 block | above | **0.187** | 0.206 | 4.12 / 4.29 |
| Overlap and window, 2048 | 0.98 for all of it | **0.289** | 0.322 | 4.82 / 5.28 |
| Overlap and window, 256 | above | **0.107** | 0.128 | 2.17 / 2.38 |
| Floor curve | 0.68 | **0.348** | 0.389 | 7.42 / 8.72 |

## Why Blood is behind

Six kernels, one win. The generated code shows three reasons:

- **Checks.** Index tests that never fire remain in two kernels, because LLVM could not derive them from the loop bounds: one per vector of four numbers and three per vector of eight in the residue, one per four values and one per leftover value in the floor.
- **Instruction order.** LLVM 18 has no Allegrex model. psp-gcc has one, and leaves no FPU wait in the overlap where LLVM leaves 0.25 M cycles.
- **Addresses.** In the overlap LLVM adds up seven addresses from two counters on each turn and tests for the end twice. GCC steps six pointers and tests once.

About a third of the gap is not in the kernels: other code shares the instruction cache with them and lands elsewhere.
Closing it would take an Allegrex processor in LLVM (latencies, `max`, `min`, `cvt.s.w` from memory) and slices of fixed length in Blood, so that the last checks go. Any better algorithm would go back to C and help both.

## What gained how much

At 320 kbit/s, mid estimate. In C, from 8.77:

- One complex FFT (8x8x8 or 8x8) in single floats between two rotations, floor and window in floats: 6.09.
- Residue of a partition in one inner loop, with the bit position in a register: 5.41.
- Samples outside the overlap four at a time: 5.35.

In Blood, from 6.65 with the first float kernels:

- The residue loop, and a scheduling pass on the IR (`tools/order.py`): 6.20.
- Calls that skip the export wrapper (`tools/direct.py`): 6.03. The wrapper checks each buffer again at each call, 70 instructions for the residue.
- LLVM's in-order scheduler after register allocation, and its two delay slot searches that are off by default: 5.71.
- Indices written so that LLVM proves them, in the transform and the floor: 5.58. Overlap written by stages: 5.56.

No gain: GCC's `-fschedule-insns`, LLVM's top-down scheduling, a wider scheduling window, unrolling every loop by four.

## Samples

The checksums change, under the second rule: at most 1 LSB from the decoder before, and a smaller error.
Against a double-precision decoder (error before, then now):

| File | rms | Worst | Largest change | Samples changed |
|---|---|---|---|---|
| 96 | 0.577, 0.382 | 1.534, 0.752 | 1 LSB | 24.8 % |
| 160 | 0.578, 0.382 | 1.522, 0.752 | 1 LSB | 25.0 % |
| 320 | 0.577, 0.382 | 1.681, 0.755 | 1 LSB | 24.9 % |
| Loud synthetic music, ffmpeg, `-q:a 7` | 0.577, 0.382 | 1.585, 0.752 | 1 LSB | 24.8 % |
| The same kind, 73 % of samples at full scale | 0.299, 0.198 | 1.102, 0.754 | 1 LSB | 6.7 % |

## Damaged files

80 files cut or altered, with valid page checksums so that the damage reaches the decoder; 45 are refused at the header, 35 decode.

- C under AddressSanitizer and UBSan (shifts and signed overflow excepted): clean. The decoder before wrote past its stack on one of them; `_make_words` now refuses impossible code trees.
- C and Blood in the cycle model: same samples and same result on all 80, no trap.
- C on the host with invalid, overflow, underflow and division exceptions armed: none raised.

## Build

`-DSPOTIPSP_BLOOD=ON` adds `vorbis.s` to the build. It needs PSPDEV only.

```sh
bash experiments/blood/build.sh          # regenerates vorbis.s from decoder/*.blood
bash experiments/blood/build.sh --check  # for CI: fails if it differs by one byte
```

The script fetches 193 MB on first use, each file pinned by SHA-256: Blood 0.0.23 and LLVM 18.1.3 from Ubuntu 24.04. From an empty folder the check takes 15 s, download included.
Blood has no MIPS target, so the script asks it for wasm32 LLVM IR, rewrites the target, optimises, and lets `llc` print assembly for psp-as. `vorbis.s` has no branch in a delay slot and no instruction the Allegrex lacks.
The kernels trust their C caller for valid, separate buffers, as `restrict` does. Every check inside them stays.

The hardware test passes in PPSSPP with the option ON and OFF, both built from a fresh clone: checksums right, 858 blocks played, no gap.

## Not verified

- A real PSP. The gain rests on an FPU latency of 5 cycles, taken from GCC's table for the Allegrex and never measured. PPSSPP says nothing about cycles.
- The check on an ubuntu-24.04 runner: it ran on another Linux.

The first try, a cover wash in Blood, is in commit 3df57af.

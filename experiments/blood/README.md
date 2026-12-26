# Blood on the PSP: `Ambient::wash`

**Verdict: no, do not ship it. It works and it is as fast as today's C++, but it is not as good overall.**
The output is bit-identical, bounds checks included, at 2.96 Mcycles against 3.03 (2 % fewer, in a simulator whose latencies are estimates).
Three things decide against it:

- The linked code is 1.9 times larger (3,338 bytes against 1,742).
- Blood has no 32-bit MIPS target. The build rewrites its wasm32 LLVM IR with `sed` and crosses the ABI with a hand-written assembly stub. Any Blood release can break that.
- The C++ has more left to gain: the same file at `-O3` takes 2.53 Mcycles, 15 % fewer than Blood.

The wash runs once per cover and takes about 9 ms at 333 MHz either way, so there is no speed problem to solve.

## Numbers

noise, 300 x 300, one call in the Allegrex cycle simulator. All rows give the same bytes as the host C++ on 15 images (gradient, noise, black, white, stripes at 300x300, 64x64 and 61x47).

| | C++ `-O2` | Blood, route b (IR to LLVM MIPS) | Blood, route a (wasm2c) | C++ `-O3` |
|---|---|---|---|---|
| Cycles low / mid / high (M) | 2.793 / 3.031 / 3.873 | 2.743 / 2.962 / 3.755 | 8.282 / 9.329 / 11.325 | 2.320 / 2.530 / 3.270 |
| Instructions | 2,053,944 | 2,032,485 | 7,193,608 | 1,652,747 |
| Text + data linked, runtime included (bytes) | 1,742 | 3,338 | 19,290 | 2,222 |
| Static memory (bytes) | 0 | 24 | 524,288 of wasm memory, image and output inside | 0 |
| Stack (bytes) | 13,168 | 13,248 | 208, plus 16 KiB reserved in the wasm memory | 13,144 |
| Build steps after the source | 1 | 7: check, IR, link, retarget, opt, llc, psp-as | 3: module, wasm2c, psp-gcc | 1 |
| Extra CI download | none | 201 MB (134 Blood, 67 LLVM 18) | 182 MB | none |

Size is the ELF minus the same harness with an empty wash. It includes `memset` where it is called, which the application links anyway.

## In the application, in PPSSPP

`src/Ambient.cpp` replaced by `experiments/blood/Ambient.cpp` in the dev build, on the invented library: both covers' washes have the same checksum as in C++, and the player's screen is the same to the pixel.

| | Blood | C++ `-O3`, as shipped |
|---|---|---|
| 300 x 300 cover | 6,104 us | 4,964 us |
| 16 x 16 disc at start-up | 3,157 us | 2,760 us |
| `EBOOT.PBP` | 3,140,307 bytes | 3,138,019 bytes |

```sh
PSPDEV=... bash experiments/blood/build.sh
psp-cmake -S . -B build/blood -DSPOTIPSP_DEVKIT=ON -DSPOTIPSP_BLOOD=$PWD/experiments/blood/out/blood && cmake --build build/blood
```

## What the source needed

| Blood source, route b | Mid cycles | Code | Stack |
|---|---|---|---|
| First natural version (`variants/first`) | 8.115 M | 5,794 | 19,400 |
| Final, overflow checks left on (`variants/trap`) | 7.822 M | 4,734 | 13,248 |
| Final, `@overflow(wrap)` on two functions (`blood/`) | 2.962 M | 3,338 | 13,248 |

- Overflow checks are on by default, release builds included. Here they multiply the time by 2.6.
- `let r0 = line[i]` silently copies 1,536 bytes when the element is an array of plain values. Neither `check` nor `lint` says so.
- The pixel loop is written so that LLVM can drop the three checks per pixel. Written with `while i + 4 <= row.len()`, it kept a 64-bit index and cost more.
- `-enable-misched -post-RA-scheduler` in `llc` saves about 9 %. LLVM has no Allegrex model.

Clarity: the Blood is close to the C++ line for line, 101 non-empty lines against 55 because it is less dense. It has no imports, no allocation and no unsafe block.

## What works

- The release binary 0.0.23 (SHA-256 pinned in `build.sh`). It was not built from the checkout.
- Both routes, without changing the compiler. A buffer one row short stops in `__blood_trap_bounds_check_id`; the C++ would read past it.
- The Blood object was byte-identical from two folders with separate caches on this machine: `blood.o` SHA-256 `0f7705706bc8c1c1a7fefe3740104f519010a60ace70f45cbeda95e50a7de4b2`.
- A full build from nothing, downloads included, took 44 s here.

## What blocked, with the exact text

| Problem | Text | Way round |
|---|---|---|
| Signed index | `rejected invalid_index_type: expected `u64`, found `i32`` | `u32` everywhere |
| Plain ranges are `u64` | `rejected type_mismatch: expected `u32`, found `u64`: convert it with `.to_u32()`` | `0u32..3` |
| `--emit ir` on a library | `error: [lower] rejected emit: program entry takes no parameters (entry)` | A small `main` that calls `wash` |
| That `main` calling an export | `rejected service_wiring: a `@c_fn` or `@export` function can be called from Blood only in its own package [...]` | Name it as `entry` in `package.blood` |
| No Clang | `rejected emit: could not start /nonexistent; [...] Blood requires Clang 16+` | Clang is needed even for `--emit ir` |
| wasm stack fixed at 1 MiB, no option (route a) | none | A linker wrapper adding `-z stack-size=16384` |
| ABI: LLVM has o32, psp-gcc uses EABI | none, it would fail silently from the fifth argument | `harness/abi.S` |

## Missing or unsafe for this use

- No MIPS target, no freestanding 32-bit C library output (`staticlib` is arm64 Apple and Linux only). Only `wasm32` is 32-bit.
- The retarget turns thread-locals into globals: only one thread at a time may call the module.
- A trap is a `break` instruction: on the console it would crash the player, with no message on screen.
- Pre-alpha: no compatibility promise before 1.0, so each update means checking the `sed` step again.
- The IR is raw wasm32. It is valid here because pointer size and alignments match o32; code using SIMD or growing its memory would not pass.

## Not verified

- No console run: cycles come from the simulator, and PPSSPP does not reproduce the Allegrex's speed.
- Not run on a GitHub runner. The LLVM packages are the ubuntu-24.04 ones, but they ran on Debian 13.

## Reproduce

```sh
cd experiments/blood
export PSPDEV=/path/to/pspdev
bash build.sh                 # fetches the tools into tc/, writes out/, prints the table
cat out/table.txt
PROFILE=1 out/sim out/blood/bench.elf images/noise-300x300.rgba
```

`blood/` is the component, `harness/` the C, C++ and assembly around it, `variants/` the two slower sources, `tc/` and `dl/` take 1.2 GB; the script fetches them.

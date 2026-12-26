#!/bin/bash
# Rebuilds everything: PSPDEV=<pspdev> bash build.sh. Fetches 220 MB of pinned tools into tc/
# the first time, writes to out/, prints the table. Route b is the one that counts.
set -euo pipefail
cd "$(dirname "$0")"; . ./env.sh
mkdir -p dl tc/bin tc/home out images

fetch() { # sha256 url
  local f=dl/${2##*/}
  [ -f "$f" ] || curl -sSfL --retry 3 -m 600 -o "$f" "$2"
  echo "$1  $f" | sha256sum -c --quiet
}
U=http://archive.ubuntu.com/ubuntu/pool L=l/llvm-toolchain-18 V=18.1.3-1ubuntu1_amd64.deb
fetch 22bc7b4896607dfc0d69dab91db54416b94367b81646e77d12054f682866ec9a https://github.com/anomalyco/blood/releases/download/v0.0.23/blood-0.0.23-linux-x86_64.tar.gz &
fetch af6197096ce3b89aab86de59f01c1b5feb008b2ae1514a03906c0664edb8b0b1 $U/main/$L/libllvm18_$V
fetch e91eda104813ee0468d145d010a4a4e142401f3f17f9a65596c66d416298d018 $U/main/$L/libclang-cpp18_$V
fetch 628b16701014ef7ad648380b20ea74b90dd543857f933b3e34d2fc042783de25 $U/universe/$L/clang-18_$V
fetch d41631bb752815a8196261d1030c096591c59678c8adfbf2e6a740a691b49e80 $U/universe/$L/libclang-common-18-dev_$V
fetch 139cb82e16e75fcdd4a56562804ff9bfb482b65d0929580d621d28088075a27e $U/universe/$L/llvm-18_$V
fetch c574594d714bf445f4c2323fa99374c05b79be09a3899edbf9d4b7265c9ccc57 $U/universe/$L/lld-18_$V       # route a only
fetch 84895407a6bbb80e918f33b16b2fb2206021c150b6bc9ff6f761263a745ab131 https://github.com/WebAssembly/wabt/releases/download/1.0.42/wabt-1.0.42-linux-x64.tar.gz # route a only
wait $!
if [ ! -f tc/ready ]; then
  mkdir -p tc/blood/toolchains/v0.0.23 tc/llvm tc/wabt
  tar xzf dl/blood-*.tar.gz -C tc/blood/toolchains/v0.0.23 & for d in dl/*.deb; do dpkg-deb -x "$d" tc/llvm; done
  tar xzf dl/wabt-*.tar.gz -C tc/wabt --strip-components=1; wait $!
  # Only the LLVM programs see the LLVM libraries.
  for t in clang wasm-ld opt llc llvm-link; do printf '#!/bin/sh\nLD_LIBRARY_PATH=%s exec %s/bin/%s "$@"\n' "$LIBS" "$LLVM" $t >tc/bin/$t; chmod +x tc/bin/$t; done
  touch tc/ready
fi
blood --version

GCC=$PSPDEV/bin/psp-gcc SIZE=$PSPDEV/bin/psp-size
F="-O2 -G0 -ffunction-sections -fdata-sections -Iharness"
LINK="-nostartfiles -nodefaultlibs -Wl,--gc-sections -Wl,-e,_start -Wl,-Ttext=0x08900000"
bench() { local o=$1; shift; mkdir -p "$o"; $GCC $F $LINK -o "$o/bench.elf" harness/runtime.c harness/bench.c "$@" -lc -lgcc 2>"$o/link.log" || { cat "$o/link.log"; exit 1; }; }

blood_ir() { # source dir, name: checks, then one .ll per shard for wasm32
  ( export BLOOD_DB=$JOB/tc/cache/db-$2; cd "$1"; blood check .; blood lint .
    blood build ambient.main --target wasm32-unknown-unknown --emit ir -o "$JOB/out/ir-$2" ) </dev/null; }

route_b() { # name: wasm32 IR -> o32 assembly from LLVM -> psp-as -> ELF
  local o=out/$1; mkdir -p $o
  llvm-link -S -o $o/all.ll out/ir-$1/*.ll
  # Same pointer size and alignments. The wash runs on one thread, so thread-locals become globals.
  sed -E -e 's/^target datalayout = .*/target datalayout = "e-m:m-p:32:32-i8:8:32-i16:16:32-i64:64-n32-S64"/' \
    -e 's/^target triple = .*/target triple = "mipsel-unknown-elf"/' \
    -e 's/ "target-(cpu|features)"="[^"]*"//g' -e '/^@llvm\.(compiler\.)?used = /d' -e 's/thread_local(\([a-z]*\))? //' \
    -e 's/call ptr @llvm.threadlocal.address.p0\(ptr (align [0-9]+ )?(@[A-Za-z0-9_.]+)\)/getelementptr i8, ptr \2, i32 0/' $o/all.ll >$o/mips.ll
  opt -S -passes='internalize,globaldce,default<Os>,globaldce' -internalize-public-api-list=ambient_wash -mcpu=mips2 $o/mips.ll -o $o/opt.ll
  llc -O2 -mcpu=mips2 -mattr=+noabicalls,+single-float -relocation-model=static -mno-check-zero-division -function-sections \
    -enable-misched -post-RA-scheduler $o/opt.ll -o $o/blood.s
  $GCC -c -G0 $o/blood.s -o $o/blood.o
  bench $o -DBLOOD -x c++ harness/native.cpp -x none harness/abi.S $o/blood.o
}

route_a() { # wasm32 module -> wasm2c -> psp-gcc
  local o=out/a; mkdir -p $o
  ( export BLOOD_DB=$JOB/tc/cache/db-a REAL_WASM_LD=$BLOOD_WASM_LD BLOOD_WASM_LD=$JOB/harness/wasm_ld.sh; cd blood
    blood build ambient.wash --target wasm32-unknown-unknown --emit cdylib -o ../$o/ambient.wasm ) </dev/null
  wasm2c -n ambient $o/ambient.wasm -o $o/ambient.c
  bench $o -I$o -Itc/wabt/include -DNDEBUG -DWASM_RT_USE_MMAP=0 -DWASM_RT_MEMCHECK_GUARD_PAGES=0 -DWASM_RT_MEMCHECK_BOUNDS_CHECK=1 \
    -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 harness/wasm.c $o/ambient.c
}

cpp() { # name, options: the reference, unmodified
  mkdir -p out/$1; $PSPDEV/bin/psp-g++ $F $2 -c harness/Ambient.cpp -o out/$1/ambient.o
  bench out/$1 -x c++ harness/native.cpp -x none out/$1/ambient.o
}

python3 -I harness/images.py images
g++ -std=c++17 -O2 -o out/sim harness/sim.cpp & g++ -std=c++17 -O2 -Iharness -o out/host harness/host.cpp harness/Ambient.cpp; wait $!
mkdir -p out/expected; for i in images/*.rgba; do out/host $i out/expected/$(basename $i .rgba).raw; done
cpp cpp -O2; cpp cpp-O3 -O3
bench out/none -DNONE -x c++ harness/native.cpp
( blood_ir blood blood; route_b blood ) & ( route_a ) & wait -n; wait -n
( blood_ir variants/first first; route_b first ) & ( blood_ir variants/trap trap; route_b trap ) & wait -n; wait -n

measure() { # name: 15 images against the host C++, cycles on noise-300x300
  local d=out/$1/got b ok=0 n=0; mkdir -p $d
  for i in images/*.rgba; do b=$(basename $i .rgba); ( PCM=$d/$b.raw out/sim out/$1/bench.elf $i >$d/$b.txt 2>&1 ) & n=$((n+1)); [ $((n%4)) = 0 ] && wait; done; wait
  for i in images/*.rgba; do b=$(basename $i .rgba); cmp -s $d/$b.raw out/expected/$b.raw && ok=$((ok+1)); done
  local base; base=$($SIZE out/none/bench.elf | awk 'NR==2{print $1+$2,$3}')
  $SIZE out/$1/bench.elf | awk -v n=$1 -v ok=$ok -v t=$n -v b="$base" -v r="$(tr '\n' ' ' <$d/noise-300x300.txt)" 'NR==2{split(b,x," ");printf "%-8s identical=%d/%d text+data=%d bss=%d %s\n",n,ok,t,$1+$2-x[1],$3-x[2],r}'
  [ $ok = $n ]
}
for n in cpp cpp-O3 blood a trap first; do measure $n; done | tee out/table.txt
sha256sum out/blood/blood.o
# A buffer one row short must stop in the bounds check, not read on.
mkdir -p out/short; bench out/short -DBLOOD -DSHORT -x c++ harness/native.cpp -x none harness/abi.S out/blood/blood.o
{ out/sim out/short/bench.elf images/noise-300x300.rgba 2>&1 || true; } | grep "sim: break"

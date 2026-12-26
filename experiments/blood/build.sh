#!/bin/bash
# Regenerates vorbis.s from decoder/*.blood. With --check, compares it with the one in the
# repository instead and fails on any difference. Needs curl, dpkg-deb and python3; fetches
# 190 MB of pinned tools into tc/ the first time. An ordinary build of the player needs none of it.
set -euo pipefail
cd "$(dirname "$0")"; . ./env.sh
mkdir -p dl tc/bin tc/home out
# Blood wants its cache outside any checkout.
BLOOD_DB=$(mktemp -d); export BLOOD_DB; trap 'rm -rf "${BLOOD_DB:?}"' EXIT
fetch() { # sha256 url
  local f=dl/${2##*/}
  [ -f "$f" ] || curl -sSfL --retry 3 -m 600 -o "$f" "$2"
  echo "$1  $f" | sha256sum -c --quiet
}
if [ ! -f tc/ready ]; then
  U=http://archive.ubuntu.com/ubuntu/pool L=l/llvm-toolchain-18 V=18.1.3-1ubuntu1_amd64.deb
  fetch 22bc7b4896607dfc0d69dab91db54416b94367b81646e77d12054f682866ec9a https://github.com/anomalyco/blood/releases/download/v0.0.23/blood-0.0.23-linux-x86_64.tar.gz & jobs=($!)
  fetch af6197096ce3b89aab86de59f01c1b5feb008b2ae1514a03906c0664edb8b0b1 $U/main/$L/libllvm18_$V & jobs+=($!)
  fetch e91eda104813ee0468d145d010a4a4e142401f3f17f9a65596c66d416298d018 $U/main/$L/libclang-cpp18_$V & jobs+=($!)
  fetch 628b16701014ef7ad648380b20ea74b90dd543857f933b3e34d2fc042783de25 $U/universe/$L/clang-18_$V & jobs+=($!)
  fetch d41631bb752815a8196261d1030c096591c59678c8adfbf2e6a740a691b49e80 $U/universe/$L/libclang-common-18-dev_$V & jobs+=($!)
  fetch 139cb82e16e75fcdd4a56562804ff9bfb482b65d0929580d621d28088075a27e $U/universe/$L/llvm-18_$V & jobs+=($!)
  for j in "${jobs[@]}"; do wait "$j"; done
  mkdir -p tc/blood/toolchains/v0.0.23 tc/llvm
  tar xzf dl/blood-*.tar.gz -C tc/blood/toolchains/v0.0.23; for d in dl/*.deb; do dpkg-deb -x "$d" tc/llvm; done
  # Only the LLVM programs see the LLVM libraries.
  for t in clang opt llc llvm-link; do printf '#!/bin/sh\nLD_LIBRARY_PATH=%s exec %s/bin/%s "$@"\n' "$LIBS" "$LLVM" $t >tc/bin/$t; chmod +x tc/bin/$t; done
  touch tc/ready
fi
( cd decoder; blood check .; rm -rf ../out/ir; blood build vorbis.main --target wasm32-unknown-unknown --emit ir -o ../out/ir ) </dev/null
llvm-link -S -o out/all.ll out/ir/*.ll
# wasm32 has the pointer size and alignments of 32-bit MIPS. One thread decodes, so thread-locals become globals.
sed -E -e 's/^target datalayout = .*/target datalayout = "e-m:m-p:32:32-i8:8:32-i16:16:32-i64:64-n32-S64"/' \
  -e 's/^target triple = .*/target triple = "mipsel-unknown-elf"/' -e 's/ "target-(cpu|features)"="[^"]*"//g' \
  -e '/^@llvm\.(compiler\.)?used = /d' -e 's/thread_local(\([a-z]*\))? //' \
  -e 's/call ptr @llvm.threadlocal.address.p0\(ptr (align [0-9]+ )?(@[A-Za-z0-9_.]+)\)/getelementptr i8, ptr \2, i32 0/' out/all.ll >out/mips.ll
names=$(grep -o '^define [^@]*@bl_[a-z0-9_]*' out/mips.ll | sed 's/.*@//' | paste -sd,)
python3 -I tools/direct.py out/mips.ll out/direct.ll
opt -S -unroll-runtime -passes='internalize,globaldce,default<O3>,globaldce,function(instnamer)' -internalize-public-api-list=$names -mcpu=mips32 -mattr=+single-float out/direct.ll -o out/opt.ll
python3 -I tools/allegrex.py out/opt.ll out/psp.ll
python3 -I tools/order.py out/psp.ll out/ordered.ll 24
# mips32 is the closest LLVM processor: mips32r2 brings lwxc1, which the Allegrex lacks.
llc -no-integrated-as -O3 -mcpu=mips32 -mattr=+noabicalls,+single-float -relocation-model=static -mno-check-zero-division -function-sections \
  -enable-misched -misched-postra -enable-post-misched -disable-mips-df-forward-search=false -disable-mips-df-succbb-search=false out/ordered.ll -o out/vorbis.s
# psp-as would turn these into several instructions or refuse them.
if grep -nE '^\s+(mul|teq|lwxc1|swxc1|madd\.s|div|rem|li|la)\s+\$[^z]' out/vorbis.s; then echo "instruction the Allegrex lacks" >&2; exit 1; fi
if [ "${1:-}" = --check ]; then cmp out/vorbis.s vorbis.s && echo "vorbis.s matches its source"; else cp out/vorbis.s vorbis.s; fi
sha256sum out/vorbis.s

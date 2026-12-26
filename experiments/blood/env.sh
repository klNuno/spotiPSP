# Sourced by build.sh. Local tools only: nothing is installed outside this folder.
JOB=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export HOME=$JOB/tc/home XDG_CACHE_HOME=$JOB/tc/cache
LLVM=$JOB/tc/llvm/usr/lib/llvm-18 LIBS=$JOB/tc/llvm/usr/lib/x86_64-linux-gnu:$JOB/tc/llvm/usr/lib/llvm-18/lib
export BLOOD_CC=$JOB/tc/bin/clang BLOOD_CPU=-mno-simd128
export PATH=$JOB/tc/blood/toolchains/v0.0.23:$JOB/tc/bin:$PATH

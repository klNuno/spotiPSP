#!/bin/sh
# BLOOD_WASM_LD: Blood reserves a 1 MiB stack and has no option for it. 16 KiB is enough here.
exec "${REAL_WASM_LD:?}" "$@" -z stack-size=16384

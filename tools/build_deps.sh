#!/bin/sh
set -eu
: "${PSPDEV:?Set PSPDEV to your PSPDEV installation}"
export PATH="$PSPDEV/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
DEPS="$ROOT/build/deps"
TARBALLS="$DEPS/tarballs"
SRC="$DEPS/src"
PREFIX="$DEPS/install"
JOBS="${BUILD_JOBS:-2}"

MBEDTLS_VER="2.28.10"
MBEDTLS_URL="https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/v${MBEDTLS_VER}.tar.gz"
MBEDTLS_SHA="0f2e0525903a89ae1d39ce439d858be66933bda54c5b6102b72a29ed8fe7c088"

CURL_VER="7.64.1"
CURL_URL="https://github.com/curl/curl/releases/download/curl-7_64_1/curl-${CURL_VER}.tar.gz"
CURL_SHA="432d3f466644b9416bc5b649d344116a753aeaa520c8beaf024a90cba9d3d35d"

STAMP="$PREFIX/.stamp"
WANT_STAMP="$(sha256sum "$ROOT/tools/mbedtls_config.h" "$ROOT/tools/mbedtls_psp.c" "$ROOT/tools/build_deps.sh" "$PSPDEV/build.txt" | sha256sum | awk '{print $1}')"
if [ -f "$STAMP" ] && [ "$(cat "$STAMP")" = "$WANT_STAMP" ] && [ -f "$PREFIX/lib/libcurl.a" ] && [ -f "$PREFIX/lib/libmbedtls.a" ]; then
  exit 0
fi

fetch() {
  file="$1"; url="$2"; sha="$3"
  mkdir -p "$TARBALLS"
  if [ ! -f "$file" ]; then
    curl --fail --location --retry 3 -o "$file.part" "$url" && mv "$file.part" "$file"
  fi
  echo "$sha  $file" | sha256sum --check -
}

fetch "$TARBALLS/mbedtls-${MBEDTLS_VER}.tar.gz" "$MBEDTLS_URL" "$MBEDTLS_SHA"
fetch "$TARBALLS/curl-${CURL_VER}.tar.gz" "$CURL_URL" "$CURL_SHA"

rm -rf "${SRC:?}/mbedtls-${MBEDTLS_VER}" "${SRC:?}/curl-${CURL_VER}" "${DEPS:?}/build-mbedtls" "${DEPS:?}/build-curl" "${PREFIX:?}"
mkdir -p "$SRC" "$PREFIX"
tar -xzf "$TARBALLS/mbedtls-${MBEDTLS_VER}.tar.gz" -C "$SRC"
tar -xzf "$TARBALLS/curl-${CURL_VER}.tar.gz" -C "$SRC"

COMMON_CFLAGS="-Os -G0 -ffunction-sections -fdata-sections -fmerge-all-constants -fvisibility=hidden -fno-asynchronous-unwind-tables -fno-unwind-tables"

# 1. Build trimmed mbedTLS
MBED_SRC="$SRC/mbedtls-${MBEDTLS_VER}"
cp "$ROOT/tools/mbedtls_config.h" "$MBED_SRC/include/mbedtls/config.h"
cp "$ROOT/tools/mbedtls_psp.c" "$MBED_SRC/library/mbedtls_psp.c"
# Append mbedtls_psp.c (sockets) to libmbedcrypto via CMakeLists.txt
python3 - "$MBED_SRC/library/CMakeLists.txt" << 'PY'
import sys
p = sys.argv[1]
s = open(p).read()
s = s.replace("    entropy_poll.c\n", "    entropy_poll.c\n    mbedtls_psp.c\n", 1)
# Keep hot crypto and X.509/PK parsing at -O2 so TLS handshake, CA load and AES-CTR stay fast without -O3 code bloat
hot_o2 = "aes.c bignum.c ecp.c ecp_curves.c gcm.c sha1.c sha256.c sha512.c base64.c pem.c asn1parse.c oid.c x509.c x509_crt.c pk.c pkparse.c rsa.c ecdsa.c ecdh.c"
s += f"\nset_source_files_properties({hot_o2} PROPERTIES COMPILE_OPTIONS -O2)\n"
open(p, "w").write(s)
PY

psp-cmake -S "$MBED_SRC" -B "$DEPS/build-mbedtls" \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_C_FLAGS="$COMMON_CFLAGS" \
  -DENABLE_TESTING=OFF \
  -DENABLE_PROGRAMS=OFF \
  -DUSE_SHARED_MBEDTLS_LIBRARY=OFF \
  -DUSE_STATIC_MBEDTLS_LIBRARY=ON
cmake --build "$DEPS/build-mbedtls" -j "$JOBS"
cmake --install "$DEPS/build-mbedtls"

# 2. Build trimmed libcurl (HTTP/HTTPS only, mbedTLS, no zlib/cookies/proxy/IPv6)
CURL_SRC="$SRC/curl-${CURL_VER}"
CURL_EXTRA="-DCURL_DISABLE_DOH=1 -DCURL_DISABLE_MIME=1 -DCURL_DISABLE_NETRC=1 -DCURL_DISABLE_PARSEDATE=1 -DCURL_DISABLE_PROGRESS_METER=1 -DCURL_DISABLE_HTTP_AUTH=1 -DCURL_DISABLE_SHUFFLE_DNS=1"
psp-cmake -S "$CURL_SRC" -B "$DEPS/build-curl" \
  -DCMAKE_INSTALL_PREFIX="$PREFIX" \
  -DCMAKE_PREFIX_PATH="$PREFIX" \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_C_FLAGS="$COMMON_CFLAGS $CURL_EXTRA" \
  -DBUILD_CURL_EXE=OFF \
  -DBUILD_SHARED_LIBS=OFF \
  -DBUILD_TESTING=OFF \
  -DHTTP_ONLY=ON \
  -DCURL_DISABLE_PROXY=ON \
  -DCURL_DISABLE_COOKIES=ON \
  -DCURL_DISABLE_CRYPTO_AUTH=ON \
  -DENABLE_IPV6=OFF \
  -DENABLE_UNIX_SOCKETS=OFF \
  -DCURL_ZLIB=OFF \
  -DCURL_BROTLI=OFF \
  -DCMAKE_USE_LIBSSH2=OFF \
  -DCMAKE_USE_OPENSSL=OFF \
  -DCMAKE_USE_GSSAPI=OFF \
  -DCMAKE_USE_MBEDTLS=ON \
  -DMBEDTLS_INCLUDE_DIRS="$PREFIX/include" \
  -DMBEDTLS_LIBRARIES="$PREFIX/lib/libmbedtls.a;$PREFIX/lib/libmbedx509.a;$PREFIX/lib/libmbedcrypto.a"
cmake --build "$DEPS/build-curl" -j "$JOBS"
cmake --install "$DEPS/build-curl"

printf '%s\n' "$WANT_STAMP" > "$STAMP"

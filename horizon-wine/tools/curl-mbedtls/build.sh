#!/bin/sh
set -eu

tool_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
cache_dir="$tool_dir/.build"
version=7.69.1
tarball="curl-$version.tar.xz"
autoconf=autoconf-2.71
automake=automake-1.16.5
libtool=libtool-2.4.7
tar_sha=03c7d5e6697f7b7e40ada1b2256e565a555657398e6c1fcfa4cb251ccd819d4f
patch_sha=723c7d884fc7c39ae1a3115ba245bb8c1415da47bbd60ab8f943ca98f92ebc9a

case "${1-}" in
    ''|--download-only|--offline) ;;
    *) echo "Usage: $0 [--download-only|--offline]" >&2; exit 2 ;;
esac

mkdir -p "$cache_dir"
verify() {
    printf '%s  %s\n' "$1" "$2" | sha256sum -c -
}
verify "$patch_sha" "$tool_dir/switch-curl.patch"

mode=${1-}
source_archive() (
    name=$1
    digest=$2
    url=$3
    if [ ! -f "$cache_dir/$name" ]; then
        if [ "$mode" = --offline ]; then
            echo "Missing source archive: $cache_dir/$name" >&2
            exit 1
        fi
        download=$(mktemp "$cache_dir/download.XXXXXX")
        trap 'rm -f -- "$download"' EXIT
        trap 'exit 1' HUP INT TERM
        curl --fail --silent --show-error --location --retry 2 \
            --connect-timeout 15 --max-time 120 "$url" --output "$download"
        verify "$digest" "$download"
        mv -f -- "$download" "$cache_dir/$name"
    fi
    verify "$digest" "$cache_dir/$name"
)

source_archive "$tarball" "$tar_sha" "https://curl.se/download/$tarball"

if ! command -v autoconf >/dev/null || ! command -v automake >/dev/null ||
   ! command -v libtoolize >/dev/null; then
    bootstrap=yes
    gnu=https://ftp.gnu.org/gnu
    source_archive "$autoconf.tar.xz" f14c83cfebcc9427f2c3cea7258bd90df972d92eb26752da4ddad81c87a0faa4 \
        "$gnu/autoconf/$autoconf.tar.xz"
    source_archive "$automake.tar.xz" f01d58cd6d9d77fbdca9eb4bbd5ead1988228fdb73d6f7a201f5f8d6b118b469 \
        "$gnu/automake/$automake.tar.xz"
    source_archive "$libtool.tar.xz" 4f7f217f057ce655ff22559ad221a0fd8ef84ad1fc5fcb6990cecc333aa1635d \
        "$gnu/libtool/$libtool.tar.xz"
fi
[ "$mode" != --download-only ] || exit 0

work_dir=$(mktemp -d "$cache_dir/work.XXXXXX")
trap 'rm -rf -- "$work_dir"' EXIT
trap 'exit 1' HUP INT TERM
export TMPDIR="$work_dir/tmp"
mkdir "$TMPDIR"
if [ "${bootstrap-}" = yes ]; then
    host_tools="$work_dir/host-tools"
    export PATH="$host_tools/bin:$PATH"
    for package in "$autoconf" "$automake" "$libtool"; do
        printf 'Bootstrapping %s\n' "$package"
        tar -xJf "$cache_dir/$package.tar.xz" -C "$work_dir"
        if ! (
            cd "$work_dir/$package"
            ./configure --prefix="$host_tools" &&
            make -j "${JOBS:-4}" &&
            make install
        ) > "$work_dir/$package.log" 2>&1; then
            cat "$work_dir/$package.log" >&2
            exit 1
        fi
    done
fi

: "${DEVKITPRO:=/opt/devkitpro}"
export DEVKITPRO
. "$DEVKITPRO/switchvars.sh"
export LDFLAGS="-specs=$DEVKITPRO/libnx/switch.specs $LDFLAGS"

tar -xJf "$cache_dir/$tarball" -C "$work_dir"
cd "$work_dir/curl-$version"
patch --batch -Np1 -i "$tool_dir/switch-curl.patch"
# With Autoconf 2.71 this AC_REQUIRE expands a bare runtime check.
# CURL_RUN_IFELSE already calls AC_RUN_IFELSE with its actual arguments.
sed -i '/^[[:space:]]*AC_REQUIRE(\[AC_RUN_IFELSE\])dnl$/d' m4/curl-functions.m4
if ! ./buildconf > "$work_dir/buildconf.log" 2>&1; then
    cat "$work_dir/buildconf.log" >&2
    exit 1
fi
if ! ./configure --prefix="$PORTLIBS_PREFIX" --host=aarch64-none-elf \
    --disable-shared --enable-static --disable-ipv6 --disable-unix-sockets \
    --disable-manual --disable-ntlm-wb --disable-threaded-resolver \
    --without-ssl --without-polar-ssl --without-cyassl --without-wolfssl \
    --with-mbedtls="$PORTLIBS_PREFIX" --without-libnx \
    --with-default-ssl-backend=mbedtls \
    --with-ca-bundle=sdmc:/switch/wine/corkdeck/cacert.pem --without-ca-path; then
    cp config.log "$cache_dir/config.log"
    exit 1
fi

make -C lib -j "${JOBS:-4}"
stage_dir="$work_dir/install"
make -C lib DESTDIR="$stage_dir" install
make -C include DESTDIR="$stage_dir" install
installed="$stage_dir$PORTLIBS_PREFIX"

archive="$installed/lib/libcurl.a"
aarch64-none-elf-nm "$archive" > "$work_dir/symbols.txt"
mbedtls_count=$(grep -c mbedtls_ssl_ "$work_dir/symbols.txt" || :)
libnx_count=$(grep -c Curl_ssl_libnx "$work_dir/symbols.txt" || :)
printf 'mbedtls_ssl_ matches: %s\nCurl_ssl_libnx matches: %s\n' "$mbedtls_count" "$libnx_count"
[ "$mbedtls_count" -gt 0 ]
[ "$libnx_count" -eq 0 ]
grep -Fx '#define USE_MBEDTLS 1' lib/curl_config.h
grep -Fx '/* #undef USE_LIBNX */' lib/curl_config.h
grep -Fx '#define CURL_CA_BUNDLE "sdmc:/switch/wine/corkdeck/cacert.pem"' lib/curl_config.h
grep -Fx '/* #undef CURL_CA_PATH */' lib/curl_config.h

out_dir="$tool_dir/out"
mkdir -p "$out_dir/lib" "$out_dir/include/curl"
cp "$archive" "$out_dir/lib/libcurl.a"
cp "$installed/include/curl/"*.h "$out_dir/include/curl/"
cp COPYING "$tool_dir/COPYING"
cp lib/curl_config.h "$cache_dir/curl_config.h"
printf 'Installed %s\n' "$out_dir/lib/libcurl.a"

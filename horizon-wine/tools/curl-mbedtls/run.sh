#!/bin/sh
set -eu

tool_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
repo_dir=$(CDPATH= cd -- "$tool_dir/../../../.." && pwd -P)
container_dir=/repo/source/horizon-wine/tools/curl-mbedtls
image=autorun/switch-dev:cumulative-20261007

run_build() {
    network=$1
    shift
    docker run --rm --pull=never --network="$network" \
        -v "$repo_dir:/repo:ro" -v "$tool_dir:$container_dir" \
        -e "JOBS=${JOBS:-4}" "$image" sh "$container_dir/build.sh" "$@"
}

for archive in curl-7.69.1 autoconf-2.71 automake-1.16.5 libtool-2.4.7; do
    if [ ! -f "$tool_dir/.build/$archive.tar.xz" ]; then
        run_build bridge --download-only
        break
    fi
done
run_build none --offline

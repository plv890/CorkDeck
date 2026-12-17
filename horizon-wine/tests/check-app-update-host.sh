#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT HUP INT TERM
cd "$build"
cc -std=gnu11 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$root/tests/graphics-shims" "$root/tests/app_update.c" -lcrypto -lminizip -lz -lzstd -lcurl -o check
mkdir -p corkdeck drive_c/windows/syswow64 config
printf old > wine-nx-runtime.nro
printf old > drive_c/windows/syswow64/dinput8.dll
printf custom > config/keys.txt
if [ "$#" = 1 ]; then
    cp "$1" release.zip
else
    python3 - <<'PY'
import zipfile
with zipfile.ZipFile('release.zip','w',zipfile.ZIP_DEFLATED) as z:
    z.writestr('switch/wine/wine-nx-runtime.nro',bytes(16)+b'NRO0'+bytes(70000))
    z.writestr('switch/wine/drive_c/windows/syswow64/dinput8.dll',b'MZ'+bytes(120))
    z.writestr('switch/wine/config/keys.txt',b'overwrite')
PY
fi
size=$(wc -c < release.zip)
./check "$size" "$(printf '%064d' 0)" -1
./check "$size" "$(sha256sum release.zip | cut -c1-64)" 1
test "$(cat config/keys.txt)" = custom
python3 - <<'PY'
import zipfile, pathlib
with zipfile.ZipFile('release.zip') as z:
    for p in ['wine-nx-runtime.nro','drive_c/windows/syswow64/dinput8.dll']:
        assert pathlib.Path(p).read_bytes()==z.read('switch/wine/'+p)
PY
echo 'Update digest, rollback, installation and custom keys passed'

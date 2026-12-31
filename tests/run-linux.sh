#!/bin/sh
# Run from the project root after building the launcher and Linux fixtures.
set -eu
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT
apps="$base/home/blake/.steam/steam/steamapps"
catalog="$apps/workshop/content/362890"
mod="$catalog/3859985228/hcad"
common="$apps/common/Black Mesa/Мод 100%"
root="$catalog/123456/xenbase"
bin="$root/addons/metamod/bin"
vdf="$root/addons/metamod.vdf"
host=build/linux-x86/host
launcher=build/linux-x86/addons/mmlauncher.so
mkdir -p "$base/game"
cp build/linux-x86/plugin.so "$base/game/server.so"

check() {
    "$host" "$1/addons/mmlauncher.so" "$2" "$base/game/server.so"
    echo "PASS $3"
}
reject() {
    if "$host" "$mod/addons/mmlauncher.so" plugin "$base/game/server.so" >"$base/log" 2>&1; then
        echo "Unexpected success: $1"
        exit 1
    else
        code=$?
    fi
    if [ "$code" != 1 ] || ! grep -F "$1" "$base/log"; then
        cat "$base/log"
        exit 1
    fi
    echo "PASS $1"
}
for path in "$mod" "$common"; do
    mkdir -p "$path/addons"
    cp "$launcher" "$path/addons/"
done
reject 'Missing Xenbase'
touch "$mod/addons/metamod.vdf"
check "$mod" local 'local precedence'
rm "$mod/addons/metamod.vdf"
mkdir -p "$catalog/10/xenbase" "$bin"
reject 'Missing or redirected addons/metamod.vdf'
echo 'Plugin { file addons/metamod/bin/server }' >"$vdf"
reject 'Missing, invalid or redirected path'
echo 'bad ELF' >"$bin/server.so"
reject 'Failed to load Xenbase'
if [ -f build/linux-x86/server.so ]; then
    cp build/linux-x86/server.so "$bin/server.so"
    check "$mod" metamod 'real Metamod VSP002 ownership'
fi
cp build/linux-x86/plugin.so "$bin/server.so"
check "$mod" plugin 'Workshop and direct VSP callbacks'
check "$common" plugin 'common with UTF-8, spaces and percent'
printf '\357\273\277// test\npLuGin { other { file bad } FiLe "addons\\metamod\\bin\\server.so" }' >"$vdf"
check "$mod" plugin 'BOM, nested block and backslashes'
echo 'Plugin { file addons/../server }' >"$vdf"
reject 'Invalid path component'
echo 'Plugin { file /tmp/server.so }' >"$vdf"
reject 'relative path'
echo 'Plugin { file addons/server.dll }' >"$vdf"
reject 'Expected a .so'
echo 'Plugin { file a file b }' >"$vdf"
reject 'Duplicate file key'
printf 'Plugin { file "addons/\377" }' >"$vdf"
reject 'Invalid UTF-8'
echo 'Plugin { file addons/server }' >"$vdf"
ln -s "$bin/server.so" "$root/addons/server.so"
reject 'redirected path'
rm "$root/addons/server.so"
ln "$mod/addons/mmlauncher.so" "$root/addons/server.so"
reject 'recursive launcher'
dd if=/dev/zero of="$vdf" bs=65537 count=1 2>/dev/null
reject 'Invalid descriptor size'

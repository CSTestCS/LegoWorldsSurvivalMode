#!/bin/bash
# Runs every test. The Windows ones need wine and Xvfb.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'kill $XV 2>/dev/null; rm -rf "$T"' EXIT
g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined tests/rules_test.cpp -o "$T/rules" && "$T/rules" || exit 1
make -s -j4 build/d3d11.dll build/LEGO_Worlds_DX11.exe || exit 1
# A clean environment: wine 9 crashes on some long environments.
WINE="env -i PATH=/usr/bin:/bin HOME=$T LANG=C.UTF-8 DISPLAY=:97 WINEDEBUG=-all WINEDLLOVERRIDES=d3d11=n,b;mscoree,mshtml= wine"
Xvfb :97 -screen 0 1280x720x24 >/dev/null 2>&1 & XV=$!
$WINE wineboot -i >/dev/null 2>&1
run() {
    local mode=$1 d="$T/LEGO® Worlds $1"; mkdir -p "$d/SurvivalMode"
    cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"
    printf 'enabled 1\nstarter 1\nitem helmet wood 30\nitem chestplate wood 40\nitem leggings wood 35\nitem sword wood 40\nequipped 0 1 2 3\n' > "$d/SurvivalMode/save.txt"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe "$mode") || return 1
    cat "$d/SurvivalMode/log.txt"
    [ "$mode" != normal ] || grep -q 'item sword wood 32' "$d/SurvivalMode/save.txt" || { echo "FAIL: save"; return 1; }
}
run normal > "$T/1" 2>&1 & A=$!
run unknown-version > "$T/2" 2>&1 & B=$!
status=0; wait $A || status=1; wait $B || status=1
cat "$T/1" "$T/2"
[ $status = 0 ] && echo "ALL TESTS PASSED" || echo "TESTS FAILED"
exit $status

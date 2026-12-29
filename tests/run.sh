#!/bin/bash
# Runs every test. The Windows ones need wine and Xvfb.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'kill $XV 2>/dev/null; rm -rf "$T"' EXIT
SAN="-std=c++20 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -isystem third_party/stb -isystem third_party/ufbx"
(g++ $SAN tests/rules_test.cpp -o "$T/rules" && "$T/rules") > "$T/3" 2>&1 & P=$!
(gcc -O1 -c third_party/ufbx/ufbx.c -o "$T/ufbx.o" && g++ $SAN tests/content_test.cpp "$T/ufbx.o" -o "$T/content" && "$T/content") > "$T/4" 2>&1 & Q=$!
(gcc -O1 -c third_party/ufbx/ufbx.c -o "$T/ufbx2.o" && g++ -O1 $SAN tests/rig_test.cpp "$T/ufbx2.o" -o "$T/rig" && "$T/rig") > "$T/6" 2>&1 & R=$!
make -s -j4 build/d3d11.dll build/dinput8.dll build/LEGO_Worlds_DX11.exe build/loader_test.exe || exit 1
# A clean environment: wine 9 crashes on some long environments.
WINE="env -i PATH=/usr/bin:/bin HOME=$T LANG=C.UTF-8 DISPLAY=:97 WINEDEBUG=-all WINEDLLOVERRIDES=d3d11,dinput8=n,b;mscoree,mshtml= wine"
Xvfb :97 -screen 0 1280x720x24 >/dev/null 2>&1 & XV=$!
$WINE wineboot -i >/dev/null 2>&1
run() {
    local mode=$1 d="$T/LEGO® Worlds $1"; mkdir -p "$d/SurvivalMode"
    cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"; [ "$mode" != normal ] || cp build/dinput8.dll "$d/"
    printf 'enabled 1\nstarter 1\nitem helmet wood 30\nitem chestplate wood 40\nitem leggings wood 35\nitem sword wood 40\nequipped 0 1 2 3\n' > "$d/SurvivalMode/save.txt"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe "$mode") || return 1
    cat "$d/SurvivalMode/log.txt"
    [ "$mode" != normal ] || { grep -Eq 'item sword VariedColWood (3[0-2]|[12][0-9])$' "$d/SurvivalMode/save.txt" && grep -q 'cells Stone 4920$' "$d/SurvivalMode/save.txt"; } || { echo "FAIL: save"; return 1; }
}
run normal > "$T/1" 2>&1 & A=$!
run unknown-version > "$T/2" 2>&1 & B=$!
loader() {  # the small file that brings the mod in, in the DirectX 11 game and in the DirectX 9 one
    local d="$T/loader"; mkdir -p "$d"; cp build/d3d11.dll build/dinput8.dll "$d/"; cp build/loader_test.exe "$d/LEGO_Worlds_DX11.exe"; cp build/loader_test.exe "$d/LEGO_Worlds.exe"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe) && grep -q 'mod file opened' "$d/SurvivalMode/log.txt" || return 1
    (cd "$d" && timeout 60 $WINE LEGO_Worlds.exe 9)
}
loader > "$T/5" 2>&1 & C=$!
status=0; if grep -aqiE 'https?:|www\.|gnu\.org|org/bugs' build/d3d11.dll build/dinput8.dll dist/SurvivalForge.exe; then echo 'FAIL: a web address in the programs'; status=1; fi; wait $A || status=1; wait $B || status=1; wait $C || status=1; wait $P || status=1; wait $Q || status=1; wait $R || status=1
cat "$T/1" "$T/2" "$T/3" "$T/4" "$T/6" "$T/5"
[ $status = 0 ] && echo "ALL TESTS PASSED" || echo "TESTS FAILED"
exit $status

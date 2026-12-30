#!/bin/bash
# Runs every test. The Windows ones need wine and Xvfb.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'kill $XV $XL 2>/dev/null; rm -rf "$T"' EXIT
SAN="-std=c++20 -Wall -Wextra -Wno-missing-field-initializers -fsanitize=address,undefined -isystem third_party/stb -isystem third_party/ufbx"
(g++ $SAN tests/rules_test.cpp -o "$T/rules" && "$T/rules") > "$T/3" 2>&1 & P=$!
(g++ -O1 $SAN tests/biome_test.cpp -o "$T/biome" && timeout 100 "$T/biome") > "$T/13" 2>&1 & W=$!
(gcc -O1 -c third_party/ufbx/ufbx.c -o "$T/ufbx.o" && g++ $SAN tests/content_test.cpp "$T/ufbx.o" -o "$T/content" && "$T/content") > "$T/4" 2>&1 & Q=$!
(gcc -O1 -c third_party/ufbx/ufbx.c -o "$T/ufbx2.o" && g++ -O1 $SAN tests/rig_test.cpp "$T/ufbx2.o" -o "$T/rig" && "$T/rig") > "$T/6" 2>&1 & R=$!
(gcc -O1 -c third_party/ufbx/ufbx.c -o "$T/ufbx3.o" && g++ -std=c++20 -O1 -DCOMPARE -isystem third_party/stb -isystem third_party/ufbx tests/content_test.cpp "$T/ufbx3.o" -o "$T/compare" && timeout 200 "$T/compare") > "$T/15" 2>&1 & Y=$!
make -s -j4 build/d3d11.dll build/dinput8.dll build/LEGO_Worlds_DX11.exe build/loader_test.exe || exit 1
# A clean environment: wine 9 crashes on some long environments.
WINE="env -i PATH=/usr/bin:/bin HOME=$T LANG=C.UTF-8 DISPLAY=:97 WINEDEBUG=-all WINEDLLOVERRIDES=d3d11,dinput8=n,b;mscoree,mshtml= wine"
Xvfb :97 -screen 0 1280x720x24 >/dev/null 2>&1 & XV=$!
$WINE wineboot -i >/dev/null 2>&1
# The one that clicks in the menu has a screen of its own: on the other one the games lie on top of each other.
${WINE% wine} wineserver -w 2>/dev/null; mkdir -p "$T/own" && cp -a "$T/.wine" "$T/own/"; Xvfb :98 -screen 0 1280x720x24 >/dev/null 2>&1 & XL=$!
run() {
    local mode=$1 d="$T/LEGO® Worlds $1"; mkdir -p "$d/SurvivalMode"
    cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"; [ "$mode" = unknown-version ] || cp build/dinput8.dll "$d/"
    printf 'enabled 1\nversion 2\ncells Stone 4800\nitem custom_helmet VariedColWood 58 1\nitem custom_chest VariedColWood 79 2\nitem custom_legs VariedColWood 69 3\nitem custom_sword VariedColWood 40 4\nitem custom_helmet Lava 90 8\nitem build_tool VariedColWood 60\nitem paint_tool VariedColWood 60\nitem landscape_tool VariedColWood 60\nitem discovery_tool VariedColWood 60\ntools 1\nequipped 0 1 2 3 5 6 7 8 -1\n' > "$d/SurvivalMode/save.txt"
    (cd "$d" && timeout 150 $WINE LEGO_Worlds_DX11.exe "$mode") || { echo "FAIL: $mode (or it took too long)"; return 1; }
    cat "$d/SurvivalMode/log.txt"
    [ "$mode" != normal ] || { grep -Eq 'item custom_sword VariedColWood (3[0-2]|[12][0-9]) 4$' "$d/SurvivalMode/saves/slot1.txt" && grep -q 'cells Stone 4920$' "$d/SurvivalMode/saves/slot1.txt"; } || { echo "FAIL: save"; return 1; }
}
run normal > "$T/1" 2>&1 & A=$!
run unknown-version > "$T/2" 2>&1 & B=$!
run chests > "$T/10" 2>&1 & G=$!
run tools > "$T/11" 2>&1 & U=$!
run drops > "$T/12" 2>&1 & V=$!
(until [ -e /tmp/.X11-unix/X98 ]; do sleep .2; done; WINE="${WINE/HOME=$T/HOME=$T/own}"; WINE="${WINE/:97/:98}"; run life && run quests) > "$T/14" 2>&1 & L=$!
loader() {  # the small file that brings the mod in, in the DirectX 11 game and in the DirectX 9 one
    local d="$T/loader"; mkdir -p "$d"; cp build/d3d11.dll build/dinput8.dll "$d/"; cp build/loader_test.exe "$d/LEGO_Worlds_DX11.exe"; cp build/loader_test.exe "$d/LEGO_Worlds.exe"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe) && grep -q 'mod file opened' "$d/SurvivalMode/log.txt" || return 1
    (cd "$d" && timeout 60 $WINE LEGO_Worlds.exe 9)
}
loader > "$T/5" 2>&1 & C=$!
crash() {  # a game that keeps crashing at the start gets less of the mod each time, until it is only watching
    local d="$T/crash" m="$T/crash/SurvivalMode"; mkdir -p "$m"; cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"; printf '12345678LWSM' > "$d/PATCH0.DAT"; printf '12345678xxxx' > "$d/PATCH.DAT"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe crash); grep -q 'error C0000005 at LEGO_Worlds_DX11.exe+.*writing 30' "$m/crash.txt" && [ -f "$m/starting.txt" ] || { echo "FAIL: crash not written down"; return 1; }
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe crash); grep -q "armor isn't shown" "$m/log.txt" && [ -f "$d/PATCH0.DAT" ] && [ -s "$m/crash_before.txt" ] || { echo "FAIL: second start"; return 1; }
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe loading) || return 1
    grep -q 'are off' "$m/log.txt" && ! grep -q 'hooks' "$m/log.txt" && [ ! -f "$d/PATCH0.DAT" ] && [ -f "$m/content.off" ] && [ -f "$d/PATCH.DAT" ] && [ ! -f "$m/starting.txt" ] || { echo "FAIL: third start"; cat "$m/log.txt"; return 1; }
}
crash > "$T/7" 2>&1 & D=$!
overlay() {  # another program's overlay, as Steam's: with the game as it is on Steam, and with one the mod doesn't know
    local d="$T/$1"; mkdir -p "$d/SurvivalMode"; cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"; (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe "$1") && grep -q "$2" "$d/SurvivalMode/log.txt" || { echo "FAIL: $1"; return 1; }
}
endless() {  # running out of stack is written down too
    local d="$T/endless"; mkdir -p "$d/SurvivalMode"; cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"; (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe endless); grep -q 'out of stack at LEGO_Worlds_DX11.exe' "$d/SurvivalMode/crash.txt" || { echo "FAIL: endless"; return 1; }
}
(overlay overlay 'runs where the game shows' && overlay overlay-unknown 'attached to the screen' && endless) > "$T/9" 2>&1 & O=$!
loading() {  # shaders, volumes and buffers that come and go while a level loads
    local d="$T/loading"; mkdir -p "$d/SurvivalMode"; cp build/d3d11.dll build/LEGO_Worlds_DX11.exe "$d/"
    (cd "$d" && timeout 60 $WINE LEGO_Worlds_DX11.exe loading) || return 1
    grep -q 'the game went on after that' "$d/SurvivalMode/crash.txt" && [ ! -f "$d/SurvivalMode/starting.txt" ] || { echo "FAIL: a harmless error"; return 1; }
}
loading > "$T/8" 2>&1 & E=$!
status=0; if grep -aqiE 'https?:|www\.|gnu\.org|org/bugs' build/d3d11.dll build/dinput8.dll dist/SurvivalForge.exe; then echo 'FAIL: a web address in the programs'; status=1; fi; wait $A || status=1; wait $B || status=1; wait $G || status=1; wait $U || status=1; wait $V || status=1; wait $L || status=1; wait $Y || status=1; wait $C || status=1; wait $D || status=1; wait $O || status=1; wait $E || status=1; wait $P || status=1; wait $Q || status=1; wait $R || status=1; wait $W || status=1
cat "$T/1" "$T/11" "$T/12" "$T/14" "$T/10" "$T/2" "$T/3" "$T/4" "$T/15" "$T/6" "$T/13" "$T/5" "$T/7" "$T/8" "$T/9"
[ $status = 0 ] && echo "ALL TESTS PASSED" || echo "TESTS FAILED"
exit $status

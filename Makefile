# Developers only: builds dist/SurvivalForge.exe from Linux with mingw-w64. Players just run that file.
CXX := x86_64-w64-mingw32-g++-posix
CC := x86_64-w64-mingw32-gcc-posix
WINDRES := x86_64-w64-mingw32-windres
B ?= build
INC := -Ithird_party/imgui -isystem third_party/stb -isystem third_party/ufbx -Isrc
FLAGS := -O2 -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNOMINMAX -DIMGUI_IMPL_WIN32_DISABLE_GAMEPAD $(INC)
CXXFLAGS := -std=c++20 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type $(FLAGS)
LINK := -static -s
IMGUI := $(patsubst %,$(B)/%.o,imgui imgui_draw imgui_tables imgui_widgets imgui_impl_dx11)

all: dist/SurvivalForge.exe $(B)/LEGO_Worlds_DX11.exe $(B)/loader_test.exe
$(B): ; mkdir -p $@
$(B)/%.o: third_party/imgui/%.cpp | $(B) ; $(CXX) -std=c++20 $(FLAGS) -c $< -o $@
$(B)/ufbx.o: third_party/ufbx/ufbx.c | $(B) ; $(CC) $(FLAGS) -c $< -o $@
$(B)/%.o: src/%.cpp $(wildcard src/*.h) | $(B) ; $(CXX) $(CXXFLAGS) -c $< -o $@
$(B)/d3d11.dll: $(B)/mod.o $(B)/scene.o $(B)/input.o $(B)/terrain.o $(B)/native.o $(B)/runtime.o $(IMGUI) src/d3d11.def ; $(CXX) -shared $(LINK) -o $@ $^ -ld3dcompiler -ldxguid -luuid -lgdi32
$(B)/dinput8.dll: $(B)/loader.o src/dinput8.def ; $(CXX) -shared $(LINK) -o $@ $^ -ladvapi32 -luser32
$(B)/forge.res: src/forge.rc src/forge.manifest src/icon.ico $(B)/d3d11.dll $(B)/dinput8.dll ; $(WINDRES) -I$(B) -Isrc src/forge.rc -O coff -o $@
dist/SurvivalForge.exe: $(B)/forge.o $(B)/runtime.o $(B)/imgui_impl_win32.o $(IMGUI) $(B)/ufbx.o $(B)/forge.res
	mkdir -p dist && $(CXX) -mwindows -municode $(LINK) -o $@ $^ -ld3d11 -ld3dcompiler -ldxguid -luuid -ldwmapi -lgdi32 -lcomdlg32 -lshell32 -lole32 -ladvapi32
$(B)/LEGO_Worlds_DX11.exe: tests/fake_game.cpp tests/fake_terrain.h tests/fake_items.h tests/fake_pickups.h tests/fake_trades.h tests/fake_tools.h tests/fake_life.h tests/fake_overlay.h $(wildcard src/*.h) | $(B) ; $(CXX) $(CXXFLAGS) $(LINK) -o $@ $< -ld3d11 -ld3dcompiler -ldxguid -lgdi32
$(B)/loader_test.exe: tests/loader_test.cpp src/settings.h | $(B) ; $(CXX) $(CXXFLAGS) $(LINK) -o $@ $< -ldinput8 -ldxguid -ladvapi32 -luser32
clean: ; rm -rf build
.PHONY: all clean

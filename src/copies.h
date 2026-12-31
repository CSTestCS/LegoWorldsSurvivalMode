// Any number of copies of one model file. Forge stores the model of each weapon and piece of armor once, as "LWSM\M<number>". An item
// asks for "LWSM\M<number>_<copy>" instead, and there is one copy for every material the item is seen in. When the game looks such a
// file up it gets the stored one, and while it reads it the few bytes that make a model its own are filled in: the id a model and its
// texture know each other by, the number the mod recognises the texture by, and the picture on it, which is the item in its material.
// To the game they are models like any others.
//
// The pictures in the backpack work the same way. "LWSM\\I<copy>" is the picture of the item with that copy of a model, one empty
// picture is stored as "LWSM\\I", and the game gets the item's own while it reads that.
#pragma once
#include <cstring>
#include "rules.h"
#include "tex.h"

namespace copies {
struct Name { int model = 0, copy = 0; bool textures = false, scene = false; size_t from = 0, to = 0; };  // from, to: the part of the path that only a copy has
inline bool parse(const char* path, Name& n) {
    if (!path) return false;
    size_t len = strlen(path), at = len; while (at && path[at - 1] != '\\' && path[at - 1] != '/') at--;
    auto up = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }; auto is = [&](size_t p, const char* what) { for (; *what; what++, p++) if (p >= len || up(path[p]) != *what) return false; return true; };
    if (at < 5 || !is(at - 5, "LWSM") || !is(at, "M")) return false;
    auto number = [&](size_t& p) { int v = 0; size_t first = p; for (; p < len && path[p] >= '0' && path[p] <= '9' && p - first < 6; p++) v = v * 10 + path[p] - '0'; return p == first ? 0 : v; };
    size_t p = at + 1; n.model = number(p); n.from = p; if (!n.model || !is(p, "_")) return false;
    p++; n.copy = number(p); n.to = p; if (n.copy < sm::kCopies || n.copy >= 0x8000 || !is(p, "_")) return false;
    const char* dot = strrchr(path + at, '.'); if (!dot) return false;
    n.scene = is(size_t(dot - path), ".GSC"); n.textures = is(size_t(dot - path), ".NXG_TEXTURES"); return true;
}
inline bool parsePicture(const char* path, Name& n) {
    if (!path) return false;
    const size_t len = strlen(path); size_t at = len; while (at && path[at - 1] != '\\' && path[at - 1] != '/') at--;
    auto up = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; }; auto is = [&](size_t p, const char* what) { for (; *what; what++, p++) if (p >= len || up(path[p]) != *what) return false; return true; };
    if (at < 5 || !is(at - 5, "LWSM") || !is(at, "I")) return false;
    size_t p = n.from = at + 1; n.copy = 0; for (; p < len && path[p] >= '0' && path[p] <= '9' && p - n.from < 6; p++) n.copy = n.copy * 10 + path[p] - '0';
    n.to = p; return n.copy >= sm::kCopies && n.copy < 0x8000 && (is(p, "_") || is(p, "."));
}
// The picture that goes with a model: "LWSM\\M12_9000" has "Icons/LWSM\\I9000". Nothing for a stored model.
inline std::string pictureOf(const std::string& model) { const size_t slash = model.rfind('\\'), copy = model.rfind('_'); return slash == model.npos || copy == model.npos || copy < slash ? "" : "Icons/" + model.substr(0, slash + 1) + "I" + model.substr(copy + 1); }
// What was read from `at` on, `n` bytes of it, becomes this copy's.
inline void fill(const sm::Shape& s, const Name& name, size_t at, uint8_t* bytes, size_t n) {
    auto put = [&](size_t where, int value) { if (where >= at && where - at < n) bytes[where - at] = uint8_t(value); };
    if (name.scene || name.textures) for (size_t id : name.scene ? s.sceneIds : s.textureIds) { put(id, name.copy); put(id + 1, name.copy >> 8); put(id + 2, 1); }
    if (name.textures) for (size_t m : s.marks) for (int i = 0; i < 4; i++) put(m + 12 + size_t(i), int(tex::markDigits(name.copy) >> (8 * i)));
}
}  // namespace copies

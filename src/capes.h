// Capes of the game on the player's own items and parts. Such a cape is a copy of the game's character file for it, so the game treats
// it like any other cape and moves it with the same cloth. Only the copy is changed: its color is the one the game tints it with.
// A cape made of a material gets a tint that says which one, and the in-game mod draws it that way (scene.cpp).
#pragma once
#include <array>
#include <locale>
#include "rules.h"

namespace capes {
// Close to the color of the material, with the last digits as its name tag.
inline std::array<float, 3> tintOf(const sm::Material& m) {
    uint32_t h = 2166136261u; for (uint8_t c : m.id) h = (h ^ c) * 16777619u; std::array<float, 3> t;
    for (size_t i = 0; i < 3; i++) { h = (h ^ (h >> 15)) * 0x2C1B3C6Du; h ^= h >> 13; t[i] = std::floor(std::clamp((m.rgb[i] + m.rgb2[i]) * .5f, .06f, .98f) * 256) / 256 + float(h & 0xFFF) / 1048576.f; }
    return t;
}
// The other way round. The game may darken or lighten a tint, which changes all three the same way.
struct Tags {
    std::vector<std::array<float, 3>> all;
    Tags() {}
    explicit Tags(const std::vector<sm::Material>& m) { for (auto& x : m) all.push_back(tintOf(x)); }
    int find(const float* t) const {
        for (int i = 0; i < 3; i++) if (!(t[i] > .001f && t[i] < 8)) return -1;
        for (size_t i = 0; i < all.size(); i++) { const auto& a = all[i]; const float k = t[0] / a[0]; if (std::fabs(t[1] - a[1] * k) < 3e-6f * t[1] && std::fabs(t[2] - a[2] * k) < 3e-6f * t[2]) return int(i); }
        return -1;
    }
};

// capes.txt: what the in-game mod needs to know to put one on the player.
struct Cape {
    std::string owner, file;                         // "item:<id>" of armor or "part:<id>" of a part of a character, and the name of the character file
    int locator = 9, layer = 10; bool same = false;  // same: it is made of what the armor is made of
    float offset[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
struct List { std::vector<Cape> all; bool tagged = false; const Cape* of(const std::string& owner) const { auto low = [](std::string t) { for (char& c : t) c = char(c >= 'A' && c <= 'Z' ? c + 32 : c); return t; }; for (auto& c : all) if (low(c.owner) == low(owner)) return &c; return nullptr; } };  // tagged: some have a tint that names a material
inline std::string toText(const List& l) {
    std::ostringstream o; o.imbue(std::locale::classic()); if (l.tagged) o << "materials\n";
    for (auto& c : l.all) { o << "cape " << c.owner << ' ' << c.file << ' ' << c.locator << ' ' << c.layer << ' ' << c.same; for (float f : c.offset) o << ' ' << f; o << "\n"; } return o.str();
}
inline List fromText(const std::string& t) {
    List r; std::istringstream in(t);
    for (std::string l; std::getline(in, l);) {
        std::istringstream s(l); s.imbue(std::locale::classic()); std::string k; if (!(s >> k)) continue; if (k == "materials") r.tagged = true; if (k != "cape") continue;
        Cape c; bool ok = bool(s >> c.owner >> c.file >> c.locator >> c.layer >> c.same) && c.file.size() < 100 && c.locator >= 0 && c.locator < 255 && c.layer >= 0 && c.layer < 64;
        for (float& f : c.offset) ok = ok && (s >> f) && std::isfinite(f) && std::fabs(f) < 1000;
        if (ok) r.all.push_back(c);
    }
    return r;
}
}  // namespace capes

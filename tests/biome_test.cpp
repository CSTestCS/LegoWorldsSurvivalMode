// The app grows its sample worlds with copies of the game's noise. Here they are held against what the game's own functions give.
#include <cstdio>
#include "../src/biome.h"
#include "biome_reference.h"
using namespace biome;
static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) { bad++; std::printf("FAILED: %s\n", what); } }
static bool near(float a, float b, float by = 2e-3f) { return std::fabs(a - b) <= by * std::max(1.f, std::fabs(b)); }

int main() {
    std::map<std::string, std::array<int, 3>> count;
    for (auto& r : kNoise) {
        Fn f; f.gen = std::make_unique<Gen>(Noises::kindOf(r.gen), r.seed); if (f.gen->kind == Gen::SMOOTH) for (int i = 0; i < 2; i++) std::copy_n(kLeans[i], 3, f.gen->g[i]);
        f.octaves.v = float(r.octaves); f.freq.v = r.freq; f.scale.v = r.scale; f.pre.v = r.pre; f.post.v = r.post; f.w.v = r.w; f.d.v = r.d; f.h.v = r.h;
        auto& c = count[r.gen]; c[0]++; const float a = f(r.x, r.z), b = f(r.x, r.y, r.z); if (!near(a, r.flat)) { c[1]++; if (c[1] < 3) std::printf("%s flat %g, the game has %g\n", r.gen, a, r.flat); } if (!near(b, r.deep)) { c[2]++; if (c[2] < 3) std::printf("%s deep %g, the game has %g\n", r.gen, b, r.deep); }
    }
    for (auto& c : count) { std::printf("%s: %d numbers, %d and %d differ\n", c.first.c_str(), c.second[0], c.second[1], c.second[2]); check(!c.second[1] && !c.second[2], c.first.c_str()); }
    Fn p; p.gen = std::make_unique<Gen>(Gen::FINE, 1); p.octaves.v = 2; p.freq.v = 9; p.scale.v = 5;
    for (auto& g : kGrids) { std::vector<float> o; sample(p, g.n, g.how, g.size, g.size, g.x, g.z, o); int k = 0, off = 0; for (int z = 0; z < g.size; z += 7) for (int x = 0; x < g.size; x += 5) off += !near(o[size_t(z * g.size + x)], g.v[k++]); if (off) std::printf("filling in, way %d with %d samples over %d: %d of %d differ\n", g.how, g.n, g.size, off, k); check(!off, "filling in between samples"); }
    {   // files keep everything they had
        const char* text = "BiomeFileVersion 5 // new\n;old\nColour = < 1, 2.5, 30 >\nStage \"HeightMap\"\n{\n\tNoiseFunction \"a b\" {\n NoiseGen = #PerlinV2\n Scale = \"other\"\n }\n\tAddModifier \"Noise\"\n\t{ }\n}\nUnlocked\n{\n\t\"X\"\n}\n"; Lines l = parse(text); const std::string w = write(l);
        check(l.size() == 4 && l[1].v.size() == 5 && l[2].in.size() == 2 && l[2].in[0].word() == "a b" && l[2].in[0].in.size() == 2 && l[3].in[0].key == "\"X\"", "reading a file"); check(write(parse(w)) == w && w.find("Colour = < 1, 2.5, 30 >\r\n") != w.npos, "writing it again"); check(write(parse("}}{{ a = {")).size() > 0, "a broken file");
    }
    {   // the same seed grows the same land, another one doesn't, and a sum that goes round in a circle ends
        const Lines d = parse(kPlainLand); auto a = grow(d, {}, 5, 2), b = grow(d, {}, 5, 2), c = grow(d, {}, 6, 2); int same = 0, other = 0, grass = 0, low = 1 << 30, high = -low; for (size_t i = 0; i < a->v.size(); i++) { same += a->v[i].top == b->v[i].top; other += a->v[i].top != c->v[i].top; grass += !a->v[i].layers.empty() && a->v[i].layers[0].brick->type == "Grass"; low = std::min(low, a->v[i].top); high = std::max(high, a->v[i].top); }
        check(same == 4096 && other > 2000 && grass == 4096 && high > low + 5 && low > 0, "growing land"); check(a->rest == "Stone" && a->water == "RiverWater", "what is below");
        Lines loop = parse("Stage \"HeightMap\"\n{\nNoiseFunction \"x\"\n{\nNoiseGen = #Addition\nInput = \"x\"\nInput = \"x\"\nScale = \"x\"\n}\nAddModifier \"Noise\"\n{\nInput = \"x\"\n}\n}\n"); check(grow(loop, {}, 1, 1)->v.size() == 1024, "a noise made of itself");
        Lines sea = parse(kPlainLand); need(noise(sea, "Hills")->in, "PostScaleOffset").v = {"-9"}; auto s = grow(sea, {}, 5, 1); check(s->v[0].top < -11 && s->v[0].layers.at(0).brick->type == "Sand", "the bottom of the sea");
    }
    std::puts(bad ? "biome test FAILED" : "biome test passed"); return bad ? 1 : 0;
}

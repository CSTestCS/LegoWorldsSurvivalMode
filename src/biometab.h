// The Biomes tab: the land, what it is made of, its sky and who lives there, next to a sample world grown from a seed.
#pragma once
static biome::NewBiome g_biome; static bool g_biomeUnsaved = false; static std::vector<biome::NewBiome> g_biomes;
static void refreshBiomes() { g_biomes.clear(); if (!g_game.empty()) g_biomes = loadBiomes(g_game); }
static std::vector<std::string> mine() { std::vector<std::string> v; for (auto& b : g_biomes) v.push_back(b.themeName()); return v; }
static path biomesDir() { return modDir(g_game) / L"biomes"; }
static std::string themeTitle(const std::string& t) { for (auto& b : g_biomes) if (b.themeName() == t) return b.name; return content::pretty(t); }

// What the game's own biomes have to choose from.
struct Palette { std::vector<Option> life, things, places; std::vector<std::string> music, wet, day, night; const void* of = nullptr; };
static const Palette& palette() {
    static Palette p; if (!g_world || busy() || p.of == g_world.get()) return p;
    p = {}; p.of = g_world.get(); std::set<std::string> have[7]; auto put = [&](int k, std::vector<std::string>& to, const std::string& s) { if (!s.empty() && have[k].insert(content::upper(s)).second) to.push_back(s); };
    auto option = [&](int k, std::vector<Option>& to, const std::string& s) { if (!s.empty() && have[k].insert(content::upper(s)).second) { const size_t cut = s.find_last_of("/\\"); const std::string last = cut == s.npos ? s : s.substr(cut + 1); auto* c = k ? nullptr : g_world->catalog.find(s); to.push_back({s, c ? c->label : content::pretty(last) + (cut == s.npos || !cut ? "" : "  (" + content::pretty(s.substr(0, cut)) + ")")}); } };
    for (auto& c : g_world->catalog.chars) option(0, p.life, c.id);
    for (auto& f : g_world->files.names) if (!f.compare(0, kThemes.size(), kThemes) && content::ends(f, ".TXT") && !content::ends(f, "\\INDEX.TXT")) try {
        const biome::Lines t = biome::parse(g_world->files.readText(f)); auto word = [&](const char* k) { auto* l = biome::find(t, k); return l ? l->word() : std::string(); };
        put(3, p.music, word("SurfaceThemeMusicTrack")); put(4, p.wet, word("UnderwaterThemeMusicTrack")); put(5, p.day, word("DayTimeAmbienceTrack")); put(6, p.night, word("NightTimeAmbienceTrack"));
        for (auto& l : t) for (auto& x : l.in) { const std::string k = content::upper(x.key); if (k == "ADDCHARACTER") option(0, p.life, x.word()); else if (k == "STARTPROP") option(1, p.things, x.word()); else if (k == "ADDKOLONYTYPE") option(2, p.places, x.word()); }
    } catch (std::exception&) {}
    for (auto* v : {&p.life, &p.things, &p.places}) std::sort(v->begin(), v->end(), [](auto& a, auto& b) { return a.name < b.name; });
    for (auto* v : {&p.music, &p.wet, &p.day, &p.night}) std::sort(v->begin(), v->end());
    return p;
}
static std::string brickName(const std::string& id) { const int m = sm::findMaterial(id); return m < 0 ? id : sm::plainId(madeOf(m).id) == sm::plainId(id) ? madeOf(m).name : madeOf(m).name + "  (" + id + ")"; }

static void openBiome(const biome::NewBiome& b) { g_biome = b; g_biomeUnsaved = false; }
static void themeFrom(biome::NewBiome& b, const std::string& name) { if (g_world->files.has(kThemes + name + ".TXT")) b.theme = biome::parse(g_world->files.readText(kThemes + name + ".TXT")); }
// Everything a biome of the game has, as a new one.
static void copyBiome(const std::string& from, biome::NewBiome& b) {
    b.def = biome::parse(g_world->files.readText(kLands + from + ".TXT")); if (auto* t = biome::find(b.def, "DefaultTheme")) themeFrom(b, t->word());
    const std::string map = "STUFF\\TERRAFORM\\BIOMES\\GALAXYMAPBIOMECOLOURS.TXT"; if (g_world->files.has(map)) for (auto& l : biome::parse(g_world->files.readText(map))) if (auto* n = biome::find(l.in, "Name"); n && biome::same(n->word(), from)) for (auto& c : {std::pair{"Colour", b.land}, {"WaterColour", b.sea}}) if (auto* x = biome::find(l.in, c.first)) { int k = 0; for (size_t i = 0; i < x->v.size() && k < 3; i++) if (x->isNumber(i)) c.second[k++] = std::clamp(x->number(0, i) / 255, 0.f, 1.f); }
}
static void newBiome() {
    biome::NewBiome b; b.def = biome::parse(biome::kPlainLand); const auto& t = g_world->catalog.themes; std::string like = t.empty() ? "" : t[0]; for (const char* k : {"DefaultPlanes", "DefaultForest", "DefaultWoodland"}) if (auto it = std::find_if(t.begin(), t.end(), [&](auto& x) { return biome::same(x, k); }); it != t.end()) { like = *it; break; }
    try { if (!like.empty()) themeFrom(b, like); } catch (std::exception&) {}
    openBiome(b);
}
static bool saveBiome() {
    if (!ready()) return false;
    for (char& c : g_biome.name) if (uint8_t(c) < 32 || c == '"') c = ' ';
    const std::string id = g_biome.id.empty() ? freeId(g_biome.name, biomesDir(), "biome") : g_biome.id; std::error_code ec; sm::fs::create_directories(biomesDir(), ec);
    if (!sm::writeFile(biomesDir() / (id + ".land"), biome::write(g_biome.def)) || !sm::writeFile(biomesDir() / (id + ".theme"), biome::write(g_biome.theme)) || !sm::writeFile(biomesDir() / (id + ".txt"), biome::settingsText(g_biome))) { say("Couldn't save into the game folder.", true); return false; }
    g_biome.id = id; g_biomeUnsaved = false; refreshItems(); addToGame(g_biome.name); return true;
}

// --- The sample world ------------------------------------------------------------------------------------------------------------------
static struct Sampling { unsigned seed = 1; int size = 1, island = 0; std::future<std::shared_ptr<Land>> job; std::string shown, asked; std::shared_ptr<Land> land; GpuMesh ground, water; ID3D11ShaderResourceView* wet = nullptr; double since = 0; float yaw = 35, pitch = 32, dist = 1; Vec sky{.62f, .78f, .9f}; } g_sample;
static void biomeView() {
    Sampling& s = g_sample; static const int kSizes[] = {4, 6, 10, 16}; static const char* const kSizeNames[] = {"Small", "Medium", "Large", "Huge"}; if (s.shown.empty() && s.asked.empty() && !s.since) { s.seed = unsigned(GetTickCount64() % 1000000); s.since = -1; }
    const float unit = ImGui::GetFontSize() / 18; if (ImGui::Button("New seed")) s.seed = unsigned((s.seed * 1103515245u + 12345u + unsigned(GetTickCount64())) % 1000000u);
    ImGui::SetItemTooltip("Grow another piece of land with the same rules"); ImGui::SameLine(); ImGui::SetNextItemWidth(110 * unit); int seed = int(s.seed); if (ImGui::InputInt("##seed", &seed, 0)) s.seed = unsigned(std::clamp(seed, 0, 999999999)); ImGui::SetItemTooltip("The seed this sample world grows from"); ImGui::SameLine(); ImGui::SetNextItemWidth(110 * unit); ImGui::Combo("##size", &s.size, kSizeNames, 4); ImGui::SetItemTooltip("How much of the world to show");
    static std::vector<std::string> islands; static const void* of; if (g_world && !busy() && of != g_world.get()) { of = g_world.get(); islands = {"Flat"}; for (auto& i : g_world->islands) islands.push_back(i); s.island = 0; for (size_t i = 1; i < islands.size(); i++) if (!s.island && islands[i].find("DEFAULT") != std::string::npos) s.island = int(i); }
    if (islands.size() > 1) { ImGui::SameLine(); ImGui::SetNextItemWidth(-1); if (ImGui::BeginCombo("##island", (s.island ? "On " + content::pretty(islands[size_t(s.island)]) : "On level ground").c_str())) { for (int i = 0; i < int(islands.size()); i++) if (ImGui::Selectable((i ? content::pretty(islands[size_t(i)]) : "Level ground").c_str(), s.island == i)) s.island = i; ImGui::EndCombo(); } ImGui::SetItemTooltip("The shape of the world underneath, which the game adds to every biome"); }
    // Growing it takes a moment, so it happens beside the window, and not while a number is still being dragged.
    std::string want = biome::write(g_biome.def) + "|" + std::to_string(s.seed) + "|" + std::to_string(s.size) + "|" + std::to_string(s.island); static std::string last; if (want != last) { last = want; s.since = ImGui::GetTime(); }
    if (s.job.valid() && s.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { s.land = s.job.get(); s.shown = s.asked; if (s.land) { if (s.land->ground.empty()) s.ground.count = 0; else s.ground.set(s.land->ground); if (s.land->water.empty()) { drop(s.water.vb); s.water.count = 0; } else { s.water.set(s.land->water); tex::Image im; im.w = im.h = 4; for (int i = 0; i < 16; i++) im.px.insert(im.px.end(), 4, 165);  /* 65%, mixed in already */ drop(s.wet); s.wet = makeTexture(im); } } }
    if (!s.job.valid() && want != s.shown && ImGui::GetTime() - s.since > (s.land ? .12 : 0) && g_world && !busy()) {
        biome::Lines island; if (s.island > 0 && size_t(s.island) < islands.size()) try { island = biome::parse(g_world->files.readText(kIslands + islands[size_t(s.island)] + ".TXT")); } catch (std::exception&) {}
        s.asked = want; s.job = std::async(std::launch::async, [def = g_biome.def, island, seed = s.seed, n = kSizes[s.size], mats = sm::gMaterials] { try { return std::make_shared<Land>(landOf(*biome::grow(def, island, seed, n), mats)); } catch (std::exception&) { return std::shared_ptr<Land>(); } });
    }
    const biome::Line* air = biome::find(g_biome.theme, "Atmospherics"); Vec sky{.62f, .78f, .9f}; if (air) { if (auto* f = biome::find(air->in, "LocalFogColor")) { float c[3]; int k = 0; for (size_t i = 0; i < f->v.size() && k < 3; i++) if (f->isNumber(i)) c[k++] = std::clamp(f->number(0, i) / 255, 0.f, 1.f); if (k == 3) sky = Vec{c[0], c[1], c[2]} * .8f + Vec{.62f, .78f, .9f} * .2f; } if (auto* t = biome::find(air->in, "FixedTimeOfDay")) { const float h = t->number(12); if (h < 5 || h > 21) sky = sky * .22f; else if (h < 7 || h > 19) sky = sky * .6f; } }
    static Target t; ImVec2 room = ImGui::GetContentRegionAvail(); const bool odd = s.land && !s.land->strange.empty(); const float side = std::max(64.f, std::min(room.x, room.y - ImGui::GetTextLineHeightWithSpacing() * (odd ? 4.f : 2.f))); t.ensure(std::clamp(int(side) * 2, 128, 2048)); std::vector<Drawn> things; float scale = .1f, mid = 0;
    if (s.land) { scale = 16 / s.land->across; mid = (s.land->low * .3f + s.land->high * .7f) * scale * .6f; Drawn d{&s.ground, scaleBy(scale), {1, 1, 1}, nullptr, .05f, -1}; things.push_back(d); if (s.water.count) { Drawn w{&s.water, scaleBy(scale), {1, 1, 1}, s.wet, .5f, -1}; w.face = true; things.push_back(w); } }
    const float ry = s.yaw * .0174533f, rp = s.pitch * .0174533f; const Vec at{0, mid, 0}; const float bg[4] = {sky.x, sky.y, sky.z, 1}; auto pose = std::move(g_pose); g_pose.clear(); render(t, at + Vec{std::sin(ry) * std::cos(rp), std::sin(rp), std::cos(ry) * std::cos(rp)} * (36 * s.dist), at, 38, things, bg); g_pose = std::move(pose); g_ctx->OMSetRenderTargets(1, &g_backView, nullptr);
    ImGui::Image((ImTextureID)t.srv, {side, side}); ImGui::SetCursorScreenPos(ImGui::GetItemRectMin()); ImGui::InvisibleButton("orbit", {side, side});
    if (ImGui::IsItemActive()) { s.yaw -= ImGui::GetIO().MouseDelta.x * .5f; s.pitch = std::clamp(s.pitch + ImGui::GetIO().MouseDelta.y * .5f, -10.f, 89.f); } if (ImGui::IsItemHovered()) s.dist = std::clamp(s.dist * (1 - ImGui::GetIO().MouseWheel * .1f), .12f, 3.f);
    ImGui::TextDisabled("%s", s.job.valid() || want != s.shown ? "Growing..." : "Drag to turn, scroll to zoom."); ImGui::SetItemTooltip("The land and its bricks grow the way they do in the game.\nTrees, buildings and characters aren't shown here.");
    if (odd) { std::string l; for (size_t i = 0; i < std::min<size_t>(4, s.land->strange.size()); i++) l += (i ? ", " : "") + s.land->strange[i]; ImGui::PushTextWrapPos(); ImGui::TextDisabled("Shown in grey, because their colors aren't known: %s", l.c_str()); ImGui::PopTextWrapPos(); }
}

// --- Editing ----------------------------------------------------------------------------------------------------------------------------
static float labelRoom() { return -150 * ImGui::GetFontSize() / 18; }
// One number of the file, shown in units that mean something. It can also follow a noise, as in some of the game's biomes.
static bool field(biome::Lines& in, const char* key, const char* label, float usual, float unit, float offset, float lo, float hi, const char* fmt, const char* tip = nullptr) {
    biome::Line* l = biome::find(in, key); ImGui::PushID(key); bool ch = false;
    if (l && !l->isNumber()) { const std::string n = "Follows " + l->word(); ImGui::SetNextItemWidth(labelRoom()); if (ImGui::Button((n + "##f").c_str(), {ImGui::GetContentRegionAvail().x + labelRoom(), 0})) { l->v = {biome::real(usual)}; ch = true; } ImGui::SetItemTooltip("It changes from place to place with this noise. Click to make it one number."); ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x); ImGui::TextUnformatted(label); ImGui::PopID(); return ch; }
    float v = ((l ? l->number(usual) : usual) - offset) * unit; ImGui::SetNextItemWidth(labelRoom()); const float step = std::max(.001f, std::fabs(v) * .01f);
    if (ImGui::DragFloat(label, &v, step, lo, hi, fmt)) { if (std::isfinite(v)) { biome::need(in, key, {"0"}).v = {biome::real(std::clamp(v, lo, hi) / unit + offset)}; ch = true; } } ImGui::SetItemTooltip("%s%sDrag it, or double-click to type a number", tip ? tip : "", tip ? "\n" : ""); ImGui::PopID(); return ch;
}
static bool choice(biome::Lines& in, const char* key, const char* label, const char* const* ids, const char* const* names, int n, const char* usual, const char* tip = nullptr) {
    biome::Line* l = biome::find(in, key); const std::string now = l ? l->word() : usual; std::string shown = now; for (int i = 0; i < n; i++) if (biome::same(ids[i], now)) shown = names[i]; bool ch = false; ImGui::SetNextItemWidth(labelRoom());
    if (ImGui::BeginCombo((std::string(label) + "##" + key).c_str(), shown.c_str())) { for (int i = 0; i < n; i++) if (ImGui::Selectable(names[i], biome::same(ids[i], now))) { const bool number = std::isdigit(uint8_t(ids[i][0])); biome::need(in, key, {"0"}).v = {(number ? "" : "#") + std::string(ids[i])}; ch = true; } ImGui::EndCombo(); }
    if (tip) ImGui::SetItemTooltip("%s", tip);
    return ch;
}
static const char* const kNoiseIds[] = {"PerlinV2", "PerlinV1", "RidgedMultifractal", "WhiteNoise"}; static const char* const kNoiseNames[] = {"Rolling hills", "Wide waves", "Mountain ridges", "Scattered specks"};
static const char* mixName(const std::string& g) { return biome::same(g, "Addition") ? "The sum of" : biome::same(g, "Subtraction") ? "The difference between" : biome::same(g, "Multiply") ? "The product of" : biome::same(g, "Wood") ? "Rings of" : nullptr; }
// high: it says how high the land is, so its numbers are in bricks.
static bool noiseForm(biome::Lines& def, const std::string& name, bool high, int deep = 0) {
    biome::Line* f = biome::noise(def, name); if (!f) { ImGui::TextDisabled("%s isn't in this biome.", name.c_str()); return false; }
    if (deep > 6) return false;
    bool ch = false; ImGui::PushID(name.c_str()); auto& in = f->in; auto* g = biome::find(in, "NoiseGen"); const std::string kind = g ? g->word() : "PerlinV2"; const float unit = high ? 1 / .096f : 1; const char* f1 = high ? "%.1f bricks" : "%.3g";
    if (const char* mix = mixName(kind)) { ImGui::TextUnformatted(mix); ImGui::Indent(); for (auto& l : in) if (biome::same(l.key, "Input")) for (size_t i = 0; i < l.v.size(); i++) if (ImGui::TreeNodeEx((l.word(i) + "##" + std::to_string(i)).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s", l.word(i).c_str())) { ch |= noiseForm(def, l.word(i), high && !biome::same(kind, "Multiply"), deep + 1); ImGui::TreePop(); } ImGui::Unindent(); f = biome::noise(def, name); if (!f) { ImGui::PopID(); return ch; } }
    else {
        ch |= choice(in, "NoiseGen", "Shape", kNoiseIds, kNoiseNames, 4, "PerlinV2"); auto* w = biome::find(in, "NoiseMapWidth"); const float wide = w && w->isNumber() ? std::max(1.f, w->number(1024)) : 1024; auto* q = biome::find(in, "Frequency");
        if (q && !q->isNumber()) ch |= field(in, "Frequency", "Across", 1, 1, 0, .01f, 1000, "%.3g"); else { float s = wide / std::max(1e-4f, q ? q->number(1) : 1); ImGui::SetNextItemWidth(labelRoom()); if (ImGui::DragFloat("Across", &s, std::max(.1f, s * .01f), 2, 20000, "%.0f studs", ImGuiSliderFlags_AlwaysClamp)) { biome::need(in, "Frequency", {"1.0"}).v = {biome::real(wide / std::clamp(s, 2.f, 20000.f))}; ch = true; } ImGui::SetItemTooltip("From one top to about the next. Drag it, or double-click to type a number"); }
        { auto* o = biome::find(in, "Octaves"); if (o && !o->isNumber()) ch |= field(in, "Octaves", "Detail", 1, 1, 0, 1, 10, "%.0f"); else { int n = o ? int(o->number(1)) : 1; ImGui::SetNextItemWidth(labelRoom()); if (ImGui::SliderInt("Detail", &n, 1, 8, "%d", ImGuiSliderFlags_AlwaysClamp)) { biome::need(in, "Octaves", {"1"}).v = {std::to_string(n)}; ch = true; } ImGui::SetItemTooltip("Smaller shapes on top of the big ones, each half as wide as the one before"); } }
        if (biome::same(kind, "RidgedMultifractal")) ch |= field(in, "Lacunarity", "Roughness", 2, 1, 0, 1.1f, 6, "%.2f", "How much smaller each next level of detail is");
    }
    ch |= field(in, "Scale", high ? "Height" : "Strength", 1, unit, 0, -5000, 5000, f1, high ? "Up and down from the middle" : nullptr); ch |= field(in, "PostScaleOffset", high ? "Raised by" : "Added", 0, unit, 0, -5000, 5000, f1, high ? "Moves all of it up or down. Water stands at 0" : nullptr);
    auto limit = [&](const char* key, const char* label, float at) { auto* l = biome::find(in, key); bool on = l; ImGui::PushID(key); if (ImGui::Checkbox("##on", &on)) { if (on) in.push_back(biome::line(key, {biome::real(at)})); else in.erase(in.begin() + (l - in.data())); ch = true; } ImGui::PopID(); ImGui::SameLine(0, 4); if (on && biome::find(in, key)) ch |= field(in, key, label, at, unit, 0, -5000, 5000, f1); else { ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", label); } };
    limit("UpperClamp", "Never higher than", high ? 5 : 1); limit("LowerClamp", "Never lower than", 0); ImGui::PopID(); return ch;
}
static std::string freeNoise(biome::Lines& def, const std::string& base) { for (int n = 1;; n++) if (std::string s = base + std::to_string(n); !biome::noise(def, s)) return s; }
static std::string addNoise(biome::Lines& def, biome::Line& stage, const std::string& base, const char* kind, float wide, float scale, float post) {  // in front of everything that uses it
    const std::string n = freeNoise(def, base); size_t at = 0; while (at < stage.in.size() && biome::same(stage.in[at].key, "NoiseFunction")) at++;
    stage.in.insert(stage.in.begin() + long(at), biome::block("NoiseFunction", {biome::quoted(n)}, {biome::line("NoiseGen", {std::string("#") + kind}), biome::line("Frequency", {biome::real(1024 / wide)}), biome::line("Octaves", {"1"}), biome::line("Scale", {biome::real(scale)}), biome::line("PostScaleOffset", {biome::real(post)})})); return n;
}
static biome::Line& stageOf(const char* name) { if (auto* s = biome::stage(g_biome.def, name)) return *s; g_biome.def.push_back(biome::block("Stage", {biome::quoted(name)})); return g_biome.def.back(); }
static bool landForm() {
    bool ch = false; auto& def = g_biome.def; auto& st = stageOf("HeightMap"); static const char* const kBlend[] = {"Add", "Multiply", "Divide"}; static const char* const kBlendNames[] = {"Added to what is above", "Multiplied with it", "Dividing it"};
    static const char* const kSamples[] = {"2", "4", "8", "16", "32"}; static const char* const kSampleNames[] = {"Very soft", "Soft", "Medium", "Sharp", "Every stud"}; static const char* const kWays[] = {"Bilinear", "Bicubic", "None"}; static const char* const kWayNames[] = {"Straight slopes", "Round slopes", "Steps"};
    int kill = -1, up = -1, k = 0; for (size_t i = 0; i < st.in.size(); i++) if (biome::same(st.in[i].key, "AddModifier")) {
        auto& in = st.in[i].in; const std::string t = st.in[i].word(); auto* src = biome::find(in, "Input"); auto* f = src ? biome::noise(def, src->word()) : nullptr; auto* g = f ? biome::find(f->in, "NoiseGen") : nullptr; std::string title = t; const bool noise = biome::same(t, "Noise"), square = biome::same(t, "SquareNoise");
        if (noise || square) { title = square ? "Blocks" : "Hills"; if (g) { title = mixName(g->word()) ? "A mix" : g->word(); for (int q = 0; q < 4; q++) if (biome::same(kNoiseIds[q], title)) title = kNoiseNames[q]; if (square) title += ", in blocks"; } if (src) title += "  (" + src->word() + ")"; }
        else for (auto& n : {std::pair{"Quantise", "Terraces"}, {"BoxSmooth", "Smoothing"}, {"Erosion", "Erosion"}, {"CircularFalloff", "Lower towards the edges"}, {"CliffCreation", "Cliffs"}}) if (biome::same(t, n.first)) title = n.second;
        ImGui::PushID(int(i)); k++; const bool open = ImGui::TreeNodeEx("m", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", title.c_str());
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 2 * ImGui::GetFrameHeight() - 6); ImGui::BeginDisabled(k == 1); if (ImGui::ArrowButton("up", ImGuiDir_Up)) up = int(i); ImGui::EndDisabled(); ImGui::SetItemTooltip("Earlier"); ImGui::SameLine(0, 4); if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0})) kill = int(i); ImGui::SetItemTooltip("Remove");
        if (open) {
            if ((noise || square) && src) { const std::string name = src->word(); ch |= noiseForm(def, name, biome::blendOf(in) == 0); }
            if (noise || square) ch |= choice(in, "BlendMode", "Combined", kBlend, kBlendNames, 3, "Add");
            if (noise) { ch |= choice(in, "SampleSize", "Softness", kSamples, kSampleNames, 5, "4", "How many points the game works out in every 32 by 32 studs"); ch |= choice(in, "Interpolation", "Between points", kWays, kWayNames, 3, "Bilinear"); }
            if (square) { ch |= field(in, "ScaleX", "Block width", 1, 1, 0, 1, 512, "%.0f studs"); ch |= field(in, "ScaleZ", "Block depth", 1, 1, 0, 1, 512, "%.0f studs"); }
            if (biome::same(t, "Quantise")) { ch |= field(in, "BandingHeight", "Step height", .6f, 1 / .096f, 0, .3f, 500, "%.1f bricks"); ch |= field(in, "BlendStartPerc", "Flat part", .5f, 100, 0, 0, 99, "%.0f%%", "How much of every step is flat before it goes up to the next"); }
            if (biome::same(t, "Erosion")) { ch |= field(in, "NumCycles", "Times", 1, 1, 0, 1, 50, "%.0f"); ch |= field(in, "Smoothness", "Strength", 1, 1, 0, .01f, 50, "%.2f"); }
            if (biome::same(t, "CircularFalloff")) { ch |= field(in, "BeginFalloffRange", "Starts at", .5f, 100, 0, 0, 100, "%.0f%%"); ch |= field(in, "EndFalloffRange", "Ends at", .95f, 100, 0, 1, 200, "%.0f%%"); }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (ImGui::Button("Add a shape")) ImGui::OpenPopup("shape");
    if (ImGui::BeginPopup("shape")) {
        auto add = [&](const char* what, const char* base, const char* kind, float wide, float scale, float post, const char* samples) { if (!ImGui::Selectable(what)) return; const std::string n = addNoise(def, st, base, kind, wide, scale, post); st.in.push_back(biome::block("AddModifier", {biome::quoted("Noise")}, {biome::line("Input", {biome::quoted(n)}), biome::line("BlendMode", {"#Add"}), biome::line("SampleSize", {samples}), biome::line("Interpolation", {"#Bicubic"})})); ch = true; };
        add("Rolling hills", "Hills", "PerlinV2", 110, 1.5f, 0, "8"); add("Mountain ridges", "Ridges", "RidgedMultifractal", 400, 6, -2, "8"); add("Small bumps", "Bumps", "PerlinV2", 24, .3f, 0, "16");
        if (ImGui::Selectable("Square blocks")) { const std::string n = addNoise(def, st, "Blocks", "WhiteNoise", 1024, 1, .5f); st.in.push_back(biome::block("AddModifier", {biome::quoted("SquareNoise")}, {biome::line("Input", {biome::quoted(n)}), biome::line("BlendMode", {"#Add"}), biome::line("ScaleX", {"16"}), biome::line("ScaleZ", {"16"})})); ch = true; }
        if (ImGui::Selectable("Terraces")) { st.in.push_back(biome::block("AddModifier", {biome::quoted("Quantise")}, {biome::line("BandingHeight", {"0.96"}), biome::line("BlendStartPerc", {"0.7"})})); ch = true; }
        if (ImGui::Selectable("Smoothing")) { st.in.push_back(biome::block("AddModifier", {biome::quoted("BoxSmooth")})); ch = true; } if (ImGui::Selectable("Erosion")) { st.in.push_back(biome::block("AddModifier", {biome::quoted("Erosion")}, {biome::line("NumCycles", {"4"}), biome::line("Smoothness", {"2.0"})})); ch = true; }
        ImGui::EndPopup();
    }
    if (up >= 0) for (int j = up - 1; j >= 0; j--) if (biome::same(st.in[size_t(j)].key, "AddModifier")) { std::swap(st.in[size_t(up)], st.in[size_t(j)]); ch = true; break; }
    if (kill >= 0) { st.in.erase(st.in.begin() + kill); ch = true; } return ch;
}
static bool brickPick(const char* label, biome::Line& l) {
    auto& cells = g_world->cells; const int m = sm::materialOfCell(l.word()); if (m >= 0) { const auto& c = madeOf(m); ImGui::ColorButton("##c", {c.rgb[0], c.rgb[1], c.rgb[2], 1}, ImGuiColorEditFlags_NoTooltip, {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()}); ImGui::SameLine(0, 4); }
    size_t i; ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x + labelRoom()); if (!pick(label, brickName(l.word()), cells.size(), [&](size_t q) { return brickName(cells[q].first); }, i)) return false; l.v = {"#" + cells[i].first}; return true;
}
static const char* const kHeights[] = {"StartBlendInHeight", "EndBlendInHeight", "StartBlendOutHeight", "EndBlendOutHeight"};
// The layers are lines one after another: BeginLayer, its thickness, its bricks, EndLayer.
static bool groundForm() {
    bool ch = false; auto& st = stageOf("Composition"); using biome::same; int n = 0; for (size_t m = 0; m < st.in.size(); m++) if (same(st.in[m].key, "AddModifier") && same(st.in[m].word(), "BrickComposition")) {
        auto& in = st.in[m].in; const bool sea = biome::find(in, "Underwater"), top = biome::find(in, "Ceiling"); ImGui::PushID(int(m)); const bool open = ImGui::TreeNodeEx("g", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth | (n++ ? 0 : ImGuiTreeNodeFlags_DefaultOpen), "%s", sea ? "Under water" : top ? "Ceilings of caves" : "On land"); if (!open) { ImGui::PopID(); continue; }
        const float zero = 800; std::vector<std::pair<size_t, size_t>> cut; std::vector<std::pair<size_t, biome::Lines>> put; int layer = 0; const float row = ImGui::GetFrameHeight();
        auto freshLayer = [&](const char* brick) { return biome::Lines{biome::line("BeginLayer"), biome::line("MinDepth", {"3"}), biome::line("MaxDepth", {"6"}), biome::line("AddBrickType", {std::string("#") + brick}), biome::line("Chance", {"1.0"}), biome::line("EndLayer")}; };
        auto until = [&](size_t i, const char* end) { size_t e = i; while (e < in.size() && !same(in[e].key, end)) e++; return std::min(e, in.size() - 1); };
        if (auto* d = biome::find(in, "DefaultGroundType")) { ImGui::PushID("d"); ch |= brickPick("Below them", *d); ImGui::PopID(); } if (auto* d = biome::find(in, "DefaultWaterType")) { ImGui::PushID("w"); ch |= brickPick("Water", *d); ImGui::PopID(); } else if (!sea && !top && ImGui::SmallButton("Give it a water of its own")) { in.insert(in.begin(), biome::line("DefaultWaterType", {"#RiverWater"})); ch = true; }
        for (size_t i = 0; i < in.size(); i++) {
            ImGui::PushID(int(i)); const std::string k = biome::up(in[i].key);
            if (k == "BEGINCOMPOSITION") { ImGui::SeparatorText(same(in[i].word(), "Steep") ? "On steep ground" : same(in[i].word(), "Coastline") ? "Along the coast" : in[i].word().c_str()); layer = 0; if (ImGui::SmallButton("Remove this part")) cut.push_back({i, until(i, "EndComposition")}); }
            else if (k == "STEEPCOMPOSITIONBLENDINSTART" || k == "STEEPCOMPOSITIONBLENDINEND") { float v = in[i].number(); ImGui::SetNextItemWidth(labelRoom()); if (ImGui::DragFloat(k.back() == 'T' ? "Steep from" : "Steepest from", &v, .05f, 0, 60, "%.1f plates a stud")) { in[i].v = {biome::real(v)}; ch = true; } }
            else if (k == "BEGINHEIGHTRANGE") {
                layer = 0; const size_t e = until(i, "EndHeightRange"); biome::Line* h[4] = {}; for (size_t q = i; q < e; q++) for (int w = 0; w < 4; w++) if (same(in[q].key, kHeights[w])) h[w] = &in[q];
                const bool everywhere = (!h[0] || (h[0]->isNumber() && h[0]->number() <= 0)) && (!h[3] || (h[3]->isNumber() && h[3]->number() >= 3295)); ImGui::SeparatorText(everywhere ? "At every height" : "Between two heights");
                if (everywhere) { if (ImGui::SmallButton("Only between two heights")) { static const int at[] = {780, 790, 890, 920}; for (int q = 0; q < 4; q++) if (h[q]) h[q]->v = {std::to_string(at[q])}; else put.push_back({i + 1, {biome::line(kHeights[q], {std::to_string(at[q])})}}); ch = true; } ImGui::PopID(); continue; }
                auto range = [&](const char* label, int a, int b, const char* tip) { float v[2]; bool ok = true; for (int q = 0; q < 2; q++) { auto* l = h[q ? b : a]; ok = ok && (!l || l->isNumber()); v[q] = ((l ? l->number() : a ? 3295 : 0) - zero) / 3; } if (!ok) { ImGui::TextDisabled("%s follows a noise", label); return; } ImGui::SetNextItemWidth(labelRoom()); if (ImGui::DragFloat2(label, v, .2f, -270, 830, "%.1f")) { for (int q = 0; q < 2; q++) { const std::string s = std::to_string(int(std::lround(v[q] * 3 + zero))); if (h[q ? b : a]) h[q ? b : a]->v = {s}; else put.push_back({i + 1, {biome::line(kHeights[q ? b : a], {s})}}); } ch = true; } ImGui::SetItemTooltip("%s", tip); };
                range("From", 0, 1, "In bricks above the water: where it begins, and where it has fully taken over"); range("To", 2, 3, "In bricks above the water: where it starts to end, and where it is gone"); if (ImGui::SmallButton("Remove this range")) cut.push_back({i, e});
            } else if (k == "BEGINLAYER") {
                const size_t e = until(i, "EndLayer"); biome::Line *lo = nullptr, *hi = nullptr; int bricks = 0; for (size_t q = i; q < e; q++) { if (same(in[q].key, "MinDepth")) lo = &in[q]; if (same(in[q].key, "MaxDepth")) hi = &in[q]; bricks += same(in[q].key, "AddBrickType"); }
                ImGui::AlignTextToFramePadding(); ImGui::Text(layer ? "Layer %d" : "On top", layer + 1); layer++; ImGui::SameLine(ImGui::GetCursorPosX() + 90 * ImGui::GetFontSize() / 18); int v[2] = {lo ? int(lo->number()) : 1, hi ? int(hi->number()) : 1}; ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x + labelRoom()); if (ImGui::DragInt2("plates thick", v, .1f, 0, 32)) { if (lo) lo->v = {std::to_string(std::max(0, v[0]))}; if (hi) hi->v = {std::to_string(std::max(v[0], v[1]))}; ch = true; } ImGui::SetItemTooltip("The least and the most. Three plates are as high as one brick"); ImGui::SameLine(ImGui::GetContentRegionMax().x - row); if (ImGui::Button("x", {row, 0})) cut.push_back({i, e}); ImGui::SetItemTooltip("Remove this layer");
                for (size_t q = i + 1; q < e; q++) if (same(in[q].key, "AddBrickType")) {
                    ImGui::PushID(int(q)); ImGui::Indent(); ch |= brickPick("##b", in[q]); biome::Line* c = q + 1 < e && same(in[q + 1].key, "Chance") ? &in[q + 1] : nullptr; ImGui::SameLine(0, 4); float p = (c ? c->number(1) : 1); ImGui::SetNextItemWidth(70 * ImGui::GetFontSize() / 18); if (ImGui::DragFloat("##p", &p, .01f, 0, 100, "%.2f")) { if (c) c->v = {biome::real(std::max(0.f, p))}; else put.push_back({q + 1, {biome::line("Chance", {biome::real(p)})}}); ch = true; } ImGui::SetItemTooltip("How much of it there is, next to the others in this layer");
                    if (bricks > 1) { ImGui::SameLine(ImGui::GetContentRegionMax().x - row); if (ImGui::Button("x", {row, 0})) { size_t last = q; while (last + 1 < e && !same(in[last + 1].key, "AddBrickType")) last++; cut.push_back({q, last}); } ImGui::SetItemTooltip("Remove this material"); } ImGui::Unindent(); ImGui::PopID();
                }
                ImGui::Indent(); if (ImGui::SmallButton("Mix in another material")) put.push_back({e, {biome::line("AddBrickType", {"#Stone"}), biome::line("Chance", {"0.5"})}}); ImGui::SameLine(); if (ImGui::SmallButton("Layer below")) put.push_back({e + 1, freshLayer("Mud")}); ImGui::Unindent(); i = e;
            }
            ImGui::PopID();
        }
        ImGui::Spacing(); if (!layer && ImGui::Button("Add a layer")) put.push_back({in.size(), freshLayer("Grass")});
        if (layer && ImGui::Button("Add a height range")) { biome::Lines x = {biome::line("BeginHeightRange")}; const int at[] = {60, 75, 3200, 3295}; for (int q = 0; q < 4; q++) x.push_back(biome::line(kHeights[q], {std::to_string(at[q] + (q < 2 ? 800 : 0))})); for (auto& l : freshLayer("Snow")) x.push_back(l); x.push_back(biome::line("EndHeightRange")); put.push_back({in.size(), x}); }
        ImGui::SetItemTooltip("Other bricks from a certain height up, like snow on mountains"); bool steep = false; for (auto& l : in) steep = steep || (same(l.key, "BeginComposition") && same(l.word(), "Steep"));
        if (!sea && !top && !steep) { ImGui::SameLine(); if (ImGui::Button("Add steep ground")) { biome::Lines x; if (!biome::find(in, "SteepCompositionBlendInStart")) { x.push_back(biome::line("SteepCompositionBlendInStart", {"2.5"})); x.push_back(biome::line("SteepCompositionBlendInEnd", {"3.5"})); } x.push_back(biome::line("BeginComposition", {"Steep"}, false)); for (auto& l : freshLayer("Stone")) x.push_back(l); x.push_back(biome::line("EndComposition")); put.push_back({in.size(), x}); } }
        if (!cut.empty()) { std::sort(cut.begin(), cut.end()); for (auto it = cut.rbegin(); it != cut.rend(); ++it) in.erase(in.begin() + long(it->first), in.begin() + long(std::min(it->second + 1, in.size()))); ch = true; }
        else if (!put.empty()) { std::stable_sort(put.begin(), put.end(), [](auto& a, auto& b) { return a.first < b.first; }); for (auto it = put.rbegin(); it != put.rend(); ++it) in.insert(in.begin() + long(std::min(it->first, in.size())), it->second.begin(), it->second.end()); ch = true; }
        ImGui::TreePop(); ImGui::PopID();
    }
    auto& post = stageOf("PostComposition"); size_t at = post.in.size(); for (size_t i = 0; i < post.in.size(); i++) if (same(post.in[i].key, "AddModifier") && same(post.in[i].word(), "SlopeCreation")) at = i;
    bool smooth = at < post.in.size(); if (ImGui::Checkbox("Slope bricks on hillsides", &smooth)) { if (!smooth) post.in.erase(post.in.begin() + long(at)); else { const std::string nz = addNoise(g_biome.def, post, "Slopes", "WhiteNoise", 1024, 1, 0); post.in.push_back(biome::block("AddModifier", {biome::quoted("SlopeCreation")}, {biome::line("Input", {biome::quoted(nz)}), biome::line("AllBricks")})); } ch = true; } ImGui::SetItemTooltip("Without them the land is made of plain steps");
    if (auto* c = biome::find(g_biome.def, "CaveWeight"); c && c->isNumber()) { float v = c->number(); ImGui::SetNextItemWidth(labelRoom()); if (ImGui::SliderFloat("Caves", &v, 0, 1, "%.2f")) { c->v = {biome::real(v)}; ch = true; } } return ch;
}
static bool rgbField(biome::Lines& in, const char* key, const char* label) {
    auto* l = biome::find(in, key); if (!l) return false;
    float c[3] = {}; int k = 0; for (size_t i = 0; i < l->v.size() && k < 3; i++) if (l->isNumber(i)) c[k++] = std::clamp(l->number(0, i) / 255, 0.f, 1.f); ImGui::SetNextItemWidth(labelRoom());
    if (k < 3 || !ImGui::ColorEdit3((std::string(label) + "##" + key).c_str(), c, ImGuiColorEditFlags_DisplayHex)) return false;
    l->v = {"<", biome::real(c[0] * 255), biome::real(c[1] * 255), biome::real(c[2] * 255), ">"}; return true;
}
static bool trackField(const char* key, const char* label, const std::vector<std::string>& all) { auto* l = biome::find(g_biome.theme, key); size_t i; ImGui::SetNextItemWidth(labelRoom()); auto name = [](std::string s) { for (const char* k : {"MX_Biome_", "Amb_Biome_", "MX_", "Amb_", "Music_Badger_"}) if (!s.compare(0, strlen(k), k)) { s = s.substr(strlen(k)); break; } return content::pretty(s); }; if (all.empty() || !pick(label, l ? name(l->word()) : "As usual", all.size(), [&](size_t k) { return name(all[k]); }, i)) return false; biome::need(g_biome.theme, key, {}).v = {biome::quoted(all[i])}; biome::find(g_biome.theme, key)->eq = true; return true; }
// Who and what there is: "<first> = name, Weight = 1, <last>".
static bool folk(const char* where, const char* first, const char* last, const std::vector<Option>& all, const char* add) {
    bool ch = false; auto& in = biome::needBlock(g_biome.theme, where).in; ImGui::PushID(where); auto v = biome::runs(in, first, last); int kill = -1; std::vector<float> usual; for (auto& r : v) for (size_t q = r.from; q < r.to; q++) if (biome::same(in[q].key, "Weight")) usual.push_back(in[q].number(1)); std::sort(usual.begin(), usual.end()); const float mid = usual.empty() ? 1 : usual[usual.size() / 2];
    size_t i; ImGui::SetNextItemWidth(-1); if (pick("##add", add, all.size(), [&](size_t k) { return all[k].name; }, i)) { in.push_back(biome::line(first, {biome::quoted(all[i].key)})); in.push_back(biome::line("Weight", {biome::real(mid)})); in.push_back(biome::line(last)); ch = true; }
    ImGui::BeginChild("who", {0, std::min(9.f, float(v.size()) + .3f) * ImGui::GetFrameHeightWithSpacing() + 8}, ImGuiChildFlags_Border); ImGuiListClipper clip; clip.Begin(int(v.size()), ImGui::GetFrameHeightWithSpacing());
    while (clip.Step()) for (int r = clip.DisplayStart; r < clip.DisplayEnd; r++) {
        auto& e = v[size_t(r)]; ImGui::PushID(r); biome::Line* w = nullptr; for (size_t q = e.from; q < e.to; q++) if (biome::same(in[q].key, "Weight")) w = &in[q]; std::string n = e.name; for (auto& o : all) if (biome::same(o.key, e.name)) { n = o.name; break; }
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0})) kill = r;
        ImGui::SameLine(0, 4); float f = w ? w->number(1) : 1; ImGui::SetNextItemWidth(90 * ImGui::GetFontSize() / 18); if (ImGui::DragFloat("##w", &f, std::max(.0005f, f * .01f), 0, 1000, "%.4g") && w) { w->v = {biome::real(std::max(0.f, f))}; ch = true; } ImGui::SetItemTooltip("How common, next to the others"); ImGui::SameLine(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(n.c_str()); ImGui::PopID();
    }
    ImGui::EndChild(); if (kill >= 0) { in.erase(in.begin() + long(v[size_t(kill)].from), in.begin() + long(v[size_t(kill)].to) + 1); ch = true; } ImGui::PopID(); return ch;
}
static bool skyForm() {
    bool ch = false; const Palette& p = palette(); auto& air = biome::needBlock(g_biome.theme, "Atmospherics").in; { auto* t = biome::find(air, "FixedTimeOfDay"); bool fixed = t; if (ImGui::Checkbox("Always the same time of day", &fixed)) { if (fixed) air.push_back(biome::line("FixedTimeOfDay", {"12.0"})); else air.erase(air.begin() + (t - air.data())); ch = true; } if (auto* q = biome::find(air, "FixedTimeOfDay")) { float h = q->number(12); ImGui::SetNextItemWidth(labelRoom()); char b[16]; snprintf(b, sizeof b, "%02d:%02d", int(h), int((h - std::floor(h)) * 60)); if (ImGui::SliderFloat("Time", &h, 0, 23.99f, b)) { q->v = {biome::real(h)}; ch = true; } } }
    { auto* c = biome::find(g_biome.theme, "CloudWeight"); float v = c ? c->number(1) : 1; ImGui::SetNextItemWidth(labelRoom()); if (ImGui::SliderFloat("Clouds", &v, 0, 2, "%.2f")) { auto& l = biome::need(g_biome.theme, "CloudWeight", {"1.0"}); l.v = {biome::real(v)}; ch = true; } }
    ch |= rgbField(air, "LocalFogColor", "Haze"); ch |= rgbField(air, "SunLightColor", "Sunlight"); ch |= rgbField(air, "MoonLightColor", "Moonlight"); ch |= rgbField(air, "TwilightSkyColor", "Twilight"); ch |= rgbField(air, "BelowHorizonColor", "Below the horizon"); if (biome::find(air, "FarFogDensity")) ch |= field(air, "FarFogDensity", "Haze far away", 1, 1, 0, 0, 20, "%.2f"); if (biome::find(air, "SkyTurbidity")) ch |= field(air, "SkyTurbidity", "Hazy sky", 3, 1, 0, 1, 20, "%.1f");
    ch |= trackField("SurfaceThemeMusicTrack", "Music", p.music); ch |= trackField("UnderwaterThemeMusicTrack", "Music under water", p.wet); ch |= trackField("DayTimeAmbienceTrack", "Sounds by day", p.day); ch |= trackField("NightTimeAmbienceTrack", "Sounds at night", p.night); return ch;
}
static bool lifeForm() {
    bool ch = false; const Palette& p = palette(); auto& life = biome::needBlock(g_biome.theme, "Characters").in; ch |= field(life, "LandCharacterDensity", "How many on land", .2f, 100, 0, 0, 500, "%.0f%%"); ch |= field(life, "WaterCharacterDensity", "How many in water", .01f, 100, 0, 0, 500, "%.1f%%"); ch |= folk("Characters", "AddCharacter", "EndCharacter", p.life, "Add a character or creature"); ImGui::TextDisabled("Your own characters choose their biomes on the Characters tab."); return ch;
}
static bool thingsForm() { bool ch = false; const Palette& p = palette(); ch |= field(biome::needBlock(g_biome.theme, "Props").in, "Density", "How many", .01f, 100, 0, 0, 500, "%.2f%%"); ch |= folk("Props", "StartProp", "EndProp", p.things, "Add a tree, plant, chest or other thing"); ImGui::SeparatorText("Buildings and quests"); ch |= folk("Kolonies", "AddKolonyType", "EndKolonyType", p.places, "Add a kind of settlement"); return ch; }

static void biomesTab() {
    if (!g_world || (busy() && g_biome.def.empty())) { ImGui::Spacing(); ImGui::PushTextWrapPos(); ImGui::TextUnformatted(g_game.empty() ? "Pick your LEGO Worlds folder on the Install tab first." : busy() ? "One moment, the game's biomes are being read." : g_worldError.c_str()); ImGui::PopTextWrapPos(); return; }
    if (g_biome.def.empty()) newBiome();
    ImGui::BeginChild("list", {190, 0}, ImGuiChildFlags_Border); if (ImGui::Button("New biome", {-1, 0})) newBiome();
    ImGui::Separator(); for (auto& b : g_biomes) if (ImGui::Selectable((b.name + "##" + b.id).c_str(), g_biome.id == b.id)) openBiome(b);
    if (g_biomes.empty()) ImGui::TextDisabled("Saved biomes\nappear here.");
    ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("form", {ImGui::GetContentRegionAvail().x * .5f, 0}); bool ch = false; size_t i; ImGui::BeginDisabled(busy()); ImGui::SetNextItemWidth(labelRoom()); ch |= nameField(g_biome.name); ImGui::SetNextItemWidth(labelRoom());
    if (pick("Start from", "Copy one of the game's biomes", g_world->lands.size() + 1, [&](size_t k) { return k ? content::pretty(g_world->lands[k - 1]) : std::string("Plain green hills"); }, i)) try { if (i) copyBiome(g_world->lands[i - 1], g_biome); else g_biome.def = biome::parse(biome::kPlainLand); ch = true; } catch (std::exception& e) { say(std::string("This biome can't be read: ") + e.what(), true); }
    ImGui::BeginChild("parts", {0, ImGui::GetContentRegionAvail().y - 36 - 2 * ImGui::GetStyle().ItemSpacing.y}); auto part = [&](const char* n, bool open, auto&& f) { if (ImGui::CollapsingHeader(n, open ? ImGuiTreeNodeFlags_DefaultOpen : 0)) { ImGui::PushID(n); ch |= f(); ImGui::PopID(); ImGui::Spacing(); } };
    part("Land", true, landForm); part("Bricks", true, groundForm);
    part("Sky and sounds", false, [&] { bool c = false; auto& t = g_world->catalog.themes; ImGui::SetNextItemWidth(labelRoom()); if (pick("Like", "Copy sky, sounds and life from", t.size(), [&](size_t k) { return content::pretty(t[k]); }, i)) try { themeFrom(g_biome, t[i]); c = true; } catch (std::exception& e) { say(e.what(), true); } return c | skyForm(); });
    part("Characters and creatures", false, lifeForm); part("Plants, chests and buildings", false, thingsForm);
    part("Where it is found", true, [&] {
        bool c = ImGui::Checkbox("Small worlds of its own", &g_biome.small); ImGui::SetItemTooltip("Among the small worlds the game makes with one biome each"); if (g_biome.small) { static const char* const names[] = {"As common as the others", "A few times as common", "Very common"}; static const int each[] = {1, 3, 10}; int k = g_biome.often >= 10 ? 2 : g_biome.often >= 2 ? 1 : 0; ImGui::SetNextItemWidth(labelRoom()); if (ImGui::Combo("How common", &k, names, 3)) { g_biome.often = each[k]; c = true; } }
        c |= ImGui::Checkbox("Part of bigger worlds", &g_biome.big); c |= ImGui::Checkbox("A choice when you make your own world", &g_biome.maker); static char letter = 0; static const void* of; if (g_world && !busy() && of != g_world.get()) { of = g_world.get(); try { letter = biome::zoneLetter(biome::parse(g_world->files.readText("STUFF\\TERRAFORM\\WORLDTYPES.TXT"))); } catch (std::exception&) { letter = 0; } }
        c |= ImGui::Checkbox("Worlds with nothing but your biomes", &g_biome.zone); if (g_biome.zone && letter) ImGui::TextDisabled("Every world whose seed starts with %c is made of your biomes.", letter); ImGui::SetNextItemWidth(labelRoom()); c |= ImGui::ColorEdit3("Land on map", g_biome.land); ImGui::SetNextItemWidth(labelRoom()); c |= ImGui::ColorEdit3("Water on map", g_biome.sea); ImGui::TextDisabled("Only worlds you haven't visited yet can have it."); return c; });
    ImGui::EndChild(); if (ch) g_biomeUnsaved = true;
    if (ImGui::Button(saveLabel(g_biome.id, g_biomeUnsaved), {160, 36})) saveBiome();
    if (!g_biome.id.empty() && deleteButton("Delete biome?", g_biome.name, "Worlds that have it can't be opened without it.")) { std::error_code ec; for (const char* e : {".txt", ".land", ".theme"}) sm::fs::remove(biomesDir() / (g_biome.id + e), ec); refreshItems(); newBiome(); say("Biome deleted."); if (installed()) startJob(true, "Biome deleted."); }
    ImGui::EndDisabled(); ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("view"); biomeView(); ImGui::EndChild();
}

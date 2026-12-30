// A see-through model next to the one that is being made, to line it up with. It is only ever shown here, never saved. Included by forge.cpp.
#pragma once

// key: what it is, "file:" for one from the disk. at: moved, turned and resized from where the game has it.
struct Sample {
    std::string key, name, made; content::Choice at; bool show = true, front = false, moving = false; int solid = 45; Mesh file; Dressed looks; std::vector<std::string> body; Vec middle;
    void clear() { looks.clear(); body.clear(); key.clear(); name.clear(); made.clear(); at = {}; moving = false; show = true; file.clear(); }
};
static Sample g_samples[2];                                          // one for gear and one for parts
static Sample& sampleNow() { return g_samples[g_edit == &g_part]; }

struct SampleChoice { std::string key, name, kind; int slot; };      // slot: which kind of armor sits there, or WEAPON for the hand
static int slotOfBone(const std::string& b) { return b == "Head" ? int(sm::HEAD) : b == "Spine2" ? int(sm::TORSO) : b == "RightHand" || b == "LeftHand" ? int(sm::WEAPON) : int(sm::LEGS); }
static int slotOfPool(const std::string& pool) {
    if (const content::Spot* s = content::spotFor(pool)) return slotOfBone(boneFor(pool, s->locator));
    return pool == "Head Front" ? int(sm::HEAD) : pool == "Hips" || pool == "Right Leg" ? int(sm::LEGS) : pool == "Right Hand" ? int(sm::WEAPON) : int(sm::TORSO);
}
static const struct { const char* name; int slot; std::vector<const char*> pieces; } kBodyPieces[] = {
    {"Head", sm::HEAD, {"Head Front", "Head Back"}}, {"Torso", sm::TORSO, {"Body Front", "Body Back"}}, {"Arms", sm::TORSO, {"Right Arm", "Left Arm"}}, {"Hands", sm::WEAPON, {"Right Hand", "Left Hand"}}, {"Hips", sm::LEGS, {"Hips"}}, {"Legs", sm::LEGS, {"Right Leg", "Left Leg"}},
    {"Whole body", -1, {"Head Front", "Head Back", "Body Front", "Body Back", "Right Arm", "Left Arm", "Right Hand", "Left Hand", "Hips", "Right Leg", "Left Leg"}}};
static const char* const kMine = "Yours"; static const char* const kPeopleKind = "Characters, with all they wear"; static const char* const kBodyKind = "Body"; static const char* const kBonesKind = "Skeleton";
// Everything there is to line something up with: the player's own things first, then all of the game's that is worn, carried or part of a body.
static const std::vector<SampleChoice>& sampleChoices() {
    static std::vector<SampleChoice> v; static const void* of; static unsigned at = ~0u; auto w = worldNow(); if (at == g_listed && (!w || of == w.get())) return v;
    if (!w && busy()) return v;
    at = g_listed; of = w.get(); v.clear();
    for (auto& d : g_items) v.push_back({"own:" + d.id, d.name, kMine, std::min(d.slot, int(sm::WEAPON))});
    for (auto& p : g_parts) if (content::spotFor(p.pool) || p.model) v.push_back({"lwsm:" + p.id, p.name, kMine, slotOfPool(p.pool)});
    for (auto& k : kBodyPieces) v.push_back({std::string("body:") + k.name, k.name, kBodyKind, k.slot});
    if (!w) return v;
    for (auto& k : kBodyPieces) for (auto* p : k.pieces) if (w->bones.count(p)) { v.push_back({std::string("bones:") + k.name, k.slot < 0 ? "Whole skeleton" : std::string(k.name) + " of a skeleton", kBonesKind, k.slot}); break; }
    for (auto& c : g_people) v.push_back({"me:" + c.id, c.name + " (yours)", kPeopleKind, -1});
    for (auto& l : gameLooks()) v.push_back({l.key, l.name, l.kind, l.slot});
    const auto& cat = w->catalog; std::set<int> dressed; for (auto& p : cat.parts) { auto& pool = cat.pools[size_t(p.pool)]; if (!pool.body && pool.name != "FaceTex" && !p.main.path.empty()) dressed.insert(p.owners.begin(), p.owners.end()); }
    for (auto& c : cat.chars) if (dressed.count(cd::nameHash(c.id)) || content::upper(c.items).find("DEFAULT_ITEM") != std::string::npos) v.push_back({"who:" + c.id, c.label, kPeopleKind, -1});
    return v;
}
static void takeSample(Sample& s) {
    auto w = worldNow(); const Editor& e = *g_edit; const bool file = s.key == "file:"; if (s.key.empty() || (!file && !w)) return;
    const std::string made = file ? e.pool + "|" + std::to_string(e.limb()) + "|" + std::to_string(e.def.slot) : std::to_string(g_listed) + "|" + std::to_string(uintptr_t(w.get())); if (made == s.made) return;
    s.made = made; s.looks.clear(); s.body.clear(); const std::string what = s.key.substr(s.key.find(':') + 1); Dressed& to = s.looks;
    try {
        if (file) {  // as big as the things that go there, unless it is moved
            content::NewPart p; p.pool = e.pool; p.model = true; p.both = e.limb() && limbs::paired(e.pool) && looksPaired(s.file); Vec lo, hi; bounds(s.file, lo, hi); p.scale = fittedSize(e, hi - lo, p.both); const float light[3] = {.55f, .8f, 1};
            if (e.limb()) { for (auto& x : limbsFrom(p, s.file)) if (Look* l = addLook(to, x.second, scaleBy(1), {}, light, limbs::kLimbs[x.first].bone)) { l->part = x.first; l->hash = hashOf(x.second); l->shape = std::move(x.second); } }
            else { if (sitsOnHead(e) && e.pool.empty()) p.pos[1] = .35f; const content::Spot* spot = content::spotFor(e.pool); addLook(to, s.file, placeAt(e.fit().anchor, p.pos, p.rot, p.scale), {}, light, e.pool.empty() ? boneOfSlot(e.def.slot) : boneFor(e.pool, spot ? spot->locator : -1)); }
        }
        else if (!s.key.compare(0, 4, "own:")) { const sm::ItemDef* d = nullptr; for (auto& q : g_items) if (q.id == what) d = &q; if (!d) throw content::Problem("you deleted it"); wearItem(to, d->slot, d->id, metal()); }
        else if (!s.key.compare(0, 5, "lwsm:")) wearPart(to, w->catalog, {s.key});
        else if (!s.key.compare(0, 5, "part:")) wearPart(to, w->catalog, {what});
        else if (!s.key.compare(0, 5, "item:")) holdItem(to, what);
        else if (!s.key.compare(0, 5, "body:")) { for (auto& k : kBodyPieces) if (what == k.name) s.body.assign(k.pieces.begin(), k.pieces.end()); }
        else if (!s.key.compare(0, 6, "bones:")) { for (auto& k : kBodyPieces) if (what == k.name) for (auto* p : k.pieces) wearBones(to, p, kWhite); }
        else {
            content::NewCharacter n; if (s.key[0] == 'm') { bool there = false; for (auto& c : g_people) if (c.id == what) { n = c; there = true; } if (!there) throw content::Problem("you deleted this character"); } else { copyOutfit(w->catalog, what, n); n.weapon = what; }
            dressUp(to, n);
        }
        Vec lo{1e30f, 1e30f, 1e30f}, hi = lo * -1; auto grow = [&](const GpuMesh& m, const Mat& at) { for (int i = 0; i < 8; i++) { const Vec p = apply(at, {i & 1 ? m.hi.x : m.lo.x, i & 2 ? m.hi.y : m.lo.y, i & 4 ? m.hi.z : m.lo.z}); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; } };
        for (auto& l : to.looks) grow(l->mesh, l->drawn.world);
        for (auto& b : g_body) if (std::find(s.body.begin(), s.body.end(), b.pool) != s.body.end()) grow(b.mesh, scaleBy(1));
        if (lo.x > hi.x) throw content::Problem(to.missing.empty() ? "it has no shape of its own" : to.missing[0]);
        s.middle = (lo + hi) * .5f;
    } catch (std::exception& x) { say(s.name + " can't be shown: " + x.what(), true); s.clear(); }
}
static void addSample(std::vector<Drawn>& v) {
    Sample& s = sampleNow(); if (g_edit->flat() || g_edit->def.game) return;
    takeSample(s); if (s.key.empty() || !s.show) return;
    const size_t from = v.size(); const bool moved = s.at.moved();
    for (auto& l : s.looks.looks) Dressed::add(v, *l);
    for (auto& b : g_body) if (std::find(s.body.begin(), s.body.end(), b.pool) != s.body.end()) { Drawn d{&b.mesh, scaleBy(1), {.55f, .8f, 1}, nullptr, .25f, -1}; d.soft = &b.soft; d.bone = b.pool.find("Head") == 0 ? "Head" : b.pool.find("Arm") != b.pool.npos ? (b.pool[0] == 'L' ? "LeftArm" : "RightArm") : b.pool.find("Hand") != b.pool.npos ? (b.pool[0] == 'L' ? "LeftHand" : "RightHand") : b.pool.find("Leg") != b.pool.npos ? (b.pool[0] == 'L' ? "LeftUpLeg" : "RightUpLeg") : b.pool == "Hips" ? "Pelvis" : "Spine2"; v.push_back(d); }
    for (size_t i = from; i < v.size(); i++) { v[i].ghost = float(s.solid) / 100; v[i].front = s.front; if (moved) { v[i].world = mul(v[i].world, adjusted(s.at, s.middle)); v[i].soft = nullptr; } }  // away from its place it stays in one piece
}
static void sampleUi() {
    Sample& s = sampleNow(); const Editor& e = *g_edit; ImGui::PushID("sample"); ImGui::SeparatorText("See-through model to line up with"); auto& all = sampleChoices(); const int slot = e.pool.empty() ? std::min(e.def.slot, int(sm::WEAPON)) : slotOfPool(e.pool);
    static const char* const fits[] = {"On the head", "Neck and back", "Hips and legs", "Held"}; static std::string kind; std::vector<std::string> kinds; for (auto& c : all) if (std::find(kinds.begin(), kinds.end(), c.kind) == kinds.end()) kinds.push_back(c.kind);
    if (!kind.empty() && kind != "*" && std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) kind.clear();
    std::vector<const SampleChoice*> v; for (auto& c : all) if (kind == "*" || (kind.empty() ? c.slot == slot : c.kind == kind)) v.push_back(&c);
    const char* const here = slot == sm::TORSO ? "Around the torso" : fits[slot]; const float w = ImGui::GetContentRegionAvail().x; ImGui::SetNextItemWidth(w * .38f);
    if (ImGui::BeginCombo("##kind", kind.empty() ? here : kind == "*" ? "Everything" : kind.c_str(), ImGuiComboFlags_HeightLarge)) { if (ImGui::Selectable(here, kind.empty())) kind.clear(); if (ImGui::Selectable("Everything", kind == "*")) kind = "*"; for (auto& k : kinds) if (ImGui::Selectable(k.c_str(), kind == k)) kind = k; ImGui::EndCombo(); }
    ImGui::SetItemTooltip("Which models to look through"); ImGui::SameLine(0, 4); ImGui::SetNextItemWidth(-1); size_t i;
    if (pick("##model", s.key.empty() ? "Pick a model" : s.name, v.size(), [&](size_t k) { return kind.empty() || kind == "*" ? v[k]->name + "  (" + v[k]->kind + ")" : v[k]->name; }, i)) { const int solid = s.solid; s.clear(); s.solid = solid; s.key = v[i]->key; s.name = v[i]->name; if (!s.key.compare(0, 6, "bones:")) s.front = true; }  // bones are inside the body
    ImGui::SetItemTooltip("Shown see-through on the character, where the game has it, so you can line yours up with it.\nIt is only here to help: it isn't saved and never gets into the game.");
    path p; if (ImGui::Button("Use a .fbx") && pickFile(L"Pick a model to line up with", L"FBX model\0*.fbx\0", false, L"fbx", p)) { Mesh m; std::string err; if (!loadFbx(sm::readFile(p), m, err)) say(err, true); else { const int solid = s.solid; s.clear(); s.solid = solid; s.key = "file:"; s.name = utf8(p.filename().wstring()); s.file = std::move(m); } }
    ImGui::SetItemTooltip("Any model of yours as the see-through one, without adding it to anything");
    if (!s.key.empty()) {
        ImGui::SameLine(); if (ImGui::Button(s.moving ? "Done" : "Move it")) s.moving = !s.moving;
        ImGui::SameLine(); const bool gone = ImGui::Button("Take away"); ImGui::SameLine(); ImGui::Checkbox("Show", &s.show); ImGui::SameLine(); ImGui::Checkbox("In front", &s.front); ImGui::SetItemTooltip("Also shows what is inside or behind your model"); amount("Solid", s.solid, 5, 95, "%d%%");
        if (s.moving) { numbers("Position", s.at.pos, 3, .01f, -20, 20, "%.2f"); numbers("Rotation", s.at.rot, 3, 1, -360, 360, "%.0f"); sizeField(s.at.scale, .01f, 100, "%.4g"); ImGui::BeginDisabled(!s.at.moved()); if (ImGui::Button("Put back")) s.at = {}; ImGui::EndDisabled(); }
        if (gone) s.clear();
    }
    ImGui::PopID();
}

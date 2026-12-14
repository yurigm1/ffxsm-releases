// SPDX-License-Identifier: MIT
// FFX-2 Collections / Abilities fields (game/src/fields_ffx2_collect.cpp).
// Usage: test_fields_ffx2_collect FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <set>

#include "ffxsm/changes.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static bool mine(const FieldDef& f) {
    for (const char* p : {"ffx2.dresspheres.", "ffx2.garment_grids.", "ffx2.accessories.", "ffx2.abilities."})
        if (f.id.rfind(p, 0) == 0) return true;
    return false;
}

static std::vector<const FieldDef*> collect_fields() {
    std::vector<const FieldDef*> out;
    for (const auto& f : all_fields(GameKind::FFX2))
        if (mine(f)) out.push_back(&f);
    return out;
}

static bool has(const std::vector<std::string>& v, const std::string& s) {
    for (auto& x : v)
        if (x == s) return true;
    return false;
}

static void test_table() {
    auto cf = collect_fields();
    CHECK(cf.size() == 19 + 64 + 2 * 128 + 710);
    std::set<std::string> ids;
    const Layout& l = layout_for(GameKind::FFX2);
    for (auto* f : cf) {
        CHECK(ids.insert(f->id).second);
        CHECK(f->game == GameKind::FFX2 && !f->label.empty() && !f->derived);
        CHECK(f->offset >= l.hash_begin && f->offset + f->width <= l.hash_end && f->offset + f->width <= l.foot_crc);
        CHECK(f->offset + f->width <= l.gil || f->offset >= l.gil + 4);  // Gil stays with set_gil
        // items stay with edit.h
        CHECK(f->offset + f->width <= l.item_ids || f->offset >= l.item_counts + l.item_slots);
        CHECK(f->min <= f->max);
        if (f->kind == FieldKind::Choice) CHECK(f->choices && f->choice_count > 0);
        if (f->mask) CHECK(f->kind == FieldKind::Toggle && f->width == 1);
        if (f->kind == FieldKind::Toggle) CHECK(f->mask && f->min == 0 && f->max == 1);
        if (f->id.rfind("ffx2.abilities.", 0) == 0) CHECK(f->width == 2 && f->max > 0 && f->max <= 999);
    }
    // no byte overlap among all FFX-2 fields (also other tables), except flags on different bits
    const auto& all = all_fields(GameKind::FFX2);
    for (auto* a : cf)
        for (const auto& b : all) {
            if (a == &b) continue;
            if (b.id == a->id) CHECK(false);
            bool overlap = a->offset < b.offset + b.width && b.offset < a->offset + a->width;
            if (overlap) CHECK(a->mask && b.mask && !(a->mask & b.mask));
        }
    // reference offsets (PC + 8)
    CHECK(F("ffx2.garment_grids.first_steps").offset == 0x7844 + 8 && F("ffx2.garment_grids.first_steps").mask == 1);
    CHECK(F("ffx2.garment_grids.infinity").offset == 0x7844 + 8 + 7 && F("ffx2.garment_grids.infinity").mask == 0x80);
    CHECK(F("ffx2.dresspheres.gunner").offset == 0x784D + 8 && F("ffx2.dresspheres.festivalist").offset == 0x784D + 8 + 28);
    CHECK(F("ffx2.accessories.1.type").offset == 0x7CC0 + 8 && F("ffx2.accessories.1.type").width == 2);
    CHECK(F("ffx2.accessories.128.quantity").offset == 0x7DC0 + 8 + 127);
    CHECK(F("ffx2.abilities.yuna.gunner.potshot").offset == 0x8DA0 + 8 + 0x36 && F("ffx2.abilities.yuna.gunner.potshot").max == 20);
    CHECK(F("ffx2.abilities.paine.gunner.potshot").offset == 0x9AE0 + 8 + 0x36);
    CHECK(F("ffx2.abilities.rikku.psychic.telekinesis").offset == F("ffx2.abilities.yuna.psychic.telekinesis").offset + 0x6A0);
    CHECK(F("ffx2.abilities.rikku.mascot.auto_protect").offset == 0x9440 + 8 + 0x546);
    CHECK(F("ffx2.abilities.yuna.right_pistil.white_honey").offset == 0x8DA0 + 8 + 0x15E4);
    CHECK(find_field("ffx2.abilities.rikku.trainer.kogoro_freeze") == nullptr);
    CHECK(find_field("ffx2.abilities.rikku.festivalist.slowproof") == nullptr);
    CHECK(find_field("ffx2.abilities.rikku.thief.slowproof") != nullptr);
    CHECK(find_field("ffx2.dresspheres.right_pistil") == nullptr);
    // groups: a group holds fields or subgroups, never both
    auto top = field_groups(GameKind::FFX2, "");
    CHECK(has(top, "Collections") && has(top, "Abilities"));
    auto col = field_groups(GameKind::FFX2, "Collections");
    CHECK(col.size() == 4 && has(col, "Al Bhed primers") && has(col, "Dresspheres") && has(col, "Garment grids") && has(col, "Accessories"));
    CHECK(fields_in_group(GameKind::FFX2, "Collections").empty() && fields_in_group(GameKind::FFX2, "Abilities").empty());
    CHECK(fields_in_group(GameKind::FFX2, "Collections/Dresspheres").size() == 19);
    CHECK(fields_in_group(GameKind::FFX2, "Collections/Garment grids").size() == 64);
    CHECK(fields_in_group(GameKind::FFX2, "Collections/Accessories").size() == 256);
    CHECK((field_groups(GameKind::FFX2, "Abilities") == std::vector<std::string>{"Yuna", "Rikku", "Paine"}));
    size_t n = 0;
    for (const char* ch : {"Yuna", "Rikku", "Paine"}) {
        std::string g = std::string("Abilities/") + ch;
        CHECK(fields_in_group(GameKind::FFX2, g).empty());
        for (auto& d : field_groups(GameKind::FFX2, g)) {
            CHECK(field_groups(GameKind::FFX2, g + "/" + d).empty());
            n += fields_in_group(GameKind::FFX2, g + "/" + d).size();
        }
    }
    CHECK(n == 710);
    auto yd = field_groups(GameKind::FFX2, "Abilities/Yuna");
    CHECK(yd.front() == "Gunner" && has(yd, "Trainer") && has(yd, "Floral Fallal") && has(yd, "Right Pistil"));
    auto rd = field_groups(GameKind::FFX2, "Abilities/Rikku");
    CHECK(!has(rd, "Trainer") && has(rd, "Machina Maw") && has(rd, "Crusher-L"));
    CHECK(has(field_groups(GameKind::FFX2, "Abilities/Paine"), "Sinistral Wing"));
    CHECK(fields_in_group(GameKind::FFX2, "Abilities/Yuna/Gunner").size() == 14);
}

// Every row reads, in range; known values of the chapter 1 fixture.
static void test_values(const std::string& dir) {
    auto d = load(dir + "/ffx2_main_001");
    for (auto* f : collect_fields()) {
        uint32_t v = 0xDEADBEEF;
        CHECK(get_field(*f, d, v));
        if (v < f->min || v > f->max) {
            std::printf("FAIL %s = %u out of [%u, %u]\n", f->id.c_str(), v, f->min, f->max);
            ++fails;
        }
        if (f->kind == FieldKind::Choice) CHECK(field_text(*f, v).rfind("Unknown", 0) != 0);
    }
    // dresspheres of the opening, nothing else
    for (const auto* f : fields_in_group(GameKind::FFX2, "Collections/Dresspheres")) {
        bool own = f->label == "Gunner" || f->label == "Warrior" || f->label == "Songstress" || f->label == "Thief";
        CHECK(get(f->id.c_str(), d) == (own ? 1u : 0u));
    }
    for (const auto* f : fields_in_group(GameKind::FFX2, "Collections/Garment grids"))
        CHECK(get(f->id.c_str(), d) == (f->label == "First Steps" ? 1u : 0u));
    CHECK(field_text(F("ffx2.accessories.1.type"), get("ffx2.accessories.1.type", d)) == "Silver Glasses");
    CHECK(field_text(F("ffx2.accessories.2.type"), get("ffx2.accessories.2.type", d)) == "Iron Bangle");
    CHECK(field_text(F("ffx2.accessories.3.type"), get("ffx2.accessories.3.type", d)) == "Silver Bracer");
    CHECK(get("ffx2.accessories.4.type", d) == 0x00FF && field_text(F("ffx2.accessories.4.type"), 0x00FF) == "- (empty)");
    CHECK(get("ffx2.accessories.1.quantity", d) == 1 && get("ffx2.accessories.3.quantity", d) == 1 &&
          get("ffx2.accessories.4.quantity", d) == 0);
    CHECK(get("ffx2.abilities.yuna.gunner.potshot", d) == 2 && get("ffx2.abilities.yuna.songstress.samba_of_silence", d) == 4);
    CHECK(get("ffx2.abilities.rikku.thief.pilfer_gil", d) == 30 && get("ffx2.abilities.rikku.thief.borrowed_time", d) == 9);
    CHECK(get("ffx2.abilities.paine.warrior.sentinel", d) == 20 && get("ffx2.abilities.paine.warrior.flametongue", d) == 18);
    CHECK(get("ffx2.abilities.rikku.psychic.telekinesis", d) == 0 && get("ffx2.abilities.paine.festivalist.popper", d) == 0);
}

// Round trips: only the field's bits change, the CRC can be fixed, exactly one change is listed; bounds.
static void test_writes(const std::string& dir) {
    auto d = load(dir + "/ffx2_main_001");
    for (auto* f : collect_fields()) {
        uint32_t old = 0;
        CHECK(get_field(*f, d, old));
        uint32_t want;
        if (f->kind == FieldKind::Choice) want = f->choices[0].value == old ? f->choices[1].value : f->choices[0].value;
        else want = old == f->max ? f->min : old + 1;
        auto e = d;
        uint32_t wrote = 0;
        CHECK(set_field(*f, e, want, &wrote) == SetResult::Ok && wrote == want);
        uint32_t back = 0;
        CHECK(get_field(*f, e, back) && back == want);
        for (size_t i = 0; i < d.size(); ++i) {
            if (i >= f->offset && i < f->offset + f->width) {
                uint32_t keep = f->mask ? ~f->mask & 0xFF : 0;
                CHECK((d[i] & keep) == (e[i] & keep));
            } else if (d[i] != e[i]) {
                std::printf("FAIL %s changed byte 0x%zx\n", f->id.c_str(), i);
                ++fails;
                break;
            }
        }
        auto ch = describe_field_changes(GameKind::FFX2, d, e);
        CHECK(ch.size() == 1 && ch[0].label == field_change_label(*f));
        CHECK(fix_crc(GameKind::FFX2, e) && inspect("ffx2_main_001", e).valid);
        CHECK(set_field(*f, e, old) == SetResult::Ok && fix_crc(GameKind::FFX2, e) && e == d);  // back to the original
    }
    // bounds
    auto e = d;
    uint32_t w = 0;
    const FieldDef& ap = F("ffx2.abilities.yuna.gunner.scatterburst");
    CHECK(ap.max == 120);
    CHECK(set_field(ap, e, 5000, &w) == SetResult::Clamped && w == 120 && get(ap.id.c_str(), e) == 120);
    CHECK(set_field(ap, e, -1, &w) == SetResult::Clamped && w == 0);
    const FieldDef& q = F("ffx2.accessories.5.quantity");
    CHECK(set_field(q, e, 100, &w) == SetResult::Clamped && w == 99);
    const FieldDef& dr = F("ffx2.dresspheres.psychic");
    CHECK(set_field(dr, e, 255, &w) == SetResult::Clamped && w == 99);
    const FieldDef& t = F("ffx2.accessories.5.type");
    auto before = e;
    CHECK(set_field(t, e, 0x0005, &w) == SetResult::Rejected && e == before);  // id without the 0x90 marker
    CHECK(set_field(t, e, 0x9080, &w) == SetResult::Rejected && e == before);  // past the table
    CHECK(set_field(t, e, 0x907F, &w) == SetResult::Ok && field_text(t, get(t.id.c_str(), e)) == "Invincible");
    CHECK(e[t.offset] == 0x7F && e[t.offset + 1] == 0x90);
    // garment grid toggles leave the neighbouring bits alone
    const FieldDef& g1 = F("ffx2.garment_grids.vanguard");
    CHECK(set_field(g1, e, 1) == SetResult::Ok && get("ffx2.garment_grids.first_steps", e) == 1 && e[g1.offset] == 0x03);
    CHECK(set_field(F("ffx2.garment_grids.first_steps"), e, 0) == SetResult::Ok && get("ffx2.garment_grids.vanguard", e) == 1);
    CHECK(set_field(g1, e, 7, &w) == SetResult::Clamped && w == 1);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s FIXTURE_DIR\n", argv[0]); return 2; }
    test_table();
    test_values(argv[1]);
    test_writes(argv[1]);
    if (fails) { std::printf("%d failure(s)\n", fails); return 1; }
    std::printf("ffx2 collect fields ok (%zu rows)\n", collect_fields().size());
    return 0;
}

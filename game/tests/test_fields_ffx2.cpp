// SPDX-License-Identifier: MIT
// FFX-2 General / Characters / Sidequests fields (game/src/fields_ffx2.cpp).
// Usage: test_fields_ffx2 FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <set>

#include "ffxsm/changes.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static bool mine(const FieldDef& f) {
    for (const char* p : {"ffx2.general.", "ffx2.characters.", "ffx2.sidequests."})
        if (f.id.rfind(p, 0) == 0) return true;
    return false;
}

static std::vector<const FieldDef*> core_fields() {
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
    auto mf = core_fields();
    CHECK(mf.size() == 5 + 3 * 16 + 22 + 20 + 9);  // General + play time, O'aka's debt; characters + dressphere, copy
    const Layout& l = layout_for(GameKind::FFX2);
    for (auto* f : mf) {
        CHECK(f->game == GameKind::FFX2 && !f->label.empty());
        CHECK(f->derived == (f->id.size() > 16 && f->id.compare(f->id.size() - 16, 16, ".dressphere_copy") == 0));
        CHECK(f->offset >= l.hash_begin && f->offset + f->width <= l.foot_crc);
        CHECK(f->offset + f->width <= l.gil || f->offset >= l.gil + 4);  // Gil stays with set_gil
        CHECK(f->width == 1 || f->width == 2 || f->width == 4);
        if (f->kind == FieldKind::Choice) CHECK(f->choices && f->choice_count > 0);
        if (f->mask) CHECK(f->kind == FieldKind::Toggle && f->width == 1);
        if (f->kind == FieldKind::Toggle) CHECK(f->mask && f->min == 0 && f->max == 1);
        CHECK(find_field(f->id) == f);
    }
    // ids unique and no byte overlap among all FFX-2 fields (also the other FFX-2 tables), except disjoint flags
    const auto& all = all_fields(GameKind::FFX2);
    std::set<std::string> ids;
    for (const auto& f : all) CHECK(ids.insert(f.id).second);
    for (auto* a : mf)
        for (const auto& b : all) {
            if (a == &b) continue;
            bool overlap = a->offset < b.offset + b.width && b.offset < a->offset + a->width;
            if (overlap) {
                std::printf("overlap %s / %s\n", a->id.c_str(), b.id.c_str());
                CHECK(a->mask && b.mask && !(a->mask & b.mask));
            }
        }
    // reference offsets (PC + 8)
    CHECK(F("ffx2.general.faction").offset == 0xC55 + 8 && F("ffx2.general.faction").kind == FieldKind::Choice);
    CHECK(F("ffx2.general.encounters").offset == 0x7824 + 8 && F("ffx2.general.encounters").width == 4);
    CHECK(F("ffx2.characters.yuna.experience").offset == 0x8204 + 8);
    CHECK(F("ffx2.characters.rikku.level").offset == 0x8204 + 8 + 0x80 + 0x21);
    CHECK(F("ffx2.characters.paine.luck").offset == 0x8204 + 8 + 2 * 0x80 + 0x20);
    CHECK(F("ffx2.characters.yuna.max_hp").max == 99999 && F("ffx2.characters.yuna.max_mp").max == 999);
    CHECK(F("ffx2.characters.yuna.level").min == 1 && F("ffx2.characters.yuna.level").max == 99);
    CHECK(F("ffx2.sidequests.calm_lands.hover_rides").offset == 0x4C1 + 8);
    CHECK(F("ffx2.sidequests.thunder_plains.tower_10_calibrated").offset == 0x30A + 8);
    CHECK(F("ffx2.sidequests.thunder_plains.tower_1_attempts").offset == 0x30B + 8);
    CHECK(F("ffx2.sidequests.assembly_parts.z_s").offset == 0xDC4 + 8 + 16 && F("ffx2.sidequests.assembly_parts.z_s").width == 2);
    CHECK(F("ffx2.sidequests.gagazet.kimahri_self_esteem").offset == 0xDBC + 8);
    // groups: a group holds fields or subgroups, never both
    auto top = field_groups(GameKind::FFX2, "");
    for (const char* g : {"General", "Characters", "Sidequests"}) CHECK(has(top, g));
    CHECK((field_groups(GameKind::FFX2, "Characters") == std::vector<std::string>{"Yuna", "Rikku", "Paine"}));
    CHECK(fields_in_group(GameKind::FFX2, "Characters").empty() && fields_in_group(GameKind::FFX2, "Sidequests").empty());
    CHECK(field_groups(GameKind::FFX2, "General").empty() && fields_in_group(GameKind::FFX2, "General").size() >= 3);
    for (const char* c : {"Yuna", "Rikku", "Paine"}) {
        std::string g = std::string("Characters/") + c;
        CHECK(field_groups(GameKind::FFX2, g).empty() && fields_in_group(GameKind::FFX2, g).size() == 16);
    }
    auto sq = field_groups(GameKind::FFX2, "Sidequests");
    CHECK(sq.size() == 7);
    for (auto& s : sq) CHECK(field_groups(GameKind::FFX2, "Sidequests/" + s).empty());
    CHECK(fields_in_group(GameKind::FFX2, "Sidequests/Thunder Plains").size() == 20);
    CHECK(find_field("ffx2.general.play_time") != nullptr && find_field("ffx2.general.gil") == nullptr);
}

// Every row reads, values are in range, choices are known; known fixture values.
static void test_values(const std::string& dir) {
    auto d = load(dir + "/ffx2_main_001");
    CHECK(inspect("ffx2_main_001", d).game == GameKind::FFX2);
    for (auto* f : core_fields()) {
        uint32_t v = 0xDEADBEEF;
        CHECK(get_field(*f, d, v));
        if (!(v >= f->min && v <= f->max)) std::printf("FAIL %s = %u out of range\n", f->id.c_str(), v), ++fails;
        if (f->kind == FieldKind::Choice) CHECK(field_text(*f, v).rfind("Unknown", 0) != 0);
    }
    // characters (confirmed on the fixture)
    CHECK(get("ffx2.characters.yuna.level", d) == 2 && get("ffx2.characters.yuna.experience", d) == 14);
    CHECK(get("ffx2.characters.yuna.hp", d) == 114 && get("ffx2.characters.yuna.max_hp", d) == 114);
    CHECK(get("ffx2.characters.yuna.mp", d) == 42 && get("ffx2.characters.yuna.max_mp", d) == 42);
    CHECK(get("ffx2.characters.yuna.strength", d) == 4 && get("ffx2.characters.yuna.accuracy", d) == 96 &&
          get("ffx2.characters.yuna.luck", d) == 8);
    for (const char* c : {"rikku", "paine"}) {
        std::string p = std::string("ffx2.characters.") + c + ".";
        CHECK(get((p + "level").c_str(), d) == 3 && get((p + "experience").c_str(), d) == 49);
        CHECK(get((p + "hp").c_str(), d) == 241 && get((p + "max_hp").c_str(), d) == 241);
        CHECK(get((p + "mp").c_str(), d) == 22 && get((p + "max_mp").c_str(), d) == 22);
        CHECK(get((p + "strength").c_str(), d) == 20 && get((p + "accuracy").c_str(), d) == 100);
    }
    // general
    CHECK(get("ffx2.general.encounters", d) == 12);
    CHECK(get("ffx2.general.faction", d) == 0 && field_text(F("ffx2.general.faction"), 0) == "None");
    CHECK(field_text(F("ffx2.general.faction"), 1) == "Youth League" && field_text(F("ffx2.general.faction"), 2) == "New Yevon");
    CHECK(get("ffx2.general.chapter", d) == 0);
    // sidequests: all still 0 this early
    for (auto* f : core_fields())
        if (f->id.rfind("ffx2.sidequests.", 0) == 0) {
            uint32_t v = 1;
            CHECK(get_field(*f, d, v) && v == 0);
        }
}

// Round trips: only the field's bits change, the CRC can be fixed, exactly one change is listed.
static void test_writes(const std::string& dir) {
    auto d = load(dir + "/ffx2_main_001");
    CHECK(inspect("ffx2_main_001", d).valid);
    for (auto* f : core_fields()) {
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
        CHECK(fix_crc(GameKind::FFX2, e));
        CHECK(inspect("ffx2_main_001", e).valid);
        // the maximum fits the bytes and reads back; above it clamps
        auto m = d;
        CHECK(set_field(*f, m, f->max) == SetResult::Ok && get_field(*f, m, back) && back == f->max);
        if (f->kind != FieldKind::Choice) {
            CHECK(set_field(*f, m, static_cast<int64_t>(f->max) + 1, &wrote) == SetResult::Clamped && wrote == f->max);
            CHECK(set_field(*f, m, -1, &wrote) == SetResult::Clamped && wrote == f->min);
        }
        CHECK(set_field(*f, e, old) == SetResult::Ok && fix_crc(GameKind::FFX2, e) && e == d);  // back to the original
    }
    // limits
    auto e = d;
    uint32_t w = 0;
    CHECK(set_field(F("ffx2.characters.yuna.level"), e, 0, &w) == SetResult::Clamped && w == 1);
    CHECK(set_field(F("ffx2.characters.yuna.level"), e, 120, &w) == SetResult::Clamped && w == 99);
    CHECK(set_field(F("ffx2.characters.yuna.max_hp"), e, 100000, &w) == SetResult::Clamped && w == 99999);
    CHECK(set_field(F("ffx2.characters.paine.strength"), e, 256, &w) == SetResult::Clamped && w == 255);
    const auto before = e;
    CHECK(set_field(F("ffx2.general.faction"), e, 3) == SetResult::Rejected && e == before);
    CHECK(set_field(F("ffx2.general.faction"), e, 2) == SetResult::Ok && get("ffx2.general.faction", e) == 2);
    // a tower flag keeps the other bits of its byte
    e = d;
    const FieldDef& t = F("ffx2.sidequests.thunder_plains.tower_3_calibrated");
    e[t.offset] = 0xF0;
    CHECK(set_field(t, e, 1) == SetResult::Ok && e[t.offset] == 0xF1);
    CHECK(set_field(t, e, 0) == SetResult::Ok && e[t.offset] == 0xF0);
    // neighbours: writing Yuna's luck leaves her level, Rikku's experience leaves Yuna's record
    e = d;
    CHECK(set_field(F("ffx2.characters.yuna.luck"), e, 255) == SetResult::Ok && get("ffx2.characters.yuna.level", e) == 2 &&
          get("ffx2.characters.yuna.evasion", e) == get("ffx2.characters.yuna.evasion", d));
    CHECK(set_field(F("ffx2.characters.rikku.experience"), e, 9999999) == SetResult::Ok &&
          get("ffx2.characters.yuna.experience", e) == 14 && get("ffx2.characters.rikku.level", e) == 3);
    // FFX-2 rows do not work on an FFX save
    auto x = load(dir + "/ffx_001"), x0 = x;
    uint32_t v;
    CHECK(!get_field(F("ffx2.general.encounters"), x, v) && set_field(F("ffx2.general.encounters"), x, 5) == SetResult::Rejected && x == x0);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s FIXTURE_DIR\n", argv[0]); return 2; }
    std::string dir = argv[1];
    test_table();
    test_values(dir);
    test_writes(dir);
    std::printf("%s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}

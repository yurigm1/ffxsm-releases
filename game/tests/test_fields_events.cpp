// SPDX-License-Identifier: MIT
// FFX Events fields (game/src/fields_ffx_events.cpp, generated rows). Usage: test_fields_events FIXTURE_DIR
#include <set>
#include <string>
#include <vector>

#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static const char* const kSaves[] = {"ffx_001", "ffx_002", "ffx_003", "ffx_004"};

static std::vector<const FieldDef*> events() {
    std::vector<const FieldDef*> out;
    for (const auto& f : all_fields(GameKind::FFX))
        if (f.id.compare(0, 11, "ffx.events.") == 0) out.push_back(&f);
    return out;
}

static bool in_table(const FieldDef& f, uint32_t v) {
    for (size_t i = 0; i < f.choice_count; ++i)
        if (f.choices[i].value == v) return true;
    return false;
}

// Rows, ids, groups, overlaps.
static void test_table() {
    auto ev = events();
    CHECK(ev.size() == 202);
    std::set<std::string> ids, groups;
    for (const auto& f : all_fields(GameKind::FFX)) CHECK(ids.insert(f.id).second);  // unique among ALL FFX fields
    for (const FieldDef* f : ev) {
        CHECK(f->group.compare(0, 7, "Events/") == 0 && !f->label.empty());
        CHECK(f->width == 1 || f->width == 2 || f->width == 4);
        if (f->kind == FieldKind::Toggle) CHECK(f->min == 0 && f->max == 1);
        if (f->mask) CHECK(f->kind == FieldKind::Toggle && f->width == 1 && (f->mask & (f->mask - 1)) == 0);
        if (f->kind == FieldKind::Choice) {
            CHECK(f->choices && f->choice_count > 1);
            for (size_t i = 0; i < f->choice_count; ++i) CHECK(f->choices[i].value >= f->min && f->choices[i].value <= f->max);
        }
        uint64_t bits_max = f->width == 4 ? 0xFFFFFFFFull : (1ull << (8 * f->width)) - 1;
        CHECK(f->max <= bits_max && f->min <= f->max);
        groups.insert(f->group);
    }
    // no Events byte shared with any other FFX field, except bit flags on different bits
    for (const FieldDef* a : ev)
        for (const auto& b : all_fields(GameKind::FFX)) {
            if (a == &b) continue;
            bool overlap = a->offset < b.offset + b.width && b.offset < a->offset + a->width;
            if (overlap && !(a->mask && b.mask && !(a->mask & b.mask))) {
                std::printf("  overlap %s / %s\n", a->id.c_str(), b.id.c_str());
                CHECK(false);
            }
        }
    // a group holds fields or subgroups, never both
    for (const auto& g : groups) {
        CHECK(field_groups(GameKind::FFX, g).empty());
        for (std::string p = g; p.find('/') != std::string::npos;) {
            p = p.substr(0, p.rfind('/'));
            CHECK(fields_in_group(GameKind::FFX, p).empty());
        }
    }
    CHECK((field_groups(GameKind::FFX, "Events") ==
           std::vector<std::string>{"Baaj Temple", "Belgemine", "Chocobo Training Course", "Jecht Spheres", "Luca Theater",
                                    "Monster Arena", "Optional Bosses", "Thunder Plains", "Village of the Cactuars",
                                    "Miscellaneous"}));
    CHECK((field_groups(GameKind::FFX, "Events/Monster Arena") == std::vector<std::string>{"General", "Captured Monsters"}));
    CHECK(field_groups(GameKind::FFX, "Events/Monster Arena/Captured Monsters").size() == 16);
    CHECK((field_groups(GameKind::FFX, "Events/Thunder Plains") == std::vector<std::string>{"Lightning Bolts", "Cactuar Stones"}));
    CHECK(field_groups(GameKind::FFX, "Events/Chocobo Training Course").size() == 4);
    CHECK(fields_in_group(GameKind::FFX, "Events/Optional Bosses").size() == 12);
    CHECK(fields_in_group(GameKind::FFX, "Events/Jecht Spheres").size() == 10);
    CHECK(fields_in_group(GameKind::FFX, "Events/Monster Arena/Captured Monsters/Inside Sin").size() == 9);

    // spot checks against the template (PC offset + 8)
    CHECK(F("ffx.events.miscellaneous.battles").offset == 0x3D54 + 8 && F("ffx.events.miscellaneous.battles").width == 4);
    CHECK(F("ffx.events.miscellaneous.battles").max == 268435455);
    CHECK(F("ffx.events.monster_arena.captured_monsters.besaid.dingo").offset == 0x424C + 0x08 + 8);
    CHECK(F("ffx.events.monster_arena.captured_monsters.besaid.dingo").max == 10);
    CHECK(F("ffx.events.monster_arena.captured_monsters.area_conquest.espada").offset == 0x424C + 0x8A + 8);
    CHECK(F("ffx.events.monster_arena.captured_monsters.area_conquest.espada").kind == FieldKind::Toggle);
    CHECK(F("ffx.events.monster_arena.captured_monsters.inside_sin.gemini_1").offset == 0x424C + 0x4D + 8);
    CHECK(F("ffx.events.monster_arena.captured_monsters.inside_sin.gemini_2").offset == 0x424C + 0x4E + 8);
    CHECK(F("ffx.events.jecht_spheres.mushroom_rock_precipice").offset == 0xCBD + 8);
    CHECK(F("ffx.events.jecht_spheres.jecht_s_sphere_count").derived);
    CHECK(F("ffx.events.optional_bosses.mushroom_rock_dark_magus_sisters_defeated").mask == 0x80);
    CHECK(F("ffx.events.chocobo_training_course.catcher_chocobo.status").mask == 1u << 5);
    CHECK(F("ffx.events.chocobo_training_course.catcher_chocobo.time_minutes").kind == FieldKind::Number);
    CHECK(F("ffx.events.thunder_plains.lightning_bolts.total_bolts_struck").max == 65535);
    CHECK(F("ffx.events.luca_theater.music_spheres").max == 71 && F("ffx.events.luca_theater.movie_spheres").max == 50);
    CHECK(F("ffx.events.belgemine.defeated_aeons").kind == FieldKind::Choice && F("ffx.events.belgemine.defeated_aeons").max == 8);
    CHECK(F("ffx.events.miscellaneous.rikku_outfit").label == "Rikku Outfit (Diving Suit)");
    CHECK(F("ffx.events.miscellaneous.gil_lent_to_o_aka").kind == FieldKind::Float);  // float32 (test_fields_composite)
}

// Every field readable on every fixture, in range, choices known; cross-field invariants.
static void test_fixtures(const std::string& dir) {
    for (const char* n : kSaves) {
        auto d = load(dir + "/" + n);
        CHECK(d.size() == layout_for(GameKind::FFX).file_size);
        for (const FieldDef* f : events()) {
            uint32_t v = 0;
            CHECK(get_field(*f, d, v));
            bool ok = v >= f->min && v <= f->max && (f->kind != FieldKind::Choice || in_table(*f, v));
            if (!ok) std::printf("  implausible %s %s = %u\n", n, f->id.c_str(), v);
            CHECK(ok);
        }
        // the hidden count equals the number of obtained spheres (what the template keeps in sync)
        uint32_t set = 0;
        for (const FieldDef* f : fields_in_group(GameKind::FFX, "Events/Jecht Spheres"))
            if (f->kind == FieldKind::Toggle) set += get(f->id.c_str(), d);
        CHECK(get("ffx.events.jecht_spheres.jecht_s_sphere_count", d) == set);
        // the arena: Nemesis needs every other monster at 10; it is never there while one is missing
        if (get("ffx.events.monster_arena.captured_monsters.original.nemesis", d))
            CHECK(get("ffx.events.monster_arena.captured_monsters.sunken_cave.tonberry", d) == 10);
        // the Village of the Cactuars progression value is one the template orders (0x13..0x18 are not used)
        uint32_t p = get("ffx.events.village_of_the_cactuars.progression", d);
        CHECK(p <= 0x12 || p == 0x19);
    }
}

// Known values of the owner's current save (ffx_003: game finished, most sidequests done).
static void test_known_values(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    CHECK(get("ffx.events.belgemine.defeated_aeons", d) == 8);
    CHECK(field_text(F("ffx.events.belgemine.defeated_aeons"), 8) == "Valefor to Magus Sisters");
    CHECK(get("ffx.events.belgemine.belgemine_status", d) == 1);
    CHECK(get("ffx.events.baaj_temple.chamber_of_the_fayth", d) == 1 && get("ffx.events.baaj_temple.zanarkand_temple", d) == 1);
    CHECK(get("ffx.events.jecht_spheres.jecht_s_sphere_count", d) == 9);
    CHECK(get("ffx.events.village_of_the_cactuars.progression", d) == 0x12);
    CHECK(field_text(F("ffx.events.village_of_the_cactuars.progression"), 0x12) == "Sandstorm gone");
    CHECK(get("ffx.events.village_of_the_cactuars.personalized_spheres", d) == 5);
    CHECK(get("ffx.events.miscellaneous.battles", d) == 2212 && get("ffx.events.miscellaneous.rikku_outfit", d) == 0);
    CHECK(get("ffx.events.thunder_plains.lightning_bolts.total_bolts_struck", d) == 74);
    CHECK(get("ffx.events.thunder_plains.lightning_bolts.total_dodged_bolts", d) == 4);
    CHECK(get("ffx.events.thunder_plains.cactuar_stones.ghost_cactuar_chest", d) == 1);
    CHECK(get("ffx.events.optional_bosses.kilika_woods_lord_ochu_defeated", d) == 1);
    CHECK(get("ffx.events.optional_bosses.omega_ruins_omega_weapon_defeated", d) == 1);
    CHECK(get("ffx.events.optional_bosses.ruins_geosgaeno_defeated", d) == 0);
    CHECK(get("ffx.events.optional_bosses.besaid_village_dark_valefor_defeated", d) == 1);
    CHECK(get("ffx.events.optional_bosses.dome_dark_bahamut_defeated", d) == 0);
    CHECK(get("ffx.events.monster_arena.general.original", d) == 1);
    CHECK(get("ffx.events.monster_arena.captured_monsters.besaid.dingo", d) == 10);
    CHECK(get("ffx.events.monster_arena.captured_monsters.sunken_cave.tonberry", d) == 6);
    CHECK(get("ffx.events.monster_arena.captured_monsters.inside_sin.barbatos", d) == 5);
    CHECK(get("ffx.events.monster_arena.captured_monsters.original.nemesis", d) == 0);
    CHECK(get("ffx.events.chocobo_training_course.wobbly_chocobo.status", d) == 1);
    CHECK(get("ffx.events.chocobo_training_course.wobbly_chocobo.time_seconds", d) == 12);
    CHECK(get("ffx.events.chocobo_training_course.wobbly_chocobo.time_tenths", d) == 1);
    // ffx_002 is an older save: fewer arena captures
    auto d2 = load(dir + "/ffx_002");
    CHECK(get("ffx.events.monster_arena.captured_monsters.inside_sin.exoray", d2) == 0);
    CHECK(get("ffx.events.miscellaneous.battles", d2) == 2013);
}

// Clamping, choices and neighbouring bits on a few fields.
static void test_set(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    auto e = d;
    uint32_t w = 0;
    CHECK(set_field(F("ffx.events.miscellaneous.battles"), e, 268435455, &w) == SetResult::Ok && w == 268435455);
    CHECK(set_field(F("ffx.events.miscellaneous.battles"), e, 268435456, &w) == SetResult::Clamped && w == 268435455);
    CHECK(get("ffx.events.miscellaneous.battles", e) == 268435455);
    CHECK(set_field(F("ffx.events.luca_theater.music_spheres"), e, 72, &w) == SetResult::Clamped && w == 71);
    CHECK(set_field(F("ffx.events.chocobo_training_course.dodger_chocobo.time_seconds"), e, 60, &w) == SetResult::Clamped && w == 59);
    CHECK(set_field(F("ffx.events.monster_arena.captured_monsters.sunken_cave.tonberry"), e, 10) == SetResult::Ok);
    CHECK(get("ffx.events.monster_arena.captured_monsters.sunken_cave.tonberry", e) == 10);
    CHECK(set_field(F("ffx.events.monster_arena.captured_monsters.sunken_cave.tonberry"), e, 11, &w) == SetResult::Clamped && w == 10);
    const FieldDef& nem = F("ffx.events.monster_arena.captured_monsters.original.nemesis");
    CHECK(set_field(nem, e, 1) == SetResult::Ok && e[nem.offset] == 1);  // a whole 0/1 byte
    CHECK(set_field(F("ffx.events.thunder_plains.lightning_bolts.total_dodged_bolts"), e, 200) == SetResult::Ok);
    CHECK(get("ffx.events.thunder_plains.lightning_bolts.total_dodged_bolts", e) == 200);

    auto before = e;
    const FieldDef& bel = F("ffx.events.belgemine.defeated_aeons");
    CHECK(set_field(bel, e, 9) == SetResult::Rejected && e == before);
    CHECK(set_field(bel, e, 3) == SetResult::Ok && get("ffx.events.belgemine.defeated_aeons", e) == 3);
    const FieldDef& vil = F("ffx.events.village_of_the_cactuars.progression");
    before = e;
    CHECK(set_field(vil, e, 0x13) == SetResult::Rejected && e == before);
    CHECK(set_field(vil, e, 0x19) == SetResult::Ok && field_text(vil, get("ffx.events.village_of_the_cactuars.progression", e)) == "Elio on airship deck");

    // one Jecht sphere off: the other bits of both bytes stay
    const FieldDef& gag = F("ffx.events.jecht_spheres.gagazet_mountain_trail");
    uint8_t b0 = e[gag.offset], b1 = e[gag.offset + 1];
    CHECK(set_field(gag, e, 0) == SetResult::Ok && e[gag.offset] == (b0 & ~0x40) && e[gag.offset + 1] == b1);
    CHECK(get("ffx.events.jecht_spheres.besaid_village", e) == 1 && get("ffx.events.jecht_spheres.mushroom_rock_precipice", e) == 1);
    // Rikku's outfit bit leaves the rest of its byte alone
    const FieldDef& rik = F("ffx.events.miscellaneous.rikku_outfit");
    uint8_t r = e[rik.offset];
    CHECK(set_field(rik, e, 1) == SetResult::Ok && e[rik.offset] == (r | 1));
    CHECK(field_text(rik, 1) == "On");
    CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_003", e).valid);
}

// Every Events field: write another value, read it back, nothing else changes, CRC fixable.
static void test_round_trip(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    const Layout& l = layout_for(GameKind::FFX);
    for (const FieldDef* f : events()) {
        uint32_t cur = 0, back = 0, want;
        CHECK(get_field(*f, d, cur));
        if (f->kind == FieldKind::Choice) want = f->choices[0].value == cur ? f->choices[1].value : f->choices[0].value;
        else want = cur == f->max ? f->min : f->max;
        auto e = d;
        uint32_t wrote = 0;
        CHECK(set_field(*f, e, want, &wrote) == SetResult::Ok && wrote == want);
        CHECK(get_field(*f, e, back) && back == want);
        for (size_t i = 0; i < d.size(); ++i) {
            bool in = i >= f->offset && i < f->offset + f->width;
            if (!in && d[i] != e[i]) { std::printf("  %s changed byte 0x%zx\n", f->id.c_str(), i); CHECK(false); break; }
            if (in && f->mask) CHECK(((d[i] ^ e[i]) & ~f->mask) == 0);
        }
        CHECK(describe_field_changes(GameKind::FFX, d, e).size() == 1);
        CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_003", e).valid);
        for (size_t i = 0; i < d.size(); ++i) {
            bool allowed = (i >= f->offset && i < f->offset + f->width) || i == l.hdr_crc || i == l.hdr_crc + 1 ||
                           i == l.foot_crc || i == l.foot_crc + 1;
            if (!allowed && d[i] != e[i]) { CHECK(false); break; }
        }
    }
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s FIXTURE_DIR\n", argv[0]); return 2; }
    std::string dir = argv[1];
    test_table();
    test_fixtures(dir);
    test_known_values(dir);
    test_set(dir);
    test_round_trip(dir);
    std::printf("%s (%zu events fields)\n", fails ? "FAILED" : "OK", events().size());
    return fails ? 1 : 0;
}

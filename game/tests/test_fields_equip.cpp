// SPDX-License-Identifier: MIT
// Equipment fields (game/src/fields_ffx_equip.cpp) and the read-only equipment helper (equipment.h).
// Usage: test_fields_equip FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <algorithm>
#include <set>

#include "ffx_test_util.h"
#include "ffxsm/changes.h"
#include "ffxsm/equipment.h"
#include "ffxsm/save.h"

using namespace ffxsm;

static std::vector<const FieldDef*> equip_fields() {
    std::vector<const FieldDef*> out;
    for (const auto& f : all_fields(GameKind::FFX))
        if (f.id.compare(0, 14, "ffx.equipment.") == 0) out.push_back(&f);
    return out;
}

static void test_table() {
    auto eq = equip_fields();
    CHECK(eq.size() == 200 * 8);
    std::set<std::string> ids;
    const Layout& l = layout_for(GameKind::FFX);
    for (const auto* f : eq) {
        CHECK(ids.insert(f->id).second);
        CHECK(f->group.compare(0, 15, "Equipment/Slot ") == 0 && !f->derived && f->mask == 0);
        CHECK(f->offset >= 0x44DC + 8 && f->offset + f->width <= 0x44DC + 8 + 200 * 0x16);  // inside the records
        CHECK(f->offset >= l.hash_begin && f->offset + f->width <= l.foot_crc);
        if (f->kind == FieldKind::Choice) CHECK(f->choices && f->choice_count > 1);
    }
    for (const auto& f : all_fields(GameKind::FFX))  // ids are unique in the whole table too
        if (f.id.compare(0, 14, "ffx.equipment.") != 0) CHECK(!ids.count(f.id));
    // no byte shared with any other row of the whole table
    const auto& all = all_fields(GameKind::FFX);
    for (const auto* a : eq)
        for (const auto& b : all) {
            if (a == &b) continue;
            CHECK(!(a->offset < b.offset + b.width && b.offset < a->offset + a->width));
        }
    // groups: Equipment/Slot 0..199, fields only, in record order
    auto top = field_groups(GameKind::FFX, "");
    CHECK(std::find(top.begin(), top.end(), "Equipment") != top.end());
    auto slots = field_groups(GameKind::FFX, "Equipment");
    CHECK(slots.size() == 200 && slots[0] == "Slot 0" && slots[199] == "Slot 199");
    CHECK(fields_in_group(GameKind::FFX, "Equipment").empty() && field_groups(GameKind::FFX, "Equipment/Slot 7").empty());
    auto s7 = fields_in_group(GameKind::FFX, "Equipment/Slot 7");
    CHECK(s7.size() == 8 && s7[0]->label == "Attack" && s7[4]->label == "Ability 1" && s7[7]->label == "Ability 4");
    // offsets against the template (PC 0x44DC + n * 0x16, + Switch prefix 8)
    CHECK(F("ffx.equipment.0.attack").offset == 0x44E5 + 8 && F("ffx.equipment.0.critical_hit").offset == 0x44E6 + 8);
    CHECK(F("ffx.equipment.0.slots").offset == 0x44E7 + 8 && F("ffx.equipment.0.appearance").offset == 0x44E8 + 8);
    CHECK(F("ffx.equipment.0.ability_1").offset == 0x44EA + 8 && F("ffx.equipment.0.ability_4").offset == 0x44F0 + 8);
    CHECK(F("ffx.equipment.199.ability_4").offset == 0x44F0 + 8 + 199 * 0x16 && F("ffx.equipment.199.ability_4").width == 2);
    CHECK(F("ffx.equipment.3.critical_hit").max == 100 && F("ffx.equipment.3.slots").max == 4);
    CHECK(find_field("ffx.equipment.200.attack") == nullptr);
}

// Every equipment field readable, in range and with a known name on every fixture.
static void test_plausible(const std::string& dir) {
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        int pieces = 0;
        for (const auto* f : equip_fields()) {
            uint32_t v;
            CHECK(get_field(*f, d, v));
            bool ok = v >= f->min && v <= f->max && (f->kind != FieldKind::Choice || field_text(*f, v).find("Unknown") == std::string::npos);
            if (!ok) std::printf("  implausible %s %s = %u\n", n, f->id.c_str(), v);
            CHECK(ok);
        }
        for (const auto& p : list_equipment(d)) {
            ++pieces;
            CHECK(p.present && p.type <= 1 && p.owner <= 17 && equipment_character_name(p.owner));
            CHECK(p.name.find("Equipment 0x") == std::string::npos);  // every piece has a template name
            if (p.name.find("Equipment 0x") != std::string::npos) std::printf("  unnamed %s slot %d %s\n", n, p.slot, p.name.c_str());
            CHECK(p.equipped_by == 0xFF || p.equipped_by == p.owner);
            if (p.equipped_by != 0xFF) CHECK(equipped_record(d, p.equipped_by, p.type == 1) == p.slot);
        }
        CHECK(pieces >= 80);
        for (int c = 0; c < 18; ++c)  // every character (party, Seymour, aeons) wears a piece of its own
            for (bool armor : {false, true}) {
                EquipmentPiece p;
                int r = equipped_record(d, c, armor);
                CHECK(read_equipment(d, r, p) && p.present && p.owner == c && p.type == (armor ? 1 : 0) && p.equipped_by == c);
            }
    }
}

static std::string worn(const std::vector<uint8_t>& d, int c, bool armor) {
    EquipmentPiece p;
    return read_equipment(d, equipped_record(d, c, armor), p) ? p.name : "?";
}

static std::string ability(const std::vector<uint8_t>& d, int slot, int k) {
    std::string id = "ffx.equipment." + std::to_string(slot) + ".ability_" + std::to_string(k);
    return field_text(F(id.c_str()), get(id.c_str(), d));
}

// The owner's finished game (ffx_003), checked against the in-game equipment screens.
static void test_known_values(const std::string& dir) {
    auto d3 = load(dir + "/ffx_003"), d2 = load(dir + "/ffx_002");
    CHECK(worn(d3, 0, false) == "Caladbolg" && worn(d3, 0, true) == "Assault Shield");
    CHECK(worn(d3, 1, false) == "Nirvana" && worn(d3, 1, true) == "Phoenix Ring");
    CHECK(worn(d3, 2, false) == "Masamune" && worn(d3, 2, true) == "Defending Bracer");
    CHECK(worn(d3, 3, false) == "Luin" && worn(d3, 3, true) == "Phantom Armlet");
    CHECK(worn(d3, 4, false) == "World Champion" && worn(d3, 4, true) == "Shutout");
    CHECK(worn(d3, 5, false) == "Space Soul" && worn(d3, 5, true) == "Peaceful Bangle");
    CHECK(worn(d3, 6, false) == "Godhand" && worn(d3, 6, true) == "Impervious");
    CHECK(worn(d3, 7, false) == "Seymour's Weapon" && worn(d3, 17, true) == "Mindy's Armor");
    // Caladbolg: record 1, Tidus' weapon, 4 slots
    EquipmentPiece p;
    CHECK(read_equipment(d3, 1, p) && p.present && p.name == "Caladbolg" && p.owner == 0 && p.type == 0 && p.equipped_by == 0);
    CHECK(p.index == 0x00000 && p.name_id == 0x5000);
    CHECK(get("ffx.equipment.1.slots", d3) == 4);
    CHECK(ability(d3, 1, 1) == "Break Damage Limit" && ability(d3, 1, 2) == "Triple Overdrive");
    CHECK(ability(d3, 1, 3) == "Evade & Counter" && ability(d3, 1, 4) == "Magic Counter");
    CHECK(field_text(F("ffx.equipment.1.appearance"), get("ffx.equipment.1.appearance", d3)) == "Caladbolg");
    // Shutout (record 60): Ribbon, an International-only ability
    CHECK(read_equipment(d3, 60, p) && p.name == "Shutout" && ability(d3, 60, 4) == "Ribbon");
    // Defending Bracer: 2 slots, the others hold 0x00FF ("-")
    CHECK(read_equipment(d3, 46, p) && p.name == "Defending Bracer" && get("ffx.equipment.46.slots", d3) == 2);
    CHECK(ability(d3, 46, 1) == "Stoneproof" && ability(d3, 46, 2) == "Poisonproof");
    CHECK(get("ffx.equipment.46.ability_3", d3) == 0xFF && ability(d3, 46, 4) == "-");
    // aeon weapons hold the unnamed ability 0x807B
    CHECK(read_equipment(d3, 12, p) && p.name == "Valefor's Weapon" && p.name_id == 0 && get("ffx.equipment.12.ability_1", d3) == 0x807B);
    CHECK(get("ffx.equipment.0.attack", d3) == 16 && get("ffx.equipment.7.critical_hit", d3) == 6);
    CHECK(field_text(F("ffx.equipment.0.critical_hit"), 6) == "6");
    // free records: status 0, no name, stale bytes; ffx_002 has never-used records of zeros (ability 0x0000)
    CHECK(read_equipment(d3, 199, p) && !p.present && p.name.empty() && p.index == 0xFFFFF);
    int zero = 0;
    for (int i = 0; i < kEquipmentRecords; ++i)
        if (read_equipment(d2, i, p) && !p.present && get(("ffx.equipment." + std::to_string(i) + ".ability_1").c_str(), d2) == 0) ++zero;
    CHECK(zero == 18);
    CHECK(field_text(F("ffx.equipment.0.ability_1"), 0) == "- (blank record)");
    // helper edge cases
    std::vector<uint8_t> small(100, 0);
    CHECK(!read_equipment(small, 0, p) && !read_equipment(d3, 200, p) && !read_equipment(d3, -1, p));
    CHECK(list_equipment(small).empty() && equipped_record(small, 0, false) == -1 && equipped_record(d3, 18, false) == -1);
    CHECK(equipment_name(0x06000) && std::string(equipment_name(0x06000)) == "Godhand" && !equipment_name(0xFFFFF));
    CHECK(std::string(equipment_character_name(0xFF)) == "-" && !equipment_character_name(18));
}

// Lulu's armor in the later edited save (Black Ribbon), when that save is around (not a fixture).
static void test_inbox() {
    auto d7 = load("/tmp/inb3/saves/ffx_007");
    if (d7.size() != layout_for(GameKind::FFX).file_size) return;
    CHECK(worn(d7, 5, true) == "Black Ribbon");
}

// Round trip: every equipment field, only its bytes change, CRC fixable, exactly one Change. Choices: Rejected outside.
static void test_round_trip(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    const Layout& l = layout_for(GameKind::FFX);
    for (const auto* f : equip_fields()) {
        uint32_t cur = 0, back = 0;
        CHECK(get_field(*f, d, cur));
        uint32_t want = f->kind == FieldKind::Choice ? f->choices[f->choices[1].value == cur ? 2 : 1].value
                                                     : (cur == f->max ? f->min : f->max);
        auto e = d;
        uint32_t wrote = 0;
        CHECK(set_field(*f, e, want, &wrote) == SetResult::Ok && wrote == want);
        CHECK(get_field(*f, e, back) && back == want);
        for (size_t i = 0; i < d.size(); ++i) {
            bool in = i >= f->offset && i < f->offset + f->width;
            if (!in && d[i] != e[i]) { CHECK(d[i] == e[i]); break; }
        }
        auto ch = describe_field_changes(GameKind::FFX, d, e);
        CHECK(ch.size() == 1 && ch[0].label == field_change_label(*f));
        CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_003", e).valid);
        for (size_t i = 0; i < d.size(); ++i) {
            bool allowed = (i >= f->offset && i < f->offset + f->width) || i == l.hdr_crc || i == l.hdr_crc + 1 ||
                           i == l.foot_crc || i == l.foot_crc + 1;
            if (!allowed && d[i] != e[i]) { CHECK(d[i] == e[i]); break; }
        }
        if (f->kind == FieldKind::Choice) {
            auto before = e;
            CHECK(set_field(*f, e, 0x1234) == SetResult::Rejected && e == before);
            CHECK(set_field(*f, e, f->width == 1 ? 0x03 : 0x8081) == SetResult::Rejected && e == before);  // gaps in the tables
        }
    }
    // an edit does not change which piece a record is
    auto e = d;
    CHECK(set_field(F("ffx.equipment.1.ability_4"), e, 0x8080) == SetResult::Ok);  // Ribbon on Caladbolg
    CHECK(set_field(F("ffx.equipment.1.critical_hit"), e, 101) == SetResult::Clamped && get("ffx.equipment.1.critical_hit", e) == 100);
    CHECK(set_field(F("ffx.equipment.1.slots"), e, 9) == SetResult::Clamped && get("ffx.equipment.1.slots", e) == 4);
    EquipmentPiece p;
    CHECK(read_equipment(e, 1, p) && p.name == "Caladbolg" && worn(e, 0, false) == "Caladbolg");
    auto ch = describe_changes(GameKind::FFX, d, e);
    CHECK(ch.size() == 2 && format_change(ch[0]) == "Critical Hit % (Equipment/Slot 1): 3 > 100");
    CHECK(ch.size() == 2 && format_change(ch[1]) == "Ability 4 (Equipment/Slot 1): Magic Counter > Ribbon");
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_fields_equip FIXTURE_DIR\n"); return 2; }
    std::string dir = argv[1];
    if (load(dir + "/ffx_003").size() != layout_for(GameKind::FFX).file_size) {
        std::printf("FAIL fixture %s/ffx_003 missing\n", dir.c_str());
        return 1;
    }
    test_table();
    test_plausible(dir);
    test_known_values(dir);
    test_inbox();
    test_round_trip(dir);
    std::printf(fails ? "fields_equip: %d FAILED\n" : "fields_equip: all tests passed\n", fails);
    return fails ? 1 : 0;
}

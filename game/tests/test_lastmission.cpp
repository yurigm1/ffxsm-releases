// SPDX-License-Identifier: MIT
// FFX-2 Last Mission (GameKind::FFX2LM): slot kind, Character rows, item table, dresspheres, changes, CRC. Fixtures:
// tests/fixtures/extra/ffx2_lastmission_001_switch (Switch, checked against the owner's screenshots) and
// ffx2_last_mission_001 (older PC file, an 8-byte prefix is prepended). Run from the repository root.
#include <cstring>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/fields.h"
#include "ffxsm/lastmission.h"
#include "ffsm/game.h"
#include "ffsm/modded.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffsm;
using namespace ffxsm;
using Bytes = std::vector<uint8_t>;

static Bytes load_pc(const std::string& path) {
    Bytes d(8, 0);
    const Bytes f = load(path);
    d.insert(d.end(), f.begin(), f.end());
    return d;
}
static uint32_t rd32(const Bytes& d, size_t o) { return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<uint32_t>(d[o + 3]) << 24); }
static bool has_change(const std::vector<Change>& ch, const std::string& line) {
    for (const auto& c : ch)
        if (format_change(c) == line) return true;
    std::printf("  missing change: %s\n  have:\n", line.c_str());
    for (const auto& c : ch) std::printf("    %s\n", format_change(c).c_str());
    return false;
}

static void test_slot_kind(const Bytes& sw) {
    CHECK(is_slot_name("ffx2_lastmission_001") && is_slot_name("ffx2_lastmission_999"));
    CHECK(!is_slot_name("ffx2_lastmission_01") && !is_slot_name("ffx2_lastmission_0011") && !is_slot_name("ffx2_lastmission_abc"));
    CHECK(is_save_file_name("ffx2_lastmission_002"));
    CHECK(is_slot_name("ffx_001") && is_slot_name("ffx2_main_001"));  // unchanged
    CHECK(std::string(game_name(GameKind::FFX2LM)) == "FFX-2 Last Mission");
    CHECK(std::string(slot_prefix(GameKind::FFX2LM)) == "ffx2_lastmission_" && slot_name_length(GameKind::FFX2LM) == 20);
    CHECK(slot_name_length(GameKind::FFX) == 7 && slot_name_length(GameKind::FFX2) == 13 && slot_name_length(GameKind::Unknown) == 0);
    CHECK(next_slot_filename(GameKind::FFX2LM, {"ffx2_main_004", "ffx2_lastmission_001"}) == "ffx2_lastmission_002");
    CHECK(next_slot_filename(GameKind::FFX2, {"ffx2_main_004", "ffx2_lastmission_007"}) == "ffx2_main_005");

    const ffxsm::SaveInfo si = inspect("ffx2_lastmission_001", sw);
    CHECK(si.game == GameKind::FFX2LM && si.valid && si.slot == 1);
    CHECK(si.computed == 0x7537 && si.gil == 263 && si.playtime_sec == 4058);
    CHECK(inspect("ffx2_lastmission_001", Bytes(100, 0)).game == GameKind::Unknown);
    // the normal FFX-2 item model never applies to it
    CHECK(list_items(GameKind::FFX2LM, sw).empty() && list_item_slots(GameKind::FFX2LM, sw).empty());
    CHECK(item_types(GameKind::FFX2LM).empty());
    // Gil: PC 0x14800; the FFX-2 header preview (PC 0x14 = 300 here) is not touched
    Bytes e = sw;
    CHECK(get_gil(GameKind::FFX2LM, e) == 263);
    CHECK(set_gil(GameKind::FFX2LM, e, 123456) && rd32(e, 0x14808) == 123456 && rd32(e, 0x1C) == 300);
    CHECK(has_change(describe_changes(GameKind::FFX2LM, sw, e), "Gil: 263 > 123.456"));
    CHECK(fix_crc(GameKind::FFX2LM, e) && inspect("ffx2_lastmission_001", e).valid && inspect("ffx2_lastmission_001", e).gil == 123456);
}

static void test_fields(const Bytes& sw, const Bytes& pc) {
    const auto& all = all_fields(GameKind::FFX2LM);
    CHECK(all.size() == 18);
    for (const auto& f : all) CHECK(f.id.compare(0, 7, "ffx2lm.") == 0 && f.game == GameKind::FFX2LM);
    for (const auto& f : all_fields(GameKind::FFX2)) CHECK(f.id.compare(0, 7, "ffx2lm.") != 0 && f.game == GameKind::FFX2);
    CHECK(find_field("ffx2lm.character.level") != nullptr);
    CHECK((field_groups(GameKind::FFX2LM, "") == std::vector<std::string>{"Character"}));

    CHECK(get("ffx2lm.character.level", sw) == 4 && get("ffx2lm.character.hp", sw) == 41 && get("ffx2lm.character.max_hp", sw) == 53);
    CHECK(get("ffx2lm.character.mp", sw) == 16 && get("ffx2lm.character.max_mp", sw) == 21 && get("ffx2lm.character.experience", sw) == 150);
    const char* stats[] = {"strength", "magic", "defense", "magic_defense", "accuracy", "evasion"};
    const uint32_t sw_stats[] = {7, 5, 7, 7, 10, 3}, pc_stats[] = {11, 11, 13, 12, 14, 4};
    for (int i = 0; i < 6; ++i) {
        const std::string id = std::string("ffx2lm.character.") + stats[i];
        CHECK(get(id.c_str(), sw) == sw_stats[i] && get((id + "_copy").c_str(), sw) == sw_stats[i]);
        CHECK(get(id.c_str(), pc) == pc_stats[i] && get((id + "_copy").c_str(), pc) == pc_stats[i]);
    }
    CHECK(get("ffx2lm.character.level", pc) == 22);

    // every row: in the CRC range, a round trip changes only its bytes, one change, CRC fixable
    const Layout& l = layout_for(GameKind::FFX2LM);
    for (const auto& f : all) {
        CHECK(f.offset >= l.hash_begin && f.offset + f.width <= l.hash_end);
        uint32_t v = 0;
        CHECK(get_field(f, sw, v) && v >= f.min && v <= f.max);
        if (f.derived) continue;
        Bytes e = sw;
        const uint32_t nv = v == f.max ? f.min : v + 1;
        CHECK(set_field(f, e, nv) == SetResult::Ok);
        size_t diff = 0;
        for (size_t i = 0; i < e.size(); ++i) diff += e[i] != sw[i];
        CHECK(diff >= 1 && diff <= f.width);
        apply_field_dependencies(GameKind::FFX2LM, e);
        const auto ch = describe_changes(GameKind::FFX2LM, sw, e);
        CHECK(ch.size() == 1);  // the stat copy follows silently
        CHECK(fix_crc(GameKind::FFX2LM, e) && inspect("ffx2_lastmission_001", e).valid);
    }
    // limits
    Bytes e = sw;
    uint32_t w = 0;
    CHECK(set_field(F("ffx2lm.character.level"), e, 150, &w) == SetResult::Clamped && w == 99);
    CHECK(set_field(F("ffx2lm.character.strength"), e, 999, &w) == SetResult::Clamped && w == 255);
    // mirror sync, and a consistent save is left untouched by the dependency pass
    Bytes c = sw;
    apply_field_dependencies(GameKind::FFX2LM, c);
    CHECK(c == sw);
    set_field(F("ffx2lm.character.evasion"), c, 77);
    CHECK(get("ffx2lm.character.evasion_copy", c) == 3);
    apply_field_dependencies(GameKind::FFX2LM, c);
    CHECK(get("ffx2lm.character.evasion_copy", c) == 77);
    const auto ch = describe_changes(GameKind::FFX2LM, sw, c);
    CHECK(ch.size() == 1 && has_change(ch, "Evasion (Character): 3 > 77"));
    // undo: back to the old value -> no change at all
    set_field(F("ffx2lm.character.evasion"), c, 3);
    apply_field_dependencies(GameKind::FFX2LM, c);
    CHECK(c == sw && describe_changes(GameKind::FFX2LM, sw, c).empty());
}

struct Want {
    int slot;
    const char* text;
};

static void test_table(const Bytes& sw, const Bytes& pc) {
    const LmTable t = lm_read(sw);
    CHECK(t.ok);
    if (!t.ok) std::printf("  %s\n", t.error.c_str());
    CHECK(t.entries.size() == 13);
    // the owner's in-game item list: Notebook (2), two empty slots, Basic Healing (3) x2, Songstress Lv.1, Viper Extract,
    // Premiere Ether, Warrior Lv.1, Gunner Lv.1, The Seeing Book (2), Yubimello, Dress Fusion Secrets (1), Weakening
    // Poison, Gunner Lv.1
    const Want want[] = {{0, "Notebook x2"},          {3, "Basic Healing x3"},       {4, "Basic Healing x3"},
                         {5, "Songstress Lv.1, equipped 2nd"}, {6, "Viper Extract"}, {7, "Premiere Ether"},
                         {8, "Warrior Lv.1, equipped 3rd"},    {9, "Gunner Lv.1, equipped 1st"}, {10, "The Seeing Book x2"},
                         {11, "Yubimello"},         {12, "Dress Fusion Secrets x1"}, {13, "Weakening Poison"},
                         {14, "Gunner Lv.1, in the bag"}};
    const auto slots = lm_slots(sw);
    CHECK(slots.size() == 20);
    size_t k = 0;
    for (const auto& s : slots) {
        if (s.empty) continue;
        CHECK(k < 13 && s.slot == want[k].slot && lm_entry_text(s.e) == want[k].text);
        if (k < 13 && lm_entry_text(s.e) != want[k].text) std::printf("  slot %d: %s\n", s.slot, lm_entry_text(s.e).c_str());
        ++k;
    }
    CHECK(k == 13 && lm_first_empty_slot(sw) == 1);
    // dressphere HP as on the status screen: Gunner 12/16, Songstress 18/26, Warrior 34/34; bag Gunner 16/16
    CHECK(t.at_slot(9)->hp == 12 && t.at_slot(9)->max_hp == 16 && t.at_slot(5)->hp == 18 && t.at_slot(5)->max_hp == 26);
    CHECK(t.at_slot(8)->hp == 34 && t.at_slot(14)->hp == 16);
    CHECK((t.at_slot(8)->main == std::array<uint16_t, 6>{1, 0, 2, 0, 0, 0}) && (t.at_slot(8)->sub == std::array<uint16_t, 6>{1, 0, 1, 0, 0, 0}));
    CHECK(t.equip_uid[0] == t.at_slot(9)->uid && t.equip_uid[1] == t.at_slot(5)->uid && t.equip_uid[2] == t.at_slot(8)->uid);
    CHECK(t.equip_uid[3] == kLmNotEquipped && t.equip_uid[4] == kLmNotEquipped);
    // sub = main / 2 rounded up on every dressphere of both samples
    for (const Bytes* d : {&sw, &pc})
        for (const auto& e : lm_read(*d).entries)
            if (e.kind() == LmKind::Dressphere)
                for (int i = 0; i < 6; ++i) CHECK(e.sub[i] == (e.main[i] + 1) / 2);
    // Overall status screen: Att 8, Mag 5, Def 10, MDef 8, Acc 12, Eva 4
    CHECK((lm_overall_stats(sw) == std::array<uint32_t, 6>{8, 5, 10, 8, 12, 4}));

    // the PC sample: 19 valid entries (a 20th, stale one past the count is ignored), one equipped Dark Knight
    const LmTable p = lm_read(pc);
    CHECK(p.ok && p.entries.size() == 19);
    CHECK(p.at_slot(18) && p.at_slot(18)->type == 0x5006 && p.at_slot(18)->equipped() && !p.at_slot(19));
    CHECK(lm_type_name(0x202A) == "Quake Records" && lm_type_desc(0x202A) == "Damage to all enemies in the room." && lm_type_desc(0x5001).find("Staccato") != std::string::npos && lm_item_single_use(0x2013) && !lm_item_single_use(0x2014) && lm_type_name(0x2400) == "Item 0x2400" && lm_type_name(0x5006) == "Dark Knight" && lm_type_name(0x2031) == "Basic Healing");

    // a broken table is refused, nothing is written
    Bytes bad = sw;
    bad[0x14820 + 8] = 14;
    CHECK(!lm_read(bad).ok && lm_add_item(bad, 1, 0x2001, 1) == LmResult::BadSave && lm_slots(bad).empty());
}

static void test_edits(const Bytes& sw) {
    // add an item into empty slot 2 (index 1): uid = highest + 1, slot list, count, entries stay in slot order
    Bytes e = sw;
    CHECK(lm_add_item(e, 1, 0x2031, 5) == LmResult::Ok);
    LmTable t = lm_read(e);
    CHECK(t.ok && t.entries.size() == 14 && t.entries[1].slot == 1 && t.entries[1].uid == 0x13 && t.entries[1].qty == 5);
    CHECK(t.entries[1].pointer == 0x4B21D438u + 0x48 && t.entries[2].type == 0x2031 && t.slot_uid[1] == 0x13);
    CHECK(rd32(e, 0x14820 + 8) == 14);
    auto ch = describe_changes(GameKind::FFX2LM, sw, e);
    CHECK(ch.size() == 1 && has_change(ch, "Item slot 2: Empty > Basic Healing x5"));
    CHECK(fix_crc(GameKind::FFX2LM, e) && inspect("ffx2_lastmission_001", e).valid);
    CHECK(lm_add_item(e, 1, 0x2002, 1) == LmResult::SlotTaken);
    CHECK(lm_add_item(e, 2, 0x5001, 1) == LmResult::WrongKind && lm_add_item(e, 2, 0x2400, 1) == LmResult::UnknownType && lm_add_item(e, 2, 0x202A, 1) == LmResult::Ok);
    CHECK(lm_add_item(e, 40, 0x2001, 1) == LmResult::BadSlot && lm_add_item(e, 20, 0x2001, 1) == LmResult::BadSlot);
    // quantity and type
    CHECK(lm_set_qty(e, 1, 500) == LmResult::Ok && lm_read(e).at_slot(1)->qty == kLmQtyMax);
    CHECK(lm_set_qty(e, 1, 0) == LmResult::Ok && lm_read(e).at_slot(1)->qty == 1);
    CHECK(lm_adjust_qty(e, 1, 10) && lm_read(e).at_slot(1)->qty == 11);
    CHECK(lm_adjust_qty(e, 1, -20) && lm_read(e).at_slot(1)->qty == 1 && !lm_adjust_qty(e, 1, -1));
    CHECK(lm_set_qty(e, 9, 3) == LmResult::WrongKind);  // a dressphere
    // single-use items (potions): always 1, quantity not adjustable
    CHECK(lm_add_item(e, 16, 0x2001, 7) == LmResult::Ok && lm_read(e).at_slot(16)->qty == 1);
    CHECK(lm_set_qty(e, 16, 9) == LmResult::Ok && lm_read(e).at_slot(16)->qty == 1 && !lm_adjust_qty(e, 16, 5));
    CHECK(lm_set_item_type(e, 3, 0x2004) == LmResult::Ok && lm_read(e).at_slot(3)->type == 0x2004 && lm_read(e).at_slot(3)->qty == 1);  // a potion: no quantity, 1
    CHECK(lm_set_item_type(e, 3, 0x5001) == LmResult::WrongKind && lm_set_item_type(e, 9, 0x2001) == LmResult::WrongKind);
    ch = describe_changes(GameKind::FFX2LM, sw, e);
    CHECK(has_change(ch, "Item slot 4: Basic Healing x3 > Elixir"));
    // remove: back to the original bytes (undo)
    Bytes u = sw;
    CHECK(lm_add_item(u, 1, 0x2001, 1) == LmResult::Ok && lm_remove(u, 1) == LmResult::Ok && u == sw);
    CHECK(lm_remove(u, 9) == LmResult::Equipped && [&] { Bytes w = u; return lm_remove(w, 9, true) == LmResult::Ok && lm_read(w).ok && lm_read(w).equip_uid[0] == kLmNotEquipped; }() && lm_remove(u, 1) == LmResult::SlotEmpty);
    CHECK(lm_remove(u, 14) == LmResult::Ok && lm_read(u).ok && lm_read(u).entries.size() == 12);
    CHECK(has_change(describe_changes(GameKind::FFX2LM, sw, u), "Item slot 15: Gunner Lv.1, in the bag > Empty"));
    Bytes r = sw;
    CHECK(lm_remove(r, 0) == LmResult::Ok && lm_read(r).ok && lm_read(r).entries[0].type == 0x2031);

    // dresspheres: defaults from the save, from the sample's level-1 values, or a marked guess
    LmSphereStats g = lm_sphere_defaults(sw, 0x5001);
    CHECK(g.from_save && g.known && g.level == 1 && g.max_hp == 16 && (g.main == std::array<uint16_t, 6>{0, 0, 1, 0, 2, 0}));
    LmSphereStats ps = lm_sphere_defaults(sw, 0x500F);
    CHECK(!ps.known && ps.level == 1 && ps.max_hp == 20 && (ps.main == std::array<uint16_t, 6>{}));
    Bytes s = sw;
    CHECK(lm_add_dressphere(s, 15, 0x500F, ps) == LmResult::Ok);
    t = lm_read(s);
    CHECK(t.ok && t.entries.size() == 14 && t.entries[13].slot == 15 && t.entries[13].qty == kLmNotEquipped);
    CHECK(t.entries[13].level == 1 && t.entries[13].hp == 20 && t.entries[13].max_hp == 20);
    CHECK(has_change(describe_changes(GameKind::FFX2LM, sw, s), "Item slot 16: Empty > Psychic Lv.1, in the bag"));
    CHECK(lm_add_dressphere(s, 16, 0x2001, ps) == LmResult::WrongKind);
    // edit values of a dressphere
    CHECK(lm_set_sphere(s, 9, LmSphereValue::Level, 0, 150) == LmResult::Ok && lm_read(s).at_slot(9)->level == 99);
    CHECK(lm_set_sphere(s, 9, LmSphereValue::MaxHp, 0, 10) == LmResult::Ok && lm_read(s).at_slot(9)->hp == 10);
    CHECK(lm_set_sphere(s, 9, LmSphereValue::Hp, 0, 50) == LmResult::Ok && lm_read(s).at_slot(9)->hp == 10);
    CHECK(lm_set_sphere(s, 9, LmSphereValue::Main, 0, 9, true) == LmResult::Ok && lm_read(s).at_slot(9)->main[0] == 9 &&
          lm_read(s).at_slot(9)->sub[0] == 5);
    CHECK(lm_set_sphere(s, 9, LmSphereValue::Sub, 5, 300) == LmResult::Ok && lm_read(s).at_slot(9)->sub[5] == 255);
    CHECK(lm_set_sphere(s, 3, LmSphereValue::Level, 0, 5) == LmResult::WrongKind);
    ch = describe_changes(GameKind::FFX2LM, sw, s);
    CHECK(has_change(ch, "Level (Gunner, item slot 10): 1 > 99"));
    CHECK(has_change(ch, "Main bonus Strength (Gunner, item slot 10): 0 > 9"));
    CHECK(has_change(ch, "Sub bonus Evasion (Gunner, item slot 10): 0 > 255"));
    // the equipped main Gunner now adds 9 Strength
    CHECK(lm_overall_stats(s)[0] == 7 + 9 + 1);
    CHECK(fix_crc(GameKind::FFX2LM, s) && inspect("ffx2_lastmission_001", s).valid);
    // removing the new one, and undoing the level, gives a list without those rows
    CHECK(lm_remove(s, 15) == LmResult::Ok);
    CHECK(lm_set_sphere(s, 9, LmSphereValue::Level, 0, 1) == LmResult::Ok);
    for (const auto& c : describe_changes(GameKind::FFX2LM, sw, s)) CHECK(c.label.find("Psychic") == std::string::npos && c.label.compare(0, 5, "Level") != 0);
    // pending summary counts the item rows as items
    Bytes q = sw;
    lm_add_item(q, 1, 0x2001, 1);
    CHECK(std::string("Item slot 2") == describe_changes(GameKind::FFX2LM, sw, q)[0].label);
}

static void test_bulk_and_capacity(const Bytes& sw) {
    ItemBulkCounts c = lm_item_counts(sw);
    CHECK(c.owned == 9 && c.empty == 7 && c.below_max == 5 /* 4 potions have no quantity */);
    CHECK(c.missing == lm_types(LmKind::Item).size() - 8 && c.addable == 7);  // 8 different item types held
    Bytes e = sw;
    CHECK(lm_set_all_qty(e, kLmQtyMax) == 5 && lm_item_counts(e).below_max == 0);
    CHECK(lm_add_missing_items(e, kLmQtyMax) == 7);
    LmTable t = lm_read(e);
    CHECK(t.ok && t.entries.size() == 20 && lm_first_empty_slot(e) == -1);
    CHECK(lm_add_item(e, 1, 0x2001, 1) == LmResult::SlotTaken);
    uint32_t prev = 0;
    for (const auto& x : t.entries) { CHECK(x.slot >= 0 && static_cast<uint32_t>(x.slot) >= prev); prev = static_cast<uint32_t>(x.slot); }
    auto ch = describe_changes(GameKind::FFX2LM, sw, e);
    CHECK(has_change(ch, "Item slot 2: Empty > Ether") && has_change(ch, "Item slot 20: Empty > Dark Oil") && has_change(ch, "Item (Notebook, slot 1): 2 > 99"));
    CHECK(fix_crc(GameKind::FFX2LM, e) && inspect("ffx2_lastmission_001", e).valid);
    // the table ends at PC 0x154DC: nothing after it is touched
    for (size_t i = 0x154DC + 8; i < sw.size(); ++i)
        if (i < 0x16270 || i >= 0x16274) CHECK(e[i] == sw[i]);
    CHECK(lm_clear_all_items(e) == 16);
    t = lm_read(e);
    CHECK(t.ok && t.entries.size() == 4);  // the four dresspheres stay
    for (const auto& x : t.entries) CHECK(x.kind() == LmKind::Dressphere);
    // accessory (untested): created not equipped
    Bytes a = sw;
    CHECK(lm_add_item(a, 1, 0x6001, 1) == LmResult::Ok && lm_read(a).at_slot(1)->qty == kLmNotEquipped);
    CHECK(lm_entry_text(*lm_read(a).at_slot(1)) == "Bandage (accessory)");
}

// Saves list order and the safe-mode zip: the new slot is ffx2_lastmission_002 with a valid checksum.
static void test_entries_and_zip(const Bytes& sw) {
    const Bytes other(10, 1);
    const auto entries = make_entries({{"ffx2_lastmission_001", sw}, {"zzz", other}, {"ffx2_main_001", Bytes(91816, 0)}});
    CHECK(entries.size() == 3 && entries[0].name == "ffx2_main_001" && entries[1].name == "ffx2_lastmission_001" && entries[2].name == "zzz");
    CHECK(entries[1].info.group == 2 && entries[1].info.section == "Final Fantasy X-2: Last Mission");
    // the series comes from the source slot's file name (template 1.3.0): Last Mission and FFX-2 slots have the same bytes layout
    { ffsm::game::Doc d; std::string err; CHECK(ffsm::game::doc_open(entries[1].name, entries[1].data, d, err) && d.game == GameKind::FFX2LM);
      CHECK(ffsm::game::doc_open("ffx2_main_001", entries[1].data, d, err) && d.game == GameKind::FFX2); }
    Bytes e = sw;
    lm_add_item(e, 1, 0x2001, 3);
    const ModdedResult r = build_modded_zip(entries, entries[1], e, 0, 0);
    CHECK(r.ok && r.slot == "ffx2_lastmission_002");
    // nothing was inspected or opened before: the source name alone decides (no remembered state)
    CHECK(ffsm::game::next_slot_filename({"ffx2_main_004", "ffx2_lastmission_001"}, "ffx2_lastmission_001") == "ffx2_lastmission_002");
    CHECK(ffsm::game::next_slot_filename({"ffx2_main_004", "ffx2_lastmission_001"}, "ffx2_main_004") == "ffx2_main_005");
}

int main() {
    const Bytes sw = load("tests/fixtures/extra/ffx2_lastmission_001_switch");
    const Bytes pc = load_pc("tests/fixtures/extra/ffx2_last_mission_001");
    CHECK(sw.size() == 91816 && pc.size() == 91816);
    if (sw.size() != 91816 || pc.size() != 91816) return 1;
    test_slot_kind(sw);
    test_fields(sw, pc);
    test_table(sw, pc);
    test_edits(sw);
    test_bulk_and_capacity(sw);
    test_entries_and_zip(sw);
    std::printf("%s (%d failures)\n", fails ? "FAILED" : "test_lastmission OK", fails);
    return fails ? 1 : 0;
}

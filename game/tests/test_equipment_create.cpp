// SPDX-License-Identifier: MIT
// Creating an FFX equipment piece in a free record (create_equipment, equipment.h; GitHub issue #1).
// Usage: test_equipment_create FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <cstring>

#include "ffx_test_util.h"
#include "ffxsm/changes.h"
#include "ffxsm/equipment.h"
#include "ffxsm/save.h"

using namespace ffxsm;
using R = CreateEquipmentResult;

static constexpr size_t kBase = 0x44DC + 8, kLen = 0x16;
static std::vector<uint8_t> rec(const std::vector<uint8_t>& d, int slot) {
    return std::vector<uint8_t>(d.begin() + kBase + slot * kLen, d.begin() + kBase + (slot + 1) * kLen);
}
// every byte outside the record (and the two CRCs when `crc`) is unchanged
static bool only_record_changed(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int slot, bool crc) {
    const Layout& l = layout_for(GameKind::FFX);
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        bool in = i >= kBase + slot * kLen && i < kBase + (slot + 1) * kLen;
        bool c = crc && (i == l.hdr_crc || i == l.hdr_crc + 1 || i == l.foot_crc || i == l.foot_crc + 1);
        if (!in && !c && a[i] != b[i]) return false;
    }
    return true;
}

static void test_tables() {
    // party characters: weapons 0x00..0x46 minus 0x01 (Brotherhood / starting weapon), armors 0x4a..0x9e
    auto w = equipment_name_choices(0, 0), a = equipment_name_choices(0, 1);
    CHECK(!w.empty() && w[0].value == 0x00 && w[0].name == "Caladbolg");
    bool has01 = false, has3c = false;
    for (const auto& c : w) { has01 = has01 || c.value == 0x01; has3c = has3c || (c.value == 0x3c && c.name == "Variable Steel"); }
    CHECK(!has01 && has3c);
    int buckler = 0;
    for (const auto& c : a) {
        CHECK(c.value >= 0x4a && c.value <= 0x9e);
        if (c.name == "Buckler (0x6e)" || c.name == "Buckler (0x9d)") ++buckler;
        CHECK(c.name != "Buckler");
    }
    CHECK(buckler == 2 && a.size() == 85);
    for (uint8_t o = 0; o < 7; ++o)
        for (uint8_t t = 0; t < 2; ++t) {
            CHECK(!equipment_name_choices(o, t).empty());
            auto apps = equipment_appearance_choices(o, t);
            CHECK(apps.size() >= 4);
        }
    CHECK(equipment_name_choices(7, 0).empty() && equipment_name_choices(8, 1).empty() && equipment_name_choices(0, 2).empty());
    CHECK(equipment_appearance_choices(7, 0).empty() && equipment_appearance_choices(12, 0).empty());
    auto tw = equipment_appearance_choices(0, 0);
    CHECK(tw.front().value == 0x01 && tw.front().name == "Sword 1");
    auto ra = equipment_appearance_choices(6, 1);
    CHECK(ra.front().name == "Targe 1" && ra.back().name == "Targe 4");
    // defaults: celestial weapons get their own model, others the group's first
    CHECK(default_equipment_appearance(0, 0, 0x00) == 0x07);  // Caladbolg
    CHECK(default_equipment_appearance(4, 0, 0x00) == 0x2e);  // World Champion
    CHECK(default_equipment_appearance(0, 0, 0x3c) == 0x01 && default_equipment_appearance(1, 1, 0x50) == 0x47);
    CHECK(default_equipment_appearance(9, 0, 0x00) == 0);
}

// Every party piece of every fixture has the layout create_equipment writes (except slots/appearance/abilities,
// critical hit 3 or 6, and Brotherhood's +0x03 = 0x08), and the pieces are packed from record 0.
static void test_fixture_layout(const std::string& dir) {
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        int first = first_free_equipment_slot(d);
        CHECK(first > 0);
        EquipmentPiece p;
        for (int i = 0; i < kEquipmentRecords; ++i) {
            CHECK(read_equipment(d, i, p) && p.present == (i < first));  // packed
            if (!p.present || p.owner > 6) continue;
            auto r = rec(d, i);
            bool cel = p.type == 0 && r[0] == 0, bro = p.type == 0 && r[0] == 1;
            CHECK(r[1] == 0x50 && r[2] == 1 && r[7] == 0 && r[9] == 0x10 && r[13] == 0x40);
            CHECK(r[3] == (cel ? 0x04 : bro ? 0x08 : 0x00));
            CHECK(cel ? (r[8] >= 0x11 && r[8] <= 0x13) : r[8] == 0x01);
            CHECK(r[10] == 3 || r[10] == 6);
            CHECK(r[11] >= 1 && r[11] <= 4);
            bool app = false;
            for (const auto& c : equipment_appearance_choices(p.owner, p.type)) app = app || c.value == r[12];
            CHECK(app);
            for (int k = r[11]; k < 4; ++k) CHECK(r[14 + 2 * k] == 0xFF && r[15 + 2 * k] == 0);
        }
    }
}

static void test_create(const std::string& dir) {
    auto d1 = load(dir + "/ffx_001");
    const int slot = first_free_equipment_slot(d1);
    CHECK(slot == 83);
    // Variable Steel, 4 empty slots, Sword 5: byte for byte the existing record 4 of the same save
    NewEquipment s;
    s.owner = 0; s.type = 0; s.name = 0x3c; s.appearance = 0x06; s.slots = 4;
    auto e = d1;
    CHECK(create_equipment(e, slot, s) == R::Ok);
    CHECK(rec(e, slot) == rec(d1, 4));
    CHECK(only_record_changed(d1, e, slot, false));
    EquipmentPiece p;
    CHECK(read_equipment(e, slot, p) && p.present && p.name == "Variable Steel" && p.owner == 0 && p.type == 0);
    CHECK(p.equipped_by == 0xFF && p.index == 0x0003c && p.name_id == 0x503c);
    CHECK(get(("ffx.equipment." + std::to_string(slot) + ".slots").c_str(), e) == 4);
    CHECK(get(("ffx.equipment." + std::to_string(slot) + ".ability_1").c_str(), e) == 0xFF);
    CHECK(first_free_equipment_slot(e) == slot + 1);
    // the change list names it; the field rows of that record follow
    auto ch = describe_changes(GameKind::FFX, d1, e);
    CHECK(!ch.empty() && format_change(ch[0]) == "Equipment slot 83: Empty > Variable Steel (Tidus, weapon)");
    // CRC fixable, nothing else touched
    CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_001", e).valid);
    CHECK(only_record_changed(d1, e, slot, true));
    // undo: back to the stale free record exactly as loaded
    auto u = e;
    CHECK(revert_created_equipment(u, d1, slot));
    CHECK(rec(u, slot) == rec(d1, slot) && only_record_changed(d1, u, slot, true));
    CHECK(describe_changes(GameKind::FFX, d1, u).empty());
    CHECK(!revert_created_equipment(u, d1, slot));  // free now
    CHECK(!revert_created_equipment(u, d1, 4));     // existed in the loaded save

    // an armor: Rikku, 4 slots, Targe 2: record 77 of the save up to the abilities (that one has 3)
    auto e2 = d1;
    NewEquipment a;
    a.owner = 6; a.type = 1; a.name = 0x5b; a.appearance = 0x60; a.slots = 4;
    CHECK(create_equipment(e2, slot, a) == R::Ok);
    auto r = rec(e2, slot), ref = rec(d1, 77);  // 5b 50 01 00 06 01 ff 00 01 10 03 04 60 40 + 3 abilities
    CHECK(std::memcmp(r.data(), ref.data(), 14) == 0);
    CHECK(r[14] == 0xFF && r[16] == 0xFF && r[18] == 0xFF && r[20] == 0xFF);
    // two in a row; only the last can be undone (keeps them packed)
    NewEquipment b = s;
    b.name = 0x46;  // Longsword
    CHECK(create_equipment(e2, slot + 1, b) == R::Ok);
    CHECK(!revert_created_equipment(e2, d1, slot));
    CHECK(revert_created_equipment(e2, d1, slot + 1) && revert_created_equipment(e2, d1, slot));
    CHECK(e2 == d1);

    // celestial weapon: refused while the owner has one; template bytes when not
    auto e3 = d1;
    NewEquipment c;
    c.owner = 2; c.type = 0; c.name = 0x00; c.appearance = 0x19;
    CHECK(create_equipment(e3, slot, c) == R::Duplicate && e3 == d1);
    // a copy where Auron's Masamune (record 40) is renamed to a plain katana (name 0x0f): he has no celestial then
    auto masamune = rec(d1, 40);
    std::vector<uint8_t> moved = d1;
    moved[kBase + 40 * kLen] = 0x0f;
    CHECK(create_equipment(moved, slot, c) == R::Ok);
    auto made = rec(moved, slot);
    // equals the original Masamune record apart from equipped by (nobody), slots/appearance/abilities
    CHECK(made[0] == 0 && made[1] == 0x50 && made[3] == 0x04 && made[8] == 0x13 && made[6] == 0xFF);
    CHECK(std::memcmp(made.data(), masamune.data(), 6) == 0 && made[8] == masamune[8] && made[13] == masamune[13]);
}

static void test_refusals(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    const int slot = first_free_equipment_slot(d);
    NewEquipment s;
    s.owner = 1; s.type = 0; s.name = 0x46; s.appearance = 0x0b;
    auto e = d;
    CHECK(create_equipment(e, slot + 1, s) == R::NotFirstFree);
    CHECK(create_equipment(e, 0, s) == R::SlotInUse);
    CHECK(create_equipment(e, -1, s) == R::BadSlot && create_equipment(e, 200, s) == R::BadSlot);
    NewEquipment x = s; x.owner = 7; CHECK(create_equipment(e, slot, x) == R::BadOwner);
    x = s; x.owner = 9; CHECK(create_equipment(e, slot, x) == R::BadOwner);
    x = s; x.type = 2; CHECK(create_equipment(e, slot, x) == R::BadType);
    x = s; x.name = 0x01; CHECK(create_equipment(e, slot, x) == R::UnknownName);  // starting weapon / Brotherhood
    x = s; x.name = 0x50; CHECK(create_equipment(e, slot, x) == R::UnknownName);  // an armor name on a weapon
    x = s; x.owner = 0; x.name = 0x0e; x.appearance = 0x01; CHECK(create_equipment(e, slot, x) == R::UnknownName);  // gap
    x = s; x.appearance = 0x01; CHECK(create_equipment(e, slot, x) == R::BadAppearance);  // Tidus' sword for Yuna
    x = s; x.appearance = 0x00; CHECK(create_equipment(e, slot, x) == R::BadAppearance);
    x = s; x.slots = 0; CHECK(create_equipment(e, slot, x) == R::BadSlots);
    x = s; x.slots = 5; CHECK(create_equipment(e, slot, x) == R::BadSlots);
    CHECK(e == d);  // nothing written by a refusal
    std::vector<uint8_t> small(100, 0);
    CHECK(create_equipment(small, 0, s) == R::NotFfx && first_free_equipment_slot(small) == -1);
    // fill every record: then NoFreeSlot
    auto full = d;
    for (int i = slot; i < kEquipmentRecords; ++i) CHECK(create_equipment(full, i, s) == R::Ok);
    CHECK(first_free_equipment_slot(full) == -1 && create_equipment(full, 199, s) == R::NoFreeSlot);
    CHECK(list_equipment(full).size() == 200);
    CHECK(fix_crc(GameKind::FFX, full) && inspect("ffx_003", full).valid);
    for (int r = 0; r <= static_cast<int>(R::Duplicate); ++r) CHECK(std::strlen(create_equipment_error(static_cast<R>(r))) > 5);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_equipment_create FIXTURE_DIR\n"); return 2; }
    std::string dir = argv[1];
    if (load(dir + "/ffx_001").size() != layout_for(GameKind::FFX).file_size) {
        std::printf("FAIL fixture %s/ffx_001 missing\n", dir.c_str());
        return 1;
    }
    test_tables();
    test_fixture_layout(dir);
    test_create(dir);
    test_refusals(dir);
    std::printf(fails ? "equipment_create: %d FAILED\n" : "equipment_create: all tests passed\n", fails);
    return fails ? 1 : 0;
}

// SPDX-License-Identifier: MIT
// Float rows, the h:mm:ss display, and the values written together by apply_field_dependencies: FFX playtime / location /
// spawn, FFX-2 play time, dressphere copy and Al Bhed primer count. Usage: test_fields_composite FIXTURE_DIR
#include <cmath>

#include "ffxsm/changes.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static uint32_t rd32(const std::vector<uint8_t>& d, size_t pc) {
    pc += 8;
    return d[pc] | (d[pc + 1] << 8) | (d[pc + 2] << 16) | (static_cast<uint32_t>(d[pc + 3]) << 24);
}
static uint32_t rd16(const std::vector<uint8_t>& d, size_t pc) { return d[pc + 8] | (d[pc + 9] << 8); }

static bool has_change(const std::vector<Change>& ch, const std::string& label) {
    for (const auto& c : ch)
        if (c.label == label) return true;
    return false;
}

static void test_float(const std::string& dir) {
    const FieldDef& oaka = F("ffx.events.miscellaneous.gil_lent_to_o_aka");
    CHECK(oaka.kind == FieldKind::Float && oaka.offset == 0xC60 + 8 && oaka.width == 4 && oaka.label == "Gil lent to O'aka");
    CHECK(oaka.min == float_bits(0.0f) && bits_float(oaka.max) == 2147483648.0f);
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        double v = -1;
        CHECK(get_field_float(oaka, d, v) && v == 1101.0);
        CHECK(field_text(oaka, get(oaka.id.c_str(), d)) == "1.101");
    }
    auto d = load(dir + "/ffx_001"), e = d;
    double w = 0;
    CHECK(set_field_float(oaka, e, 1234.5, &w) == SetResult::Ok && w == 1234.5);
    CHECK(field_text(oaka, get(oaka.id.c_str(), e)) == "1.234,5");
    auto ch = describe_field_changes(GameKind::FFX, d, e);
    CHECK(ch.size() == 1 && ch[0].label == "Gil lent to O'aka (Events/Miscellaneous)" && ch[0].before == "1.101" && ch[0].after == "1.234,5");
    CHECK(set_field_float(oaka, e, 0.25) == SetResult::Ok && field_text(oaka, get(oaka.id.c_str(), e)) == "0,25");
    CHECK(set_field_float(oaka, e, 7.006) == SetResult::Ok && field_text(oaka, get(oaka.id.c_str(), e)) == "7,01");
    CHECK(set_field_float(oaka, e, -5, &w) == SetResult::Clamped && w == 0.0 && rd32(e, 0xC60) == 0);
    CHECK(set_field_float(oaka, e, 1e12, &w) == SetResult::Clamped && w == 2147483648.0);
    auto before = e;
    CHECK(set_field_float(oaka, e, std::nan("")) == SetResult::Rejected && e == before);
    // raw bits: negative float -> min, NaN rejected, +inf and above max -> max, plain value Ok
    uint32_t wb = 0;
    CHECK(set_field(oaka, e, float_bits(-3.0f), &wb) == SetResult::Clamped && wb == oaka.min);
    CHECK(set_field(oaka, e, 0x7FC00000) == SetResult::Rejected);
    CHECK(set_field(oaka, e, float_bits(INFINITY), &wb) == SetResult::Clamped && wb == oaka.max);
    CHECK(set_field(oaka, e, -1, &wb) == SetResult::Clamped && wb == oaka.min);
    CHECK(set_field(oaka, e, float_bits(50.5f)) == SetResult::Ok && field_text(oaka, get(oaka.id.c_str(), e)) == "50,5");
    // only the 4 float bytes changed
    for (size_t i = 0; i < d.size(); ++i)
        if (i < oaka.offset || i >= oaka.offset + 4) CHECK(d[i] == e[i]);
    // a non-Float row
    double x;
    CHECK(!get_field_float(F("ffx.general.progression"), d, x) && set_field_float(F("ffx.general.progression"), e, 1.0) == SetResult::Rejected);

    // FFX-2: O'aka's debt
    auto f2 = load(dir + "/ffx2_main_001"), g2 = f2;
    const FieldDef& debt = F("ffx2.general.oaka_debt");
    CHECK(debt.kind == FieldKind::Float && debt.offset == 0x1194 + 8);
    CHECK(get_field_float(debt, f2, x) && x == 100000.0 && field_text(debt, get(debt.id.c_str(), f2)) == "100.000");
    CHECK(set_field_float(debt, g2, 250.25) == SetResult::Ok && field_text(debt, get(debt.id.c_str(), g2)) == "250,25");
    CHECK(set_field_float(debt, g2, 100001, &w) == SetResult::Clamped && w == 100000.0);
    CHECK(fix_crc(GameKind::FFX2, g2) && inspect("ffx2_main_001", g2).valid);
}

static void test_ffx_playtime_location(const std::string& dir) {
    const FieldDef& pt = F("ffx.general.playtime");
    const FieldDef& loc = F("ffx.general.location");
    const FieldDef& spawn = F("ffx.general.spawn");
    CHECK(pt.offset == 0xFC + 8 && pt.unit == FieldUnit::Seconds && pt.max == 999 * 3600 + 59 * 60 + 59 && !pt.derived);
    CHECK(loc.offset == 0xFA + 8 && loc.width == 2 && loc.kind == FieldKind::Choice && !loc.derived);
    CHECK(spawn.offset == 0xF8 + 8 && spawn.derived);
    auto d = load(dir + "/ffx_001");
    CHECK(get("ffx.general.playtime", d) == 321445 && field_text(pt, 321445) == "89:17:25" && field_text(pt, 5) == "0:00:05");
    CHECK(field_text(loc, get("ffx.general.location", d)) == "Calm Lands - Arena" && get("ffx.general.spawn", d) == 1);
    CHECK(field_text(loc, get("ffx.general.location", load(dir + "/ffx_003"))) == "Sin - Tower of the Dead");

    // playtime: the save preview copy follows
    auto e = d;
    CHECK(set_field(pt, e, 3600) == SetResult::Ok);
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(rd32(e, 0xFC) == 3600 && rd32(e, 0x10) == 3600);
    auto ch = describe_changes(GameKind::FFX, d, e);
    CHECK(ch.size() == 1 && ch[0].label == "Playtime (General)" && ch[0].before == "89:17:25" && ch[0].after == "1:00:00");
    CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_001", e).valid);

    // location: spawn point and preview location of the new location (game-tools afterSetInt)
    e = d;
    CHECK(set_field(loc, e, 0x15) == SetResult::Ok);  // Besaid - Ancient Road: spawn 3, preview 0x01F
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(get("ffx.general.location", e) == 0x15 && get("ffx.general.spawn", e) == 3 && rd16(e, 0x18) == 0x1F);
    size_t differing = 0;
    for (size_t i = 0; i < d.size(); ++i) differing += d[i] != e[i];
    CHECK(differing <= 2 + 1 + 2);  // location, spawn, preview
    ch = describe_changes(GameKind::FFX, d, e);
    CHECK(has_change(ch, "Location (General)") && has_change(ch, "Spawn (General)") && ch.size() == 2);
    auto again = e;
    apply_field_dependencies(GameKind::FFX, again);
    CHECK(again == e);  // consistent now
    // a location with the same spawn: only location and preview change
    CHECK(set_field(loc, e, 0x11) == SetResult::Ok);  // Besaid Village: spawn 0, preview 0x023
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(get("ffx.general.spawn", e) == 0 && rd16(e, 0x18) == 0x23);
    // two locations sharing a preview share the spawn: nothing else to write
    CHECK(set_field(loc, e, 0x7A) == SetResult::Ok);  // Besaid - Trials, preview 0x02A, spawn 0
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(rd16(e, 0x18) == 0x2A && get("ffx.general.spawn", e) == 0);
    CHECK(set_field(loc, e, 0x91) == SetResult::Ok);  // Besaid - House, same preview and spawn
    auto before = e;
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(e == before);
    // a location the template does not list cannot be picked, and a raw one is left alone
    CHECK(set_field(loc, e, 0x01) == SetResult::Rejected);
    e[loc.offset] = 0x01; e[loc.offset + 1] = 0x00;
    before = e;
    apply_field_dependencies(GameKind::FFX, e);
    CHECK(e == before);
    CHECK(field_text(loc, 0x01) == "Unknown (0x01)");
    // every location of the table has a spawn/preview entry and a unique name
    for (size_t i = 0; i < loc.choice_count; ++i) {
        CHECK(detail::ffx_location(loc.choices[i].value) != nullptr);
        for (size_t j = i + 1; j < loc.choice_count; ++j) CHECK(std::string(loc.choices[i].name) != loc.choices[j].name);
    }
}

static void test_ffx2(const std::string& dir) {
    auto d = load(dir + "/ffx2_main_001");
    auto same = d;
    apply_field_dependencies(GameKind::FFX2, same);
    CHECK(same == d);  // the fixture is consistent

    // play time
    const FieldDef& pt = F("ffx2.general.play_time");
    CHECK(pt.offset == 0xFC + 8 && pt.unit == FieldUnit::Seconds);
    CHECK(get("ffx2.general.play_time", d) == 1541 && field_text(pt, 1541) == "0:25:41" && rd32(d, 0x10) == 1541);
    auto e = d;
    CHECK(set_field(pt, e, 7322) == SetResult::Ok);
    apply_field_dependencies(GameKind::FFX2, e);
    CHECK(rd32(e, 0x10) == 7322);
    CHECK(inspect("ffx2_main_001", e).playtime_sec == 7322);  // the save list shows the preview copy
    auto ch = describe_changes(GameKind::FFX2, d, e);
    CHECK(ch.size() == 1 && ch[0].after == "2:02:02");

    // dressphere: both copies
    const FieldDef& yd = F("ffx2.characters.yuna.dressphere");
    CHECK(yd.offset == 0x8204 + 0x22 + 8 && F("ffx2.characters.yuna.dressphere_copy").derived);
    CHECK(field_text(yd, get("ffx2.characters.yuna.dressphere", d)) == "Songstress");
    CHECK(field_text(F("ffx2.characters.rikku.dressphere"), get("ffx2.characters.rikku.dressphere", d)) == "Warrior");
    CHECK(field_text(F("ffx2.characters.paine.dressphere"), get("ffx2.characters.paine.dressphere", d)) == "Warrior");
    for (const char* c : {"yuna", "rikku", "paine"})
        CHECK(get(("ffx2.characters." + std::string(c) + ".dressphere").c_str(), d) ==
              get(("ffx2.characters." + std::string(c) + ".dressphere_copy").c_str(), d));
    e = d;
    CHECK(set_field(yd, e, 12) == SetResult::Ok);  // Trainer (Yuna's)
    apply_field_dependencies(GameKind::FFX2, e);
    CHECK(get("ffx2.characters.yuna.dressphere_copy", e) == 12);
    ch = describe_changes(GameKind::FFX2, d, e);
    CHECK(ch.size() == 1 && ch[0].label == "Dressphere (Characters/Yuna)" && ch[0].before == "Songstress" && ch[0].after == "Trainer");
    const FieldDef& rd = F("ffx2.characters.rikku.dressphere");
    CHECK(set_field(rd, e, 12) == SetResult::Rejected);  // Yuna's Trainer
    CHECK(set_field(rd, e, 15) == SetResult::Rejected);  // Floral Fallal (special)
    CHECK(set_field(rd, e, 24) == SetResult::Ok);        // Rikku's Trainer
    apply_field_dependencies(GameKind::FFX2, e);
    CHECK(get("ffx2.characters.rikku.dressphere_copy", e) == 24 && get("ffx2.characters.paine.dressphere_copy", e) == 4);
    CHECK(set_field(F("ffx2.characters.paine.dressphere"), e, 31) == SetResult::Ok);
    CHECK(set_field(F("ffx2.characters.paine.dressphere"), e, 30) == SetResult::Rejected);
    CHECK(fix_crc(GameKind::FFX2, e) && inspect("ffx2_main_001", e).valid);

    // Al Bhed primers (unconfirmed layout): count follows the bits 2..27 from PC 0x8161
    CHECK(get("ffx2.al_bhed_primers.count", d) == 0 && F("ffx2.al_bhed_primers.count").derived);
    CHECK(fields_in_group(GameKind::FFX2, "Collections/Al Bhed primers").size() == 27);
    const FieldDef& p1 = F("ffx2.al_bhed_primers.i");
    const FieldDef& p26 = F("ffx2.al_bhed_primers.xxvi");
    CHECK(p1.offset == 0x8161 + 8 && p1.mask == 0x04 && p26.offset == 0x8164 + 8 && p26.mask == 0x08);
    CHECK(F("ffx2.al_bhed_primers.xxv").offset == 0x8164 + 8 && F("ffx2.al_bhed_primers.xxv").mask == 0x04);
    e = d;
    CHECK(set_field(p1, e, 1) == SetResult::Ok && set_field(p26, e, 1) == SetResult::Ok);
    apply_field_dependencies(GameKind::FFX2, e);
    CHECK(get("ffx2.al_bhed_primers.count", e) == 2);
    CHECK((e[0x8164 + 8] & 0x10) == (d[0x8164 + 8] & 0x10));  // the unexplained bit 28 stays
    ch = describe_changes(GameKind::FFX2, d, e);
    CHECK(ch.size() == 2);  // the two primers; the count is explained by them
    CHECK(set_field(p1, e, 0) == SetResult::Ok);
    apply_field_dependencies(GameKind::FFX2, e);
    CHECK(get("ffx2.al_bhed_primers.count", e) == 1);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s FIXTURE_DIR\n", argv[0]); return 2; }
    std::string dir = argv[1];
    test_float(dir);
    test_ffx_playtime_location(dir);
    test_ffx2(dir);
    if (fails) { std::printf("fields_composite: %d FAILED\n", fails); return 1; }
    std::printf("fields_composite: all tests passed\n");
}

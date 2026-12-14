// SPDX-License-Identifier: MIT
// Field engine tests. Usage: test_fields FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/fields.h"
#include "ffxsm/save.h"

using namespace ffxsm;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static std::vector<uint8_t> load(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

static const FieldDef& F(const char* id) {
    const FieldDef* f = find_field(id);
    if (!f) { std::printf("FAIL unknown field %s\n", id); std::fflush(stdout); std::abort(); }
    return *f;
}

static uint32_t get(const char* id, const std::vector<uint8_t>& d) {
    uint32_t v = 0xDEADBEEF;
    CHECK(get_field(F(id), d, v));
    return v;
}

static const char* const kParty[] = {"tidus", "yuna", "auron", "kimahri", "wakka", "lulu", "rikku"};
static const char* const kAeons[] = {"valefor", "ifrit", "ixion", "shiva", "bahamut", "anima", "yojimbo", "cindy", "sandy", "mindy"};

// The table itself: unique ids, sane rows, groups.
static void test_table(const std::vector<uint8_t>& ffx) {
    const auto& all = all_fields(GameKind::FFX);
    CHECK(all.size() >= 7 * 26 + 10 * 23 + 4 + 12 + 4 + 19);  // the extra tables only add rows
    std::set<std::string> ids;
    for (const auto& f : all) {
        CHECK(ids.insert(f.id).second);
        CHECK(f.game == GameKind::FFX && !f.label.empty() && !f.group.empty());
        CHECK(f.id.compare(0, 4, "ffx.") == 0);
        uint32_t v;
        CHECK(get_field(f, ffx, v));  // every row is usable on a real save
        CHECK(f.offset >= 8);         // never inside the Switch prefix
        const Layout& l = layout_for(GameKind::FFX);
        CHECK(f.offset >= l.hash_begin && f.offset + f.width <= l.foot_crc);  // inside the CRC range, away from the CRCs
        if (f.kind == FieldKind::Choice) CHECK(f.choices && f.choice_count > 0);
        if (f.kind == FieldKind::Toggle) CHECK(f.min == 0 && f.max == 1);
        if (f.mask) CHECK(f.kind == FieldKind::Toggle);
    }
    // no two fields share a byte unless both are bit flags on different bits
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j) {
            const auto &a = all[i], &b = all[j];
            bool overlap = a.offset < b.offset + b.width && b.offset < a.offset + a.width;
            if (overlap) CHECK(a.mask && b.mask && !(a.mask & b.mask));
        }
    CHECK(all_fields(GameKind::Unknown).empty());
    CHECK(find_field("nope") == nullptr);
    CHECK(find_field("ffx.party.tidus.max_hp")->offset == 0x560C + 8 + 0x24);
    CHECK(find_field("ffx.aeons.mindy.hp")->offset == 0x5AAC + 8 + 9 * 0x94 + 0x1C);

    auto top = field_groups(GameKind::FFX, "");
    CHECK(top.size() >= 3 && top[0] == "Party" && top[1] == "Aeons" && top[2] == "Overdrives");
    CHECK((field_groups(GameKind::FFX, "Party") ==
           std::vector<std::string>{"Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku"}));
    CHECK(field_groups(GameKind::FFX, "Aeons").size() == 10 && field_groups(GameKind::FFX, "Aeons")[9] == "Mindy");
    CHECK((field_groups(GameKind::FFX, "Overdrives") == std::vector<std::string>{"Tidus", "Kimahri", "Wakka", "Lulu"}));
    CHECK(field_groups(GameKind::FFX, "Party/Tidus").empty());
    CHECK(field_groups(GameKind::FFX, "Par").empty());  // whole path components only
    auto tidus = fields_in_group(GameKind::FFX, "Party/Tidus");
    CHECK(tidus.size() == 26 && tidus[0]->label == "Base HP" && tidus[10]->label == "HP" && tidus[16]->label == "Max HP" && tidus[16]->derived && !tidus[0]->derived);
    CHECK(fields_in_group(GameKind::FFX, "Party").empty());
    CHECK(fields_in_group(GameKind::FFX, "Aeons/Yojimbo").size() == 23);
}

// Known values in the fixtures (checked by hand against the game).
static void test_known_values(const std::string& dir) {
    auto d1 = load(dir + "/ffx_001"), d3 = load(dir + "/ffx_003"), d4 = load(dir + "/ffx_004");
    CHECK(get("ffx.party.tidus.hp", d1) == 9999 && get("ffx.party.tidus.max_hp", d1) == 9999);
    CHECK(get("ffx.party.tidus.mp", d1) == 999 && get("ffx.party.tidus.max_mp", d1) == 999);
    CHECK(get("ffx.party.tidus.strength", d1) == 255 && get("ffx.party.tidus.luck", d1) == 30);
    CHECK(get("ffx.party.yuna.max_hp", d1) == 8675 && get("ffx.party.yuna.hp", d1) == 8675);
    CHECK(get("ffx.party.auron.max_hp", d1) == 6430 && get("ffx.party.auron.ap", d1) == 19573);
    CHECK(get("ffx.party.lulu.magic", d1) == 32 && get("ffx.party.lulu.evasion", d1) == 68);
    CHECK(get("ffx.party.wakka.sphere_level", d1) == 99 && get("ffx.party.wakka.ap", d4) == 20000);
    CHECK(get("ffx.party.lulu.max_mp", d3) == 292 && get("ffx.party.lulu.max_mp", d1) == 312);
    CHECK(get("ffx.party.rikku.accuracy", d3) == 253);
    CHECK(get("ffx.party.tidus.overdrive", d1) == 100);
    CHECK(field_text(F("ffx.party.tidus.overdrive_mode"), get("ffx.party.tidus.overdrive_mode", d1)) == "Stoic");
    CHECK(field_text(F("ffx.party.yuna.overdrive_mode"), get("ffx.party.yuna.overdrive_mode", d1)) == "Ally");
    CHECK(get("ffx.aeons.yojimbo.max_mp", d1) == 0);  // Yojimbo has no MP
    CHECK(get("ffx.aeons.cindy.max_hp", d1) == 31950 && get("ffx.aeons.cindy.max_hp", d4) == 35097);
    CHECK(get("ffx.aeons.valefor.overdrive", d1) == 18);
    // the block the game builds totals from: starting stats (the community tables list the same numbers); aeons: zero bonuses
    CHECK(get("ffx.party.tidus.base_hp", d1) == 520 && get("ffx.party.tidus.base_mp", d1) == 12 && get("ffx.party.tidus.base_strength", d1) == 15);
    CHECK(get("ffx.party.lulu.base_magic_defense", d1) == 30 && get("ffx.party.rikku.base_agility", d1) == 16);
    CHECK(get("ffx.aeons.shiva.bonus_hp", d3) == 0 && get("ffx.aeons.mindy.bonus_strength", d3) == 0);
    CHECK(get("ffx.overdrives.tidus.spiral_cut", d1) == 1 && get("ffx.overdrives.tidus.blitz_ace", d1) == 0);
    CHECK(get("ffx.overdrives.kimahri.white_wind", d1) == 0 && get("ffx.overdrives.kimahri.nova", d1) == 1);
    CHECK(get("ffx.overdrives.wakka.aurochs_reels", d1) == 1);
    CHECK(get("ffx.overdrives.lulu.firaga_fury", d1) == 1 && get("ffx.overdrives.lulu.drain_fury", d1) == 0 && get("ffx.overdrives.lulu.ultima_fury", d1) == 0);
}

// Plausibility of every value in every FFX fixture: in range, current <= max.
static void test_plausible(const std::string& dir) {
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        for (const auto& f : all_fields(GameKind::FFX)) {
            uint32_t v;
            CHECK(get_field(f, d, v));
            bool ok = v >= f.min && v <= f.max && (f.kind != FieldKind::Choice || field_text(f, v).find("Unknown") == std::string::npos);
            if (!ok) std::printf("  implausible %s %s = %u\n", n, f.id.c_str(), v);
            CHECK(ok);
        }
        auto pair = [&](const std::string& who) {
            std::string p = "ffx." + who + ".";
            CHECK(get((p + "hp").c_str(), d) <= get((p + "max_hp").c_str(), d));
            CHECK(get((p + "mp").c_str(), d) <= get((p + "max_mp").c_str(), d));
            CHECK(get((p + "max_hp").c_str(), d) >= 100);
        };
        for (const char* c : kParty) pair(std::string("party.") + c);
        for (const char* c : kAeons) pair(std::string("aeons.") + c);
    }
}

// Every field: write a different value, read it back, only its bytes/bits change, CRC fixable, one Change.
static void test_round_trip(const std::string& dir) {
    auto d = load(dir + "/ffx_002");
    const Layout& l = layout_for(GameKind::FFX);
    for (const auto& f : all_fields(GameKind::FFX)) {
        uint32_t cur = 0, want, back = 0;
        CHECK(get_field(f, d, cur));
        if (f.kind == FieldKind::Choice) want = f.choices[0].value == cur ? f.choices[1].value : f.choices[0].value;
        else want = cur == f.max ? f.min : f.max;
        auto e = d;
        uint32_t wrote = 0;
        CHECK(set_field(f, e, want, &wrote) == SetResult::Ok && wrote == want);
        CHECK(get_field(f, e, back) && back == want);
        for (size_t i = 0; i < d.size(); ++i) {
            bool in = i >= f.offset && i < f.offset + f.width;
            if (!in) { if (d[i] != e[i]) { CHECK(d[i] == e[i]); break; } }
            else if (f.mask) CHECK(((d[i] ^ e[i]) & ~(f.mask >> (8 * (i - f.offset)))) == 0);
        }
        auto ch = describe_field_changes(GameKind::FFX, d, e);
        CHECK(ch.size() == 1 && ch[0].label == field_change_label(f) &&
              ch[0].before == field_text(f, cur) && ch[0].after == field_text(f, want));
        CHECK(fix_crc(GameKind::FFX, e));
        CHECK(inspect("ffx_002", e).valid);
        for (size_t i = 0; i < d.size(); ++i) {
            bool allowed = (i >= f.offset && i < f.offset + f.width) || i == l.hdr_crc || i == l.hdr_crc + 1 ||
                           i == l.foot_crc || i == l.foot_crc + 1;
            if (!allowed && d[i] != e[i]) { CHECK(d[i] == e[i]); break; }
        }
    }
}

static void test_clamp(const std::string& dir) {
    auto d = load(dir + "/ffx_001");
    auto e = d;
    uint32_t w = 0;
    const FieldDef& mhp = F("ffx.party.tidus.max_hp");
    CHECK(set_field(mhp, e, 99999, &w) == SetResult::Ok && w == 99999);
    CHECK(set_field(mhp, e, 100000, &w) == SetResult::Clamped && w == 99999 && get("ffx.party.tidus.max_hp", e) == 99999);
    CHECK(set_field(mhp, e, 0, &w) == SetResult::Clamped && w == 1 && get("ffx.party.tidus.max_hp", e) == 1);
    CHECK(set_field(mhp, e, -5, &w) == SetResult::Clamped && w == 1);
    CHECK(set_field(mhp, e, 0xFFFFFFFFLL + 10, &w) == SetResult::Clamped && w == 99999);
    CHECK(set_field(F("ffx.party.tidus.mp"), e, 12345, &w) == SetResult::Clamped && w == 9999);
    CHECK(set_field(F("ffx.party.lulu.magic"), e, 256, &w) == SetResult::Clamped && w == 255);
    CHECK(set_field(F("ffx.party.lulu.magic"), e, -1, &w) == SetResult::Clamped && w == 0);
    CHECK(set_field(F("ffx.party.lulu.magic"), e, 77) == SetResult::Ok && get("ffx.party.lulu.magic", e) == 77);
    CHECK(set_field(F("ffx.aeons.ifrit.overdrive"), e, 50, &w) == SetResult::Clamped && w == 20);
    CHECK(set_field(F("ffx.party.rikku.overdrive"), e, 101, &w) == SetResult::Clamped && w == 100);

    // Choice: values outside the name table are refused, nothing written
    const FieldDef& mode = F("ffx.party.tidus.overdrive_mode");
    auto before = e;
    CHECK(set_field(mode, e, 0x11) == SetResult::Rejected && e == before);
    CHECK(set_field(mode, e, 0x13) == SetResult::Rejected && e == before);
    CHECK(set_field(mode, e, -1) == SetResult::Rejected && e == before);
    CHECK(set_field(mode, e, 0x09) == SetResult::Ok && field_text(mode, get("ffx.party.tidus.overdrive_mode", e)) == "Hero");
    CHECK(field_text(mode, 0x13) == "Unknown (0x13)");

    // Wrong buffers: nothing read, nothing written
    std::vector<uint8_t> small(100, 0), ffx2 = load(dir + "/ffx2_main_001");
    auto ffx2_before = ffx2;
    uint32_t v;
    CHECK(!get_field(mhp, small, v) && set_field(mhp, small, 5) == SetResult::Rejected);
    CHECK(!get_field(mhp, ffx2, v) && set_field(mhp, ffx2, 5) == SetResult::Rejected && ffx2 == ffx2_before);
    CHECK(describe_field_changes(GameKind::FFX, small, d).empty());
    CHECK(describe_field_changes(GameKind::FFX2, ffx2, ffx2).empty());
    CHECK(describe_field_changes(GameKind::Unknown, d, e).empty());

    // Broken defs are refused, not written
    FieldDef bad = mhp;
    bad.width = 3;
    CHECK(set_field(bad, e, 5) == SetResult::Rejected);
    bad = F("ffx.party.lulu.magic");
    bad.max = 256;  // more than a u8 holds
    CHECK(set_field(bad, e, 5) == SetResult::Rejected && !get_field(bad, e, v));
    bad = F("ffx.overdrives.tidus.blitz_ace");
    bad.max = 2;  // more than one bit holds
    CHECK(set_field(bad, e, 1) == SetResult::Rejected);
    bad.max = 1;
    bad.mask = 0x100;  // outside a 1-byte field
    CHECK(set_field(bad, e, 1) == SetResult::Rejected);
    bad = mhp;
    bad.offset = d.size() - 2;
    CHECK(set_field(bad, e, 1) == SetResult::Rejected);

    // Number text uses the same digit grouping as Gil
    CHECK(field_text(mhp, 99999) == "99.999" && field_text(mhp, 520) == "520");
}

static void test_bits(const std::string& dir) {
    auto d = load(dir + "/ffx_001");
    auto e = d;
    const FieldDef& ace = F("ffx.overdrives.tidus.blitz_ace");    // byte 0xF7: bit 3 clear
    const FieldDef& cut = F("ffx.overdrives.tidus.spiral_cut");   // same byte, bit 0
    CHECK(ace.offset == cut.offset && ace.mask == 0x08 && cut.mask == 0x01 && d[ace.offset] == 0xF7);
    uint32_t w = 0;
    CHECK(set_field(ace, e, 1) == SetResult::Ok && e[ace.offset] == 0xFF);
    CHECK(set_field(ace, e, 7, &w) == SetResult::Clamped && w == 1 && e[ace.offset] == 0xFF);
    CHECK(set_field(cut, e, 0) == SetResult::Ok && e[cut.offset] == 0xFE);
    CHECK(set_field(cut, e, -3, &w) == SetResult::Clamped && w == 0 && e[cut.offset] == 0xFE);
    CHECK(get("ffx.overdrives.tidus.blitz_ace", e) == 1 && get("ffx.overdrives.tidus.spiral_cut", e) == 0);
    CHECK(get("ffx.overdrives.tidus.slice_dice", e) == 1);  // neighbour bits untouched
    CHECK(field_text(ace, 1) == "On" && field_text(ace, 0) == "Off");
    // Wakka's reels start at bit 4 of a byte shared with Kimahri's last Ronso Rages
    const FieldDef& reels = F("ffx.overdrives.wakka.element_reels");
    CHECK(reels.offset == F("ffx.overdrives.kimahri.nova").offset && reels.mask == 0x10);
    // Lulu's furies cross two byte boundaries
    CHECK(F("ffx.overdrives.lulu.ultima_fury").offset == 0x3DAF + 8 + 2 && F("ffx.overdrives.lulu.ultima_fury").mask == 0x04);

    // A multi-bit mask on a u16 (no such row in the table yet; the engine supports it)
    FieldDef m;
    m.id = "test.nibble"; m.label = "Nibble"; m.group = "Test"; m.game = GameKind::FFX;
    m.offset = 0x200; m.width = 2; m.mask = 0x0FF0; m.kind = FieldKind::Number; m.min = 0; m.max = 200;
    auto t = d;
    t[0x200] = 0x5A; t[0x201] = 0xC3;
    uint32_t v;
    CHECK(get_field(m, t, v) && v == 0x35);
    CHECK(set_field(m, t, 0xAB) == SetResult::Ok && t[0x200] == 0xBA && t[0x201] == 0xCA);
    CHECK(set_field(m, t, 300, &w) == SetResult::Clamped && w == 200 && get_field(m, t, v) && v == 200);
    CHECK((t[0x200] & 0x0F) == 0x0A && (t[0x201] & 0xF0) == 0xC0);
}

// Field changes appear after Gil and items, with the same Change records.
static void test_changes(const std::string& dir) {
    auto d = load(dir + "/ffx_001");
    auto e = d;
    auto items = list_items(GameKind::FFX, d);
    CHECK(set_field(F("ffx.overdrives.tidus.blitz_ace"), e, 1) == SetResult::Ok);  // table order differs from edit order
    CHECK(set_field(F("ffx.party.tidus.max_hp"), e, 99999) == SetResult::Ok);
    CHECK(set_field(F("ffx.party.yuna.overdrive_mode"), e, 0x00) == SetResult::Ok);
    CHECK(set_gil(GameKind::FFX, e, 9999999));
    CHECK(set_item_qty(GameKind::FFX, e, items[0].slot, 98));
    auto ch = describe_changes(GameKind::FFX, d, e);
    CHECK(ch.size() == 5);
    if (ch.size() == 5) {
        CHECK(format_change(ch[0]) == "Gil: 7.010.710 > 9.999.999");
        CHECK(format_change(ch[1]) == "Item (Potion): 43 > 98");
        CHECK(format_change(ch[2]) == "Max HP (Party/Tidus): 9.999 > 99.999");
        CHECK(format_change(ch[3]) == "Overdrive Mode (Party/Yuna): Ally > Warrior");
        CHECK(format_change(ch[4]) == "Blitz Ace (Overdrives/Tidus): Off > On");
    }
    CHECK(fix_crc(GameKind::FFX, e) && inspect("ffx_001", e).valid);
    CHECK(describe_changes(GameKind::FFX, d, e).size() == 5);  // CRC bytes are not a change
    CHECK(describe_changes(GameKind::FFX, d, d).empty());
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: test_fields FIXTURE_DIR\n");
        return 2;
    }
    std::string dir = argv[1];
    auto ffx = load(dir + "/ffx_001");
    if (ffx.size() != layout_for(GameKind::FFX).file_size) {
        std::printf("FAIL fixture %s/ffx_001 missing\n", dir.c_str());
        return 1;
    }
    test_table(ffx);
    test_known_values(dir);
    test_plausible(dir);
    test_round_trip(dir);
    test_clamp(dir);
    test_bits(dir);
    test_changes(dir);
    std::printf(fails ? "fields: %d FAILED\n" : "fields: all tests passed\n", fails);
    return fails ? 1 : 0;
}

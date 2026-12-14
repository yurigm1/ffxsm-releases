// SPDX-License-Identifier: MIT
// FFX General / Formation / Airship Destinations / Config fields (game/src/fields_ffx_misc.cpp).
// Usage: test_fields_misc FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <set>

#include "ffxsm/changes.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static bool mine(const FieldDef& f) {
    for (const char* p : {"ffx.general.", "ffx.formation.", "ffx.airship_destinations.", "ffx.config."})
        if (f.id.rfind(p, 0) == 0) return true;
    return false;
}

static std::vector<const FieldDef*> misc_fields() {
    std::vector<const FieldDef*> out;
    for (const auto& f : all_fields(GameKind::FFX))
        if (mine(f)) out.push_back(&f);
    return out;
}

static void test_table() {
    auto mf = misc_fields();
    CHECK(mf.size() == 4 + 7 + 12 + 8);  // General: progression, playtime, location, spawn
    std::set<std::string> ids;
    const Layout& l = layout_for(GameKind::FFX);
    for (auto* f : mf) {
        CHECK(ids.insert(f->id).second);
        CHECK(f->game == GameKind::FFX && !f->label.empty() && f->derived == (f->id == "ffx.general.spawn"));
        CHECK(f->offset >= l.hash_begin && f->offset + f->width <= l.foot_crc);
        CHECK(f->offset + f->width <= l.gil || f->offset >= l.gil + 4);  // Gil stays with set_gil
        if (f->kind == FieldKind::Choice) CHECK(f->choices && f->choice_count > 0);
        if (f->mask) CHECK(f->kind == FieldKind::Toggle && f->width == 1);
        if (f->kind == FieldKind::Toggle) CHECK(f->mask && f->min == 0 && f->max == 1);
    }
    // no byte overlap among all FFX fields, except flags on different bits
    const auto& all = all_fields(GameKind::FFX);
    for (auto* a : mf)
        for (const auto& b : all) {
            if (a == &b) continue;
            bool overlap = a->offset < b.offset + b.width && b.offset < a->offset + a->width;
            if (overlap) CHECK(a->mask && b.mask && !(a->mask & b.mask));
        }
    // template offsets (PC + 8)
    CHECK(F("ffx.general.progression").offset == 0xC2C + 8 && F("ffx.general.progression").width == 2 &&
          F("ffx.general.progression").max == 3250);
    CHECK(F("ffx.formation.character_1").offset == 0x3D98 + 8 && F("ffx.formation.character_7").offset == 0x3D9E + 8);
    CHECK(F("ffx.airship_destinations.penance").offset == 0xCC2 + 8 && F("ffx.airship_destinations.penance").mask == 1u << 3);
    CHECK(F("ffx.airship_destinations.omega_ruins").offset == 0xCC1 + 8 && F("ffx.airship_destinations.omega_ruins").mask == 1u << 2);
    CHECK(F("ffx.config.sound").offset == 0x3D4C + 8 && F("ffx.config.sound").mask == 1 && F("ffx.config.sound").label == "Sound: Stereo");
    CHECK(F("ffx.config.aeons").offset == 0x3D4D + 8 && F("ffx.config.aeons").mask == 1u << 3);
    // groups
    auto top = field_groups(GameKind::FFX, "");
    for (const char* g : {"General", "Formation", "Airship Destinations", "Config"}) {
        bool found = false;
        for (auto& t : top) found |= t == g;
        CHECK(found);
        CHECK(field_groups(GameKind::FFX, g).empty());  // fields only, no subgroups
    }
    CHECK(fields_in_group(GameKind::FFX, "Formation").size() == 7);
    CHECK(fields_in_group(GameKind::FFX, "Airship Destinations").size() == 12);
    CHECK(fields_in_group(GameKind::FFX, "Config").size() == 8);
    CHECK(fields_in_group(GameKind::FFX, "General").size() == 4);
    CHECK(find_field("ffx.general.gil") == nullptr && find_field("ffx.general.location") != nullptr);
}

// Every save reads, values are in range, choices are known; known fixture values.
static void test_values(const std::string& dir) {
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        for (auto* f : misc_fields()) {
            uint32_t v = 0xDEADBEEF;
            CHECK(get_field(*f, d, v));
            CHECK(v >= f->min && v <= f->max);
            if (f->kind == FieldKind::Choice) CHECK(field_text(*f, v).rfind("Unknown", 0) != 0);
        }
        // formation: 7 distinct characters in every fixture, Tidus leads
        std::set<uint32_t> party;
        for (int i = 1; i <= 7; ++i) party.insert(get(("ffx.formation.character_" + std::to_string(i)).c_str(), d));
        CHECK(party.size() == 7 && get("ffx.formation.character_1", d) == 0);
        CHECK(get("ffx.airship_destinations.penance", d) == 0 && get("ffx.airship_destinations.sanubia_sands", d) == 1);
        CHECK(get("ffx.config.sound", d) == 1 && get("ffx.config.vibration", d) == 0 && get("ffx.config.aeons", d) == 0);
    }
    auto d1 = load(dir + "/ffx_001"), d2 = load(dir + "/ffx_002"), d3 = load(dir + "/ffx_003");
    CHECK(get("ffx.general.progression", d1) == 3210 && get("ffx.general.progression", d2) == 2970 &&
          get("ffx.general.progression", d3) == 3210);
    CHECK(get("ffx.formation.character_2", d3) == 4 && field_text(F("ffx.formation.character_2"), 4) == "Wakka");
    CHECK(field_text(F("ffx.formation.character_1"), 0xFF) == "-");
}

// Round trips: only the field's bits change, the CRC can be fixed, exactly one change is listed.
static void test_writes(const std::string& dir) {
    auto d = load(dir + "/ffx_002");
    for (auto* f : misc_fields()) {
        uint32_t old = 0;
        CHECK(get_field(*f, d, old));
        uint32_t want;
        if (f->kind == FieldKind::Choice) {
            want = f->choices[0].value == old ? f->choices[1].value : f->choices[0].value;
        } else {
            want = old == f->max ? f->min : old + 1;
        }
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
        auto ch = describe_field_changes(GameKind::FFX, d, e);
        CHECK(ch.size() == 1);
        CHECK(fix_crc(GameKind::FFX, e));
        CHECK(inspect("ffx_002", e).valid);
        CHECK(set_field(*f, e, old) == SetResult::Ok && fix_crc(GameKind::FFX, e) && e == d);  // back to the original
    }
    // limits
    auto e = d;
    uint32_t w = 0;
    CHECK(set_field(F("ffx.general.progression"), e, 4000, &w) == SetResult::Clamped && w == 3250);
    const auto before = e;
    CHECK(set_field(F("ffx.formation.character_3"), e, 7) == SetResult::Rejected && e == before);     // Seymour
    CHECK(set_field(F("ffx.formation.character_3"), e, 0x08) == SetResult::Rejected && e == before);  // an aeon
    CHECK(set_field(F("ffx.formation.character_3"), e, 0xFF) == SetResult::Ok && get("ffx.formation.character_3", e) == 0xFF);
    // neighbouring config bits stay
    e = d;
    uint8_t byte = e[F("ffx.config.names").offset];
    CHECK(set_field(F("ffx.config.names"), e, 0) == SetResult::Ok && e[F("ffx.config.names").offset] == (byte & ~(1u << 5)));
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

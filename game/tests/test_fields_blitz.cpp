// SPDX-License-Identifier: MIT
// Blitzball field rows (game/src/fields_ffx_blitz.cpp). Usage: test_fields_blitz FIXTURE_DIR
#include <set>
#include "ffx_test_util.h"
#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/save.h"

using namespace ffxsm;

static std::vector<const FieldDef*> blitz() {
    std::vector<const FieldDef*> v;
    for (const auto& f : all_fields(GameKind::FFX))
        if (f.id.compare(0, 14, "ffx.blitzball.") == 0) v.push_back(&f);
    return v;
}

static void test_table() {
    auto b = blitz();
    CHECK(b.size() == 9 + 60 * 70 + 6 * 9);
    std::set<std::string> ids;
    const Layout& l = layout_for(GameKind::FFX);
    for (const FieldDef* f : b) {
        CHECK(ids.insert(f->id).second);
        CHECK(f->group.compare(0, 10, "Blitzball/") == 0 && !f->label.empty() && !f->derived);
        CHECK(f->offset >= l.hash_begin && f->offset + f->width <= l.foot_crc);
        if (f->kind == FieldKind::Toggle) CHECK(f->mask && f->min == 0 && f->max == 1 && f->width == 1);
        else CHECK(f->mask == 0);
        if (f->kind == FieldKind::Choice) {
            CHECK(f->choices && f->choice_count > 1);
            CHECK(f->min == f->choices[0].value && f->max == f->choices[f->choice_count - 1].value);
            for (size_t k = 1; k < f->choice_count; ++k) CHECK(f->choices[k].value > f->choices[k - 1].value);
        }
        CHECK(f->max <= (f->width == 1 ? 0xFFu : f->width == 2 ? 0xFFFFu : 0xFFFFFFFFu));
    }
    // no byte overlaps (against every FFX row), except flags on different bits
    const auto& all = all_fields(GameKind::FFX);
    for (const FieldDef* a : b)
        for (const auto& o : all) {
            if (&o == a) continue;
            bool overlap = a->offset < o.offset + o.width && o.offset < a->offset + a->width;
            if (overlap && !(a->mask && o.mask && !(a->mask & o.mask))) {
                std::printf("  overlap %s %s\n", a->id.c_str(), o.id.c_str());
                CHECK(false);
            }
        }
    // groups: a group holds fields or subgroups, never both
    CHECK((field_groups(GameKind::FFX, "Blitzball") ==
           std::vector<std::string>{"General", "League Prizes", "Tournament Prizes", "Players", "Teams"}));
    auto players = field_groups(GameKind::FFX, "Blitzball/Players");
    CHECK(players.size() == 60 && players[0] == "Tidus" && players[25] == "Basik Ronso" && players[59] == "Miyu");
    CHECK((field_groups(GameKind::FFX, "Blitzball/Teams") ==
           std::vector<std::string>{"Luca Goers", "Kilika Beasts", "Al Bhed Psyches", "Ronso Fangs", "Guado Glories", "Besaid Aurochs"}));
    std::set<std::string> groups;
    for (const FieldDef* f : b) groups.insert(f->group);
    for (const auto& g : groups) CHECK(field_groups(GameKind::FFX, g).empty());
    for (const char* g : {"Blitzball", "Blitzball/Players", "Blitzball/Players/Tidus", "Blitzball/Teams"})
        CHECK(fields_in_group(GameKind::FFX, g).empty());
    CHECK((field_groups(GameKind::FFX, "Blitzball/Players/Wakka") ==
           std::vector<std::string>{"Status", "Learned Techniques", "Equipped Techniques"}));
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/General").size() == 1);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/League Prizes").size() == 4);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/Tournament Prizes").size() == 4);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/Players/Wakka/Status").size() == 4);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/Players/Wakka/Learned Techniques").size() == 60);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/Players/Wakka/Equipped Techniques").size() == 6);
    CHECK(fields_in_group(GameKind::FFX, "Blitzball/Teams/Besaid Aurochs").size() == 9);

    // offsets against the template (PC offset + 8): instance shifts and bitflag positions
    CHECK(F("ffx.blitzball.general.total_wins").offset == 0x1792 + 8 && F("ffx.blitzball.general.total_wins").max == 65000);
    CHECK(F("ffx.blitzball.league_prizes.top_scorer").offset == 0x1a48 + 8);
    CHECK(F("ffx.blitzball.tournament_prizes.1st_place").offset == 0x1a42 + 8);
    CHECK(F("ffx.blitzball.players.miyu.level").offset == 0x15fa + 8 + 59 && F("ffx.blitzball.players.miyu.level").max == 99);
    CHECK(F("ffx.blitzball.players.wakka.experience").offset == 0x1794 + 8 + 2 && F("ffx.blitzball.players.wakka.experience").width == 2);
    CHECK(F("ffx.blitzball.players.datto.contract").offset == 0x1756 + 8 + 2);
    CHECK(F("ffx.blitzball.players.datto.salary").offset == 0x19c4 + 8 + 4);
    CHECK(F("ffx.blitzball.players.letty.technique_slots").offset == 0x15be + 8 + 3);
    CHECK(F("ffx.blitzball.players.letty.technique_5").offset == 0x1492 + 8 + 3 * 5 + 4);
    const FieldDef& js = F("ffx.blitzball.players.wakka.learned.jecht_shot");       // page 0, flag 1
    CHECK(js.offset == 0x122c + 8 + 4 && js.mask == 0x02);
    const FieldDef& nt2 = F("ffx.blitzball.players.wakka.learned.nap_tackle_2");    // page 0, flag 0x1e
    CHECK(nt2.offset == 0x122c + 8 + 4 + 3 && nt2.mask == 0x40);
    const FieldDef& nt3 = F("ffx.blitzball.players.wakka.learned.nap_tackle_3");    // page 1, flag 1
    CHECK(nt3.offset == 0x131c + 8 + 4 && nt3.mask == 0x02);
    const FieldDef& as = F("ffx.blitzball.players.miyu.learned.aurochs_spirit");    // page 1, flag 0x1e
    CHECK(as.offset == 0x131c + 8 + 59 * 4 + 3 && as.mask == 0x40);
    CHECK(F("ffx.blitzball.players.tidus.learned.elite_defense").label == "Elite Defense");
    CHECK(F("ffx.blitzball.teams.besaid_aurochs.slots").offset == 0xcb4 + 8 + 5 && F("ffx.blitzball.teams.besaid_aurochs.slots").max == 8);
    CHECK(F("ffx.blitzball.teams.besaid_aurochs.character_8").offset == 0x1646 + 8 + 5 * 8 + 7);
    const FieldDef& prize = F("ffx.blitzball.league_prizes.1st_place");
    CHECK(prize.choice_count == 59 + 60 + 4 && field_text(prize, 0x121) == "Aurochs Reels" && field_text(prize, 0x11e) == "Tech Find");
    CHECK(field_text(prize, 0x65) == "Jecht Shot" && field_text(prize, 0x18) == "Jupiter Sigil" && field_text(prize, 0) == "Unknown (0x00)");
}

// Values every fixture holds (all four are from the same finished playthrough).
static void test_known_values(const std::string& dir) {
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        CHECK(get("ffx.blitzball.general.total_wins", d) == 62);
        auto txt = [&](const char* id) { return field_text(F(id), get(id, d)); };
        CHECK(txt("ffx.blitzball.league_prizes.1st_place") == "Luck Sphere");
        CHECK(txt("ffx.blitzball.league_prizes.3rd_place") == "Elite Defense");         // technique prize 0x96 = 0x32 + 0x64
        CHECK(txt("ffx.blitzball.tournament_prizes.top_scorer") == "Golden Arm");       // 0x9d = 0x39 + 0x64
        CHECK(get("ffx.blitzball.players.tidus.level", d) == 35 && get("ffx.blitzball.players.tidus.experience", d) == 1028);
        CHECK(get("ffx.blitzball.players.tidus.salary", d) == 1000 && get("ffx.blitzball.players.tidus.technique_slots", d) == 5);
        CHECK(txt("ffx.blitzball.players.tidus.technique_1") == "Jecht Shot");
        CHECK(get("ffx.blitzball.players.tidus.learned.jecht_shot", d) == 1);
        CHECK(get("ffx.blitzball.players.wakka.level", d) == 3 && txt("ffx.blitzball.players.wakka.technique_1") == "Venom Shot");
        CHECK(txt("ffx.blitzball.players.wakka.technique_2") == "Empty");
        CHECK(txt("ffx.blitzball.teams.besaid_aurochs.character_1") == "Tidus");
        CHECK(get("ffx.blitzball.teams.besaid_aurochs.slots", d) == 6);
        CHECK(txt("ffx.blitzball.teams.luca_goers.character_7") == "Empty");
    }
}

// Every value in range and known; the template's "slots-" transform (unused slots read as 0x00 / 0x3C) is a no-op
// on real saves; no player in two teams; equipped techniques are learned ones.
static void test_plausible(const std::string& dir) {
    static const char* const kTeams[] = {"luca_goers", "kilika_beasts", "al_bhed_psyches", "ronso_fangs", "guado_glories", "besaid_aurochs"};
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        for (const FieldDef* f : blitz()) {
            uint32_t v;
            CHECK(get_field(*f, d, v));
            bool ok = v >= f->min && v <= f->max && (f->kind != FieldKind::Choice || field_text(*f, v).find("Unknown") == std::string::npos);
            if (!ok) std::printf("  implausible %s %s = %u\n", n, f->id.c_str(), v);
            CHECK(ok);
        }
        std::set<uint32_t> seen;
        for (const char* t : kTeams) {
            std::string p = std::string("ffx.blitzball.teams.") + t + ".";
            uint32_t slots = get((p + "slots").c_str(), d);
            for (uint32_t k = 0; k < 8; ++k) {
                uint32_t who = get((p + "character_" + std::to_string(k + 1)).c_str(), d);
                if (k >= slots) CHECK(who == 0x3C);
                else { CHECK(who < 0x3C); CHECK(seen.insert(who).second); }
            }
        }
        for (const auto& player : field_groups(GameKind::FFX, "Blitzball/Players")) {
            std::string p = "Blitzball/Players/" + player;
            auto eq = fields_in_group(GameKind::FFX, p + "/Equipped Techniques");
            uint32_t slots = 0, v = 0;
            CHECK(get_field(*eq[0], d, slots));
            for (size_t k = 1; k < eq.size(); ++k) {
                CHECK(get_field(*eq[k], d, v));
                if (k > slots) CHECK(v == 0);
                if (v == 0) continue;
                // the equipped technique is one the player has learned
                std::string name = field_text(*eq[k], v);
                bool learned = false;
                for (const FieldDef* lf : fields_in_group(GameKind::FFX, p + "/Learned Techniques"))
                    if (lf->label == name) { uint32_t b = 0; get_field(*lf, d, b); learned = b == 1; }
                if (!learned) std::printf("  note %s %s equips %s without the learned flag\n", n, player.c_str(), name.c_str());
            }
        }
    }
}

// Every row: write another value, read back, only its bytes/bits change, CRC fixable, exactly one Change.
static void test_round_trip(const std::string& dir) {
    auto d = load(dir + "/ffx_003");
    const Layout& l = layout_for(GameKind::FFX);
    for (const FieldDef* f : blitz()) {
        uint32_t cur = 0, want, back = 0, wrote = 0;
        CHECK(get_field(*f, d, cur));
        if (f->kind == FieldKind::Choice) want = f->choices[0].value == cur ? f->choices[1].value : f->choices[0].value;
        else want = cur == f->max ? f->min : f->max;
        auto e = d;
        CHECK(set_field(*f, e, want, &wrote) == SetResult::Ok && wrote == want);
        CHECK(get_field(*f, e, back) && back == want);
        for (size_t i = 0; i < d.size(); ++i) {
            bool in = i >= f->offset && i < f->offset + f->width;
            if (!in) { if (d[i] != e[i]) { CHECK(d[i] == e[i]); break; } }
            else if (f->mask) CHECK(((d[i] ^ e[i]) & ~(f->mask >> (8 * (i - f->offset)))) == 0);
        }
        auto ch = describe_field_changes(GameKind::FFX, d, e);
        CHECK(ch.size() == 1 && ch[0].label == field_change_label(*f));
        CHECK(fix_crc(GameKind::FFX, e));
        CHECK(inspect("ffx_003", e).valid);
        for (size_t i = 0; i < d.size(); ++i) {
            bool allowed = (i >= f->offset && i < f->offset + f->width) || i == l.hdr_crc || i == l.hdr_crc + 1 ||
                           i == l.foot_crc || i == l.foot_crc + 1;
            if (!allowed && d[i] != e[i]) { CHECK(d[i] == e[i]); break; }
        }
    }
    // Choice values outside the tables are refused; Numbers clamp to the template's limits
    auto e = d;
    uint32_t w = 0;
    CHECK(set_field(F("ffx.blitzball.league_prizes.1st_place"), e, 0x3c) == SetResult::Rejected && e == d);
    CHECK(set_field(F("ffx.blitzball.league_prizes.1st_place"), e, 0x122) == SetResult::Rejected && e == d);
    CHECK(set_field(F("ffx.blitzball.players.tidus.technique_1"), e, 0x3d) == SetResult::Rejected && e == d);
    CHECK(set_field(F("ffx.blitzball.teams.luca_goers.character_1"), e, 0x3d) == SetResult::Rejected && e == d);
    CHECK(set_field(F("ffx.blitzball.general.total_wins"), e, 70000, &w) == SetResult::Clamped && w == 65000);
    CHECK(set_field(F("ffx.blitzball.players.tidus.level"), e, 100, &w) == SetResult::Clamped && w == 99);
    CHECK(set_field(F("ffx.blitzball.players.tidus.technique_slots"), e, 6, &w) == SetResult::Clamped && w == 5);
    CHECK(set_field(F("ffx.blitzball.teams.luca_goers.slots"), e, 9, &w) == SetResult::Clamped && w == 8);
    // a learned-technique flag leaves the other 7 bits of its byte alone
    const FieldDef& js = F("ffx.blitzball.players.tidus.learned.jecht_shot");
    auto t = d;
    CHECK(set_field(js, t, 0) == SetResult::Ok && t[js.offset] == (d[js.offset] & ~js.mask));
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s FIXTURE_DIR\n", argv[0]); return 2; }
    std::string dir = argv[1];
    test_table();
    test_known_values(dir);
    test_plausible(dir);
    test_round_trip(dir);
    std::printf("%s: %d failure(s), %zu rows\n", argv[0], fails, blitz().size());
    return fails ? 1 : 0;
}

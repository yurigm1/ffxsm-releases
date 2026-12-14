// SPDX-License-Identifier: MIT
// The pending-changes list for Sphere Grid edits (GitHub issue #1): the owner's scenarios on the fixtures.
// Usage: test_grid_changes FIXTURE_DIR
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/fields.h"
#include "ffxsm/grid.h"
#include "ffsm/history.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffsm;
using namespace ffxsm;

static const char* const kSaves[] = {"ffx_001", "ffx_002", "ffx_003", "ffx_004"};

static Grid grid_of(const std::vector<uint8_t>& d) {
    Grid g;
    CHECK(read_grid(d, g));
    return g;
}
static std::vector<uint8_t> written(const std::vector<uint8_t>& orig, const Grid& g) {
    auto d = orig;
    CHECK(write_grid(d, g));
    CHECK(fix_crc(GameKind::FFX, d));
    return d;
}
static bool starts(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
static bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
static void dump(const char* what, const std::vector<Change>& ch) {
    std::printf("-- %s (%zu rows)\n", what, ch.size());
    for (const auto& c : ch) std::printf("   %s\n", format_change(c).c_str());
}
// Every row of the list is a Sphere Grid row: no derived total, no clamped HP/MP, no learned ability noise.
static bool only_grid_rows(const std::vector<Change>& ch) {
    for (const auto& c : ch)
        if (!starts(c.label, "Sphere Grid")) return false;
    return !ch.empty();
}
static int active_count(const Grid& g, int c) {
    int n = 0;
    for (const Node& x : g.nodes) n += x.is_active(c);
    return n;
}
// The history line format must survive a format/parse round trip.
static void check_history(const std::vector<Change>& ch) {
    HistoryRecord r;
    r.action = "write";
    for (const auto& c : ch) r.changes.push_back(format_change(c));
    HistoryRecord back;
    CHECK(parse_history(format_history(r), back) && back.changes == r.changes);
    for (const auto& line : r.changes) CHECK(line.find('\n') == std::string::npos && !line.empty());
}

// Sphere Grid > Activate nodes > Tidus / HP: one row saying how many nodes of which type.
static void test_activate_tidus_hp(const std::string& name, const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    Grid g = g0;
    grid_activate(g, 0, {false, true, 1u << static_cast<int>(Stat::HP)});
    const int added = active_count(g, 0) - active_count(g0, 0);
    if (added == 0) return;  // every HP node already active on this save
    auto d = written(orig, g);
    auto ch = describe_changes(GameKind::FFX, orig, d);
    if (name == "ffx_001") dump("activate Tidus HP", ch);
    CHECK(only_grid_rows(ch));
    CHECK(ch.size() == 1);
    if (ch.size() != 1) return;
    CHECK(ch[0].label == "Sphere Grid nodes (Tidus)");
    CHECK(ch[0].before == std::to_string(active_count(g0, 0)));
    CHECK(starts(ch[0].after, std::to_string(active_count(g, 0)) + " (+" + std::to_string(added) + " activated: HP +"));
    // the breakdown names the HP node types and their counts add up
    int counted = 0;
    for (const char* t : {"HP +300 x", "HP +200 x"}) {
        size_t p = ch[0].after.find(t);
        if (p != std::string::npos) counted += std::stoi(ch[0].after.substr(p + 9));
    }
    CHECK(counted == added);
    check_history(ch);
}

// Activate nodes > Auron / All > Clear: one Auron row; none of the recomputed stats (or the clamped HP/MP).
static void test_clear_auron(const std::string& name, const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    Grid g = g0;
    grid_clear(g, 2, {});
    const int before = active_count(g0, 2);
    CHECK(before > 0);
    auto d = written(orig, g);
    // the sync really did change the totals (otherwise the test means nothing)
    CHECK(describe_field_changes(GameKind::FFX, orig, d).size() > 3);
    auto ch = describe_changes(GameKind::FFX, orig, d);
    if (name == "ffx_001") dump("clear Auron", ch);
    CHECK(only_grid_rows(ch));
    CHECK(ch.size() == 1 && ch[0].label == "Sphere Grid nodes (Auron)" && ch[0].before == std::to_string(before) &&
          starts(ch[0].after, "0 (" + std::to_string(before) + " cleared: "));
    check_history(ch);
}

// Unlock all: rows per (lock level > Empty Node) with counts, plus the total.
static void test_unlock_all(const std::string& name, const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    Grid g = g0;
    grid_unlock_all(g);
    int locks[5] = {};
    for (int i = 0; i < g0.node_count; ++i)
        if (node_type_info(g0.nodes[i].type)->category == NodeCategory::Lock) ++locks[node_type_info(g0.nodes[i].type)->lock_level];
    const int total = locks[1] + locks[2] + locks[3] + locks[4];
    int kinds = 0;
    for (int l = 1; l <= 4; ++l) kinds += locks[l] > 0;
    if (total == 0) return;
    auto d = written(orig, g);
    auto ch = describe_changes(GameKind::FFX, orig, d);
    if (name == "ffx_001") dump("unlock all", ch);
    CHECK(only_grid_rows(ch));
    CHECK(ch.size() == static_cast<size_t>(kinds + (kinds > 1)));
    if (kinds > 1) CHECK(!ch.empty() && format_change(ch[0]) == "Sphere Grid (node types changed): 0 > " + std::to_string(total));
    for (int l = 1; l <= 4; ++l) {
        if (!locks[l]) continue;
        const std::string want = "Sphere Grid locks removed (x" + std::to_string(locks[l]) + "): Lv. " + std::to_string(l) +
                                 " Lock > Empty Node";
        bool found = false;
        for (const auto& c : ch) found = found || format_change(c) == want;
        CHECK(found);
    }
    // most frequent first
    for (size_t i = 1 + (kinds > 1); i < ch.size(); ++i)
        CHECK(std::stoi(ch[i].label.substr(ch[i].label.find("(x") + 2)) <= std::stoi(ch[i - 1].label.substr(ch[i - 1].label.find("(x") + 2)));
    check_history(ch);
}

// Activate nodes > All / Strength: one row per character with a count and the Strength types.
static void test_activate_all_strength(const std::string& name, const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    Grid g = g0;
    grid_activate(g, -1, {false, true, 1u << static_cast<int>(Stat::Strength)});
    auto d = written(orig, g);
    auto ch = describe_changes(GameKind::FFX, orig, d);
    if (name == "ffx_001") dump("activate all Strength (all characters)", ch);
    CHECK(only_grid_rows(ch));
    size_t rows = 0;
    for (int c = 0; c < kGridCharacters; ++c) {
        const int added = active_count(g, c) - active_count(g0, c);
        if (!added) continue;
        ++rows;
        bool found = false;
        for (const auto& x : ch) {
            if (x.label != std::string("Sphere Grid nodes (") + grid_character_name(c) + ")") continue;
            found = true;
            CHECK(starts(x.after, std::to_string(active_count(g, c)) + " (+" + std::to_string(added) + " activated: Strength +"));
            CHECK(!has(x.after, "cleared"));
        }
        CHECK(found);
    }
    CHECK(rows > 1 && ch.size() == rows);
    // one character only (Tidus): exactly one row
    g = g0;
    grid_activate(g, 0, {false, true, 1u << static_cast<int>(Stat::Strength)});
    if (active_count(g, 0) != active_count(g0, 0)) {
        auto ch1 = describe_changes(GameKind::FFX, orig, written(orig, g));
        CHECK(ch1.size() == 1 && ch1[0].label == "Sphere Grid nodes (Tidus)");
    }
    check_history(ch);
}

// Many kinds of type change (randomizer): capped rows with an "N more kinds" row; activation rows stay readable.
static void test_randomize_cap(const std::vector<uint8_t>& orig) {
    Grid g = grid_of(orig);
    grid_randomize(g, 7);
    auto ch = describe_grid_changes(orig, written(orig, g));
    dump("randomize", ch);
    size_t type_rows = 0;
    bool more = false;
    for (const auto& c : ch) {
        if (starts(c.label, "Sphere Grid node type") || starts(c.label, "Sphere Grid locks removed")) ++type_rows;
        more = more || (has(c.label, "more kinds)") && c.before == "various");
    }
    CHECK(type_rows == kGridTypeRows && more);
    CHECK(!ch.empty() && ch[0].label == "Sphere Grid (node types changed)");
}

// Direct edits still show: a base stat, current HP set by hand, an inconsistent total; and with a grid change too.
static void test_direct_edits(const std::vector<uint8_t>& orig) {
    auto e = orig;
    uint32_t base = get("ffx.party.auron.base_strength", orig);
    CHECK(set_field(F("ffx.party.auron.base_strength"), e, base + 5) == SetResult::Ok);
    auto ch = describe_changes(GameKind::FFX, orig, e);
    CHECK(ch.size() == 1 && ch[0].label == "Base Strength (Party/Auron)");
    // current HP lowered by hand (no grid change): shown
    auto h = orig;
    CHECK(set_field(F("ffx.party.tidus.hp"), h, 1) == SetResult::Ok);
    ch = describe_changes(GameKind::FFX, orig, h);
    CHECK(ch.size() == 1 && ch[0].label == "HP (Party/Tidus)");
    // a total set to a value the game would not compute: shown (a real, if useless, difference)
    auto t = orig;
    CHECK(set_field(F("ffx.party.tidus.max_hp"), t, 12345) == SetResult::Ok);
    ch = describe_changes(GameKind::FFX, orig, t);
    CHECK(ch.size() == 1 && ch[0].label == "Max HP (Party/Tidus)");
    // base edit + grid clear in one diff: base row + grid row, no recomputed totals
    Grid g = grid_of(e);
    grid_clear(g, 2, {});
    CHECK(write_grid(e, g));
    ch = describe_changes(GameKind::FFX, orig, e);
    dump("base edit + clear Auron", ch);
    CHECK(ch.size() == 2 && ch[0].label == "Base Strength (Party/Auron)" && ch[1].label == "Sphere Grid nodes (Auron)");
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_grid_changes FIXTURE_DIR\n"); return 2; }
    const std::string dir = argv[1];
    std::vector<uint8_t> first;
    for (const char* name : kSaves) {
        auto d = load(dir + "/" + name);
        CHECK(d.size() == layout_for(GameKind::FFX).file_size);
        if (d.size() != layout_for(GameKind::FFX).file_size) continue;
        if (first.empty()) first = d;
        test_activate_tidus_hp(name, d);
        test_clear_auron(name, d);
        test_unlock_all(name, d);
        test_activate_all_strength(name, d);
    }
    if (!first.empty()) {
        test_randomize_cap(first);
        test_direct_edits(first);
    }
    std::printf("%s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}

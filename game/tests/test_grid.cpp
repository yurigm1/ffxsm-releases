// SPDX-License-Identifier: MIT
// Sphere Grid tests (game/include/ffxsm/grid.h). Usage: test_grid FIXTURE_DIR
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/grid.h"
#include "ffxsm/save.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static constexpr size_t kNodesOff = 0x222C + 8, kPosOff = 0x312C + 8, kVerOff = 0x3D4D + 8;
static constexpr size_t kPartyOff = 0x560C + 8, kRec = 0x94;
static const char* const kSaves[] = {"ffx_001", "ffx_002", "ffx_003", "ffx_004"};
static const char* const kSlugs[] = {"tidus", "yuna", "auron", "kimahri", "wakka", "lulu", "rikku"};

static Grid grid_of(const std::vector<uint8_t>& d) {
    Grid g;
    CHECK(read_grid(d, g));
    return g;
}
static std::vector<uint8_t> types_in_range(const Grid& g) {
    std::vector<uint8_t> v;
    for (int i = 0; i < g.node_count; ++i) v.push_back(g.nodes[i].type);
    return v;
}
static std::map<uint8_t, int> count_types(const Grid& g, NodeCategory cat) {
    std::map<uint8_t, int> m;
    for (int i = 0; i < g.node_count; ++i)
        if (node_type_info(g.nodes[i].type)->category == cat) ++m[g.nodes[i].type];
    return m;
}
static bool has_ability(const std::vector<uint8_t>& d, int c, int bit) {
    return d[kPartyOff + c * kRec + 0x3E + bit / 8] >> (bit % 8) & 1;
}
static uint64_t fnv(const std::vector<uint8_t>& v) {
    uint64_t h = 1469598103934665603ULL;
    for (uint8_t b : v) h = (h ^ b) * 1099511628211ULL;
    return h;
}
// Bytes outside the grid table, positions, version byte and the 7 party records must never change.
static bool only_grid_bytes_differ(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] == b[i]) continue;
        bool ok = (i >= kNodesOff && i < kNodesOff + 2 * kGridSlots) || (i >= kPosOff && i < kPosOff + 14) || i == kVerOff ||
                  (i >= kPartyOff && i < kPartyOff + 7 * kRec);
        if (!ok) return false;
    }
    return true;
}

static void test_table() {
    const auto& t = node_types();
    CHECK(t.size() == kMaxNodeType + 1u);
    int counts[4] = {};
    for (size_t i = 0; i < t.size(); ++i) {
        CHECK(t[i].id == i && t[i].name && *t[i].name);
        CHECK(node_type_info(static_cast<uint8_t>(i)) == &t[i] || node_type_info(static_cast<uint8_t>(i))->id == i);
        ++counts[static_cast<int>(t[i].category)];
        if (t[i].category == NodeCategory::Stat) CHECK(t[i].stat != Stat::None && t[i].amount > 0 && t[i].ability < 0);
        if (t[i].category == NodeCategory::Ability) CHECK(t[i].ability >= 0 && t[i].ability < 0x60 && t[i].stat == Stat::None);
        if (t[i].category == NodeCategory::Lock) CHECK(t[i].lock_level >= 1 && t[i].lock_level <= 4);
        for (size_t j = 0; j < i; ++j)
            if (t[i].ability >= 0) CHECK(t[i].ability != t[j].ability);  // one node type per ability
    }
    CHECK(counts[0] == 4 && counts[1] == 1 && counts[2] == 37 && counts[3] == 85);
    CHECK(node_type_info(0x7F) == nullptr && node_type_info(0xFF) == nullptr);
    CHECK(node_type_name(0x00) == "Lv. 3 Lock" && node_type_name(0x05) == "Strength +4" && node_type_name(0x7F) == "Unknown (0x7F)");
    CHECK(node_type_name(0x09) == "Defense +4" && node_type_name(0x36) == "Armor Break" && node_type_name(0x7E) == "Quick Pockets");
    CHECK(best_stat_type(Stat::Strength) == 0x05 && best_stat_type(Stat::HP) == 0x23 && best_stat_type(Stat::MP) == 0x24);
    CHECK(best_stat_type(Stat::Luck) == 0x19 && best_stat_type(Stat::Accuracy) == 0x21);
    CHECK(node_type_info(0x23)->amount == 300 && node_type_info(0x26)->amount == 10 && node_type_info(0x41)->ability == 0x1B);  // Aim
    CHECK(!node_activatable(0x00) && !node_activatable(0x01) && !node_activatable(0x29) && node_activatable(0x02) && node_activatable(0x7E));
    CHECK(!node_activatable(0x7F));
    CHECK(std::string(grid_character_name(6)) == "Rikku" && std::string(grid_character_name(7)).empty());
    CHECK(std::string(stat_name(Stat::MagicDefense)) == "Magic Defense");
}

static void test_layout(const std::string& name, const std::vector<uint8_t>& d) {
    Grid g = grid_of(d);
    CHECK(grid_valid(g));
    CHECK(g.version == GridVersion::Standard && g.node_count == kStandardGridNodes);
    for (int i = 0; i < kGridSlots; ++i) {
        const Node& n = g.nodes[i];
        CHECK(n.index == i && !(n.active & 0x80));
        if (i >= kStandardGridNodes) CHECK(n.type == 0 && n.active == 0);  // unused slots
        else CHECK(n.type <= kMaxNodeType);
        if (!node_activatable(n.type)) CHECK((n.active & kActiveMask) == 0);  // the game never activates locks/empty
    }
    CHECK(g.nodes[840].type == 0x28 && g.nodes[841].type == 0x27);  // same locks in every fixture
    if (name == "ffx_001") CHECK((g.positions == std::array<uint16_t, 7>{115, 60, 314, 801, 115, 795, 121}));
    if (name == "ffx_003") CHECK((g.positions == std::array<uint16_t, 7>{454, 165, 314, 801, 454, 795, 454}));
    // round trip, with and without the record sync: not a single byte changes
    std::vector<uint8_t> w = d;
    CHECK(write_grid(w, g) && w == d);
    CHECK(write_grid(w, g, false) && w == d);
}

// The model behind the record sync: total = min(cap, base + activated stat nodes) and learned grid abilities =
// activated ability nodes. Tolerance: 0 (every stat of every character of every fixture matches exactly).
static void test_stat_model(const std::string& name, const std::vector<uint8_t>& d, int& checked, int& mismatched) {
    Grid g = grid_of(d);
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock base{}, total{};
        CHECK(record_base_stats(d, c, base) && record_total_stats(d, c, total));
        StatBlock pred = predicted_totals(base, grid_stat_bonus(g, c));
        // same bytes as the field engine's derived totals
        CHECK(total[0] == get((std::string("ffx.party.") + kSlugs[c] + ".max_hp").c_str(), d));
        CHECK(total[2] == get((std::string("ffx.party.") + kSlugs[c] + ".strength").c_str(), d));
        for (int k = 0; k < kStatCount; ++k) {
            ++checked;
            if (pred[k] != total[k]) {
                ++mismatched;
                std::printf("stat model: %s %s %s stored %u predicted %u\n", name.c_str(), grid_character_name(c),
                            stat_name(static_cast<Stat>(k)), total[k], pred[k]);
            }
        }
        for (const auto& t : node_types()) {
            if (t.ability < 0) continue;
            bool act = false;
            for (int i = 0; i < g.node_count; ++i) act = act || (g.nodes[i].type == t.id && g.nodes[i].is_active(c));
            CHECK(act == has_ability(d, c, t.ability));
        }
    }
}

static void test_edits(const std::vector<uint8_t>& orig) {
    Grid g = grid_of(orig);
    // an inactive stat node changes type: exactly one byte of the file changes
    int idle = -1;
    for (int i = 0; i < g.node_count && idle < 0; ++i)
        if (node_activatable(g.nodes[i].type) && !(g.nodes[i].active & kActiveMask)) idle = i;
    CHECK(idle >= 0);
    std::vector<uint8_t> d = orig;
    CHECK(set_node_type(g, idle, 0x05));
    CHECK(write_grid(d, g));
    int diff = 0;
    for (size_t i = 0; i < d.size(); ++i) diff += d[i] != orig[i];
    CHECK(diff == (orig[kNodesOff + 2 * idle] == 0x05 ? 0 : 1) && d[kNodesOff + 2 * idle] == 0x05);
    Grid back = grid_of(d);
    CHECK(back.nodes[idle].type == 0x05);

    // Lulu (5) activates it: her flag bit and her derived Strength change (+4, under the cap), nobody else's record
    StatBlock before{}, after{};
    CHECK(record_total_stats(d, 5, before));
    std::vector<uint8_t> pre = d;
    CHECK(set_node_active(g, idle, 5, true) && g.nodes[idle].is_active(5));
    CHECK(write_grid(d, g));
    CHECK(record_total_stats(d, 5, after));
    CHECK(after[2] == std::min<uint32_t>(255, before[2] + 4));
    CHECK(d[kNodesOff + 2 * idle + 1] == (pre[kNodesOff + 2 * idle + 1] | 0x20));
    for (size_t i = 0; i < d.size(); ++i)
        if (d[i] != pre[i]) CHECK(i == kNodesOff + 2 * idle + 1 || (i >= kPartyOff + 5 * kRec && i < kPartyOff + 6 * kRec));
    // and back: the original totals return
    CHECK(set_node_active(g, idle, 5, false));
    CHECK(write_grid(d, g) && d == pre);

    // positions and version: only their bytes; neighbouring option bits of the version byte stay
    d = orig;
    g = grid_of(d);
    CHECK(set_position(g, 0, 12));
    set_grid_version(g, GridVersion::Expert);
    CHECK(write_grid(d, g));
    CHECK(d[kPosOff] == 12 && d[kPosOff + 1] == 0 && d[kVerOff] == (orig[kVerOff] | 0x80));
    CHECK(only_grid_bytes_differ(orig, d));
    Grid e = grid_of(d);
    CHECK(e.version == GridVersion::Expert && e.positions[0] == 12);
    CHECK(fix_crc(GameKind::FFX, d) && inspect("ffx_001", d).valid);

    // rejected edits change nothing
    g = grid_of(orig);
    Grid copy = g;
    CHECK(!set_node_type(g, kStandardGridNodes, 0x05) && !set_node_type(g, -1, 0x05) && !set_node_type(g, 0, 0x7F));
    CHECK(!set_node_active(g, 840, 0, true));  // a lock
    CHECK(!set_node_active(g, 0, 7, true) && !set_node_active(g, kStandardGridNodes, 0, true));
    CHECK(!set_position(g, 0, kStandardGridNodes) && !set_position(g, 7, 1));
    CHECK(diff_grids(copy, g).empty());
    // a lock or empty type removes the activation bits
    int act = -1;
    for (int i = 0; i < g.node_count && act < 0; ++i)
        if (g.nodes[i].active & kActiveMask) act = i;
    CHECK(act >= 0 && set_node_type(g, act, 0x01) && (g.nodes[act].active & kActiveMask) == 0);
    // an invalid grid is not written
    Grid bad = grid_of(orig);
    bad.nodes[3].type = 0x80;
    d = orig;
    CHECK(!write_grid(d, bad) && d == orig);
    bad = grid_of(orig);
    bad.nodes.pop_back();
    CHECK(!write_grid(d, bad) && d == orig);
    std::vector<uint8_t> small(100);
    Grid none;
    CHECK(!read_grid(small, none) && !write_grid(small, grid_of(orig)));
    CHECK(describe_grid_changes(small, orig).empty());
}

static void test_tools(const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    auto beyond_untouched = [&](const Grid& g) {
        for (int i = g0.node_count; i < kGridSlots; ++i)
            if (g.nodes[i].type != g0.nodes[i].type || g.nodes[i].active != g0.nodes[i].active) return false;
        return true;
    };
    auto all_valid = [](const Grid& g) { return grid_valid(g); };

    // max stats, with Luck
    Grid g = g0;
    grid_max_stats(g, true);
    CHECK(all_valid(g) && beyond_untouched(g));
    int stat_nodes0 = 0, stat_nodes = 0, luck0 = 0, luck = 0;
    for (int i = 0; i < g.node_count; ++i) {
        const NodeTypeInfo* a = node_type_info(g0.nodes[i].type);
        const NodeTypeInfo* b = node_type_info(g.nodes[i].type);
        if (a->category != NodeCategory::Stat) CHECK(a == b && g.nodes[i].active == g0.nodes[i].active);
        else {
            ++stat_nodes0;
            CHECK(b->category == NodeCategory::Stat && b->stat == a->stat && b->id == best_stat_type(a->stat));
            CHECK(g.nodes[i].active == g0.nodes[i].active);
        }
        stat_nodes += b->category == NodeCategory::Stat;
        luck0 += a->stat == Stat::Luck;
        luck += b->stat == Stat::Luck;
    }
    CHECK(stat_nodes == stat_nodes0 && luck == luck0 && luck > 0);
    Grid again = g;
    grid_max_stats(again, true);
    CHECK(diff_grids(g, again).empty());  // idempotent
    // the totals follow (write syncs them)
    std::vector<uint8_t> d = orig;
    CHECK(write_grid(d, g) && only_grid_bytes_differ(orig, d));
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock base{}, tot{}, old{};
        record_base_stats(d, c, base);
        record_total_stats(d, c, tot);
        record_total_stats(orig, c, old);
        CHECK(tot == predicted_totals(base, grid_stat_bonus(g, c)));
        for (int k = 0; k < kStatCount; ++k) CHECK(tot[k] >= old[k]);
    }
    CHECK(fix_crc(GameKind::FFX, d) && inspect("ffx_001", d).valid);

    // max stats, without Luck
    g = g0;
    grid_max_stats(g, false);
    CHECK(all_valid(g) && beyond_untouched(g));
    int stat_after = 0;
    for (int i = 0; i < g.node_count; ++i) {
        const NodeTypeInfo* b = node_type_info(g.nodes[i].type);
        if (b->category == NodeCategory::Stat) {
            ++stat_after;
            CHECK(b->stat != Stat::Luck && b->id == best_stat_type(b->stat));
        }
    }
    CHECK(stat_after == stat_nodes0);
    again = g;
    grid_max_stats(again, false);
    CHECK(diff_grids(g, again).empty());

    // activate all / reset
    for (int c = 0; c < kGridCharacters; ++c) {
        g = g0;
        grid_activate_all(g, c);
        CHECK(beyond_untouched(g));
        for (int i = 0; i < g.node_count; ++i) {
            CHECK(g.nodes[i].is_active(c) == node_activatable(g.nodes[i].type));
            CHECK((g.nodes[i].active & ~(1u << c)) == (g0.nodes[i].active & ~(1u << c)));  // others untouched
        }
        again = g;
        grid_activate_all(again, c);
        CHECK(diff_grids(g, again).empty());
        d = orig;
        CHECK(write_grid(d, g) && only_grid_bytes_differ(orig, d));
        for (const auto& t : node_types())  // every grid ability of the grid is learned
            if (t.ability >= 0 && count_types(g0, NodeCategory::Ability).count(t.id)) CHECK(has_ability(d, c, t.ability));
        StatBlock base{}, tot{};
        record_base_stats(d, c, base);
        record_total_stats(d, c, tot);
        CHECK(tot == predicted_totals(base, grid_stat_bonus(g, c)));
        CHECK(tot[2] == 255 && tot[0] == 9999 && tot[1] == 999);  // the full grid caps every stat

        grid_reset_character(g, c);
        for (const Node& n : g.nodes) CHECK(!n.is_active(c));
        d = orig;
        CHECK(write_grid(d, g));
        record_base_stats(d, c, base);
        record_total_stats(d, c, tot);
        CHECK(tot == predicted_totals(base, StatBlock{}));
        for (const auto& t : node_types())
            if (t.ability >= 0) CHECK(!has_ability(d, c, t.ability));
        CHECK(d[kPartyOff + c * kRec + 0x3E] & 1);  // Attack (not a grid ability) stays
    }

    // unlock all
    g = g0;
    grid_unlock_all(g);
    CHECK(count_types(g, NodeCategory::Lock).empty() && beyond_untouched(g));
    int locks0 = 0;
    for (auto& kv : count_types(g0, NodeCategory::Lock)) locks0 += kv.second;
    CHECK(locks0 > 0 && count_types(g, NodeCategory::Empty)[0x01] == count_types(g0, NodeCategory::Empty)[0x01] + locks0);

    // randomizer, default options: same multiset per category, locks and empty nodes stay, activation per node stays
    RandomizeOptions def;
    Grid r1 = g0, r2 = g0, r3 = g0;
    grid_randomize(r1, 12345, def);
    grid_randomize(r2, 12345, def);
    grid_randomize(r3, 12346, def);
    CHECK(diff_grids(r1, r2).empty() && types_in_range(r1) == types_in_range(r2));
    CHECK(types_in_range(r1) != types_in_range(r3));
    CHECK(diff_grids(g0, r1).types_changed > 100);
    CHECK(all_valid(r1) && beyond_untouched(r1));
    for (NodeCategory cat : {NodeCategory::Stat, NodeCategory::Ability, NodeCategory::Lock, NodeCategory::Empty})
        CHECK(count_types(r1, cat) == count_types(g0, cat));
    for (int i = 0; i < g0.node_count; ++i) {
        NodeCategory a = node_type_info(g0.nodes[i].type)->category, b = node_type_info(r1.nodes[i].type)->category;
        CHECK(a == b && r1.nodes[i].active == g0.nodes[i].active);
    }
    std::printf("randomize summary: %s\n", grid_diff_summary(diff_grids(g0, r1)).c_str());

    // keep_counts off: every node draws from its own category
    RandomizeOptions draw;
    draw.keep_counts = false;
    draw.keys = true;
    Grid r4 = g0;
    grid_randomize(r4, 7, draw);
    CHECK(all_valid(r4) && beyond_untouched(r4));
    for (int i = 0; i < g0.node_count; ++i)
        CHECK(node_type_info(g0.nodes[i].type)->category == node_type_info(r4.nodes[i].type)->category);

    // mixed pool with empty nodes and locks: the overall multiset stays, non-activatable nodes have no bits
    RandomizeOptions mix;
    mix.empty = mix.keys = mix.mix_categories = true;
    mix.keep_lock_positions = false;
    Grid r5 = g0;
    grid_randomize(r5, 99, mix);
    CHECK(all_valid(r5) && beyond_untouched(r5));
    auto sorted = [](std::vector<uint8_t> v) { std::sort(v.begin(), v.end()); return v; };
    CHECK(sorted(types_in_range(r5)) == sorted(types_in_range(g0)));
    bool moved_lock = false;
    for (int i = 0; i < g0.node_count; ++i) {
        if (!node_activatable(r5.nodes[i].type)) CHECK((r5.nodes[i].active & kActiveMask) == 0);
        moved_lock = moved_lock || (node_type_info(r5.nodes[i].type)->category == NodeCategory::Lock &&
                                    node_type_info(g0.nodes[i].type)->category != NodeCategory::Lock);
    }
    CHECK(moved_lock);
    // keep_lock_positions with keys: the locks stay where they are, only their levels move
    mix.keep_lock_positions = true;
    Grid r6 = g0;
    grid_randomize(r6, 99, mix);
    for (int i = 0; i < g0.node_count; ++i)
        CHECK((node_type_info(g0.nodes[i].type)->category == NodeCategory::Lock) ==
              (node_type_info(r6.nodes[i].type)->category == NodeCategory::Lock));
    CHECK(count_types(r6, NodeCategory::Lock) == count_types(g0, NodeCategory::Lock));
    // nothing selected: no change
    RandomizeOptions nothing;
    nothing.stats = nothing.abilities = false;
    Grid r7 = g0;
    grid_randomize(r7, 5, nothing);
    CHECK(diff_grids(g0, r7).empty());

    // writing a randomized grid: only grid bytes and records change, CRC fixable, changes described
    d = orig;
    CHECK(write_grid(d, r1) && only_grid_bytes_differ(orig, d));
    CHECK(fix_crc(GameKind::FFX, d) && inspect("ffx_001", d).valid);
    auto ch = describe_grid_changes(orig, d);
    CHECK(!ch.empty() && ch[0].label == "Sphere Grid (node types changed)" && ch[0].after == std::to_string(diff_grids(g0, r1).types_changed));
    auto all = describe_changes(GameKind::FFX, orig, d);
    bool found = false;
    for (const auto& c : all) found = found || c.label == "Sphere Grid (node types changed)";
    CHECK(found);

    g = g0;
    grid_activate_all(g, 5);
    d = orig;
    CHECK(write_grid(d, g));
    GridDiff gd = diff_grids(g0, g);
    CHECK(gd.types_changed == 0 && gd.active_after[5] > gd.active_before[5] && gd.active_after[0] == gd.active_before[0]);
    std::string sum = grid_diff_summary(gd);
    CHECK(sum.find("Lulu " + std::to_string(gd.active_before[5]) + " > " + std::to_string(gd.active_after[5]) + " nodes") != std::string::npos);
    ch = describe_grid_changes(orig, d);
    CHECK(ch.size() == 1 && ch[0].label == "Sphere Grid nodes (Lulu)");
    CHECK(grid_diff_summary(diff_grids(g0, g0)) == "Sphere Grid: no change");
}

static int active_bits(const Grid& g) {
    int n = 0;
    for (int i = 0; i < g.node_count; ++i)
        for (int c = 0; c < kGridCharacters; ++c) n += g.nodes[i].is_active(c);
    return n;
}

// keep_active on grid_max_stats: true keeps every bit (stat stays stat), false clears exactly the changed nodes.
static void test_keep_active(const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    Grid on = g0, off = g0;
    grid_max_stats(on, true, true);
    grid_max_stats(off, true, false);
    CHECK(types_in_range(on) == types_in_range(off));
    int changed_active = 0;
    for (int i = 0; i < g0.node_count; ++i) {
        CHECK(on.nodes[i].active == g0.nodes[i].active);
        bool changed = g0.nodes[i].type != off.nodes[i].type;
        CHECK(off.nodes[i].active == (changed ? (g0.nodes[i].active & 0x80) : g0.nodes[i].active));
        changed_active += changed && (g0.nodes[i].active & kActiveMask);
    }
    CHECK(changed_active > 0);  // the test means something
    // idempotent with keep_active false too (nothing changes the second time, so no more bits go)
    Grid again = off;
    grid_max_stats(again, true, false);
    CHECK(diff_grids(off, again).empty());
}

static void test_filters(const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    auto beyond_untouched = [&](const Grid& g) {
        for (int i = g0.node_count; i < kGridSlots; ++i)
            if (g.nodes[i].type != g0.nodes[i].type || g.nodes[i].active != g0.nodes[i].active) return false;
        return true;
    };
    const int str = static_cast<int>(Stat::Strength);
    // only Strength nodes, Tidus
    Grid g = g0;
    ActivationFilter only_str{false, true, static_cast<uint16_t>(1u << str)};
    grid_activate(g, 0, only_str);
    CHECK(beyond_untouched(g) && types_in_range(g) == types_in_range(g0));
    for (int i = 0; i < g.node_count; ++i) {
        const NodeTypeInfo* t = node_type_info(g.nodes[i].type);
        bool is_str = t->category == NodeCategory::Stat && t->stat == Stat::Strength;
        if (is_str) CHECK(g.nodes[i].is_active(0));
        else CHECK(g.nodes[i].active == g0.nodes[i].active);
        CHECK((g.nodes[i].active & 0xFE) == (g0.nodes[i].active & 0xFE));
    }
    Grid again = g;
    grid_activate(again, 0, only_str);
    CHECK(diff_grids(g, again).empty());
    // all abilities, every character
    g = g0;
    ActivationFilter abil{true, false, 0};
    grid_activate(g, -1, abil);
    for (int i = 0; i < g.node_count; ++i) {
        NodeCategory cat = node_type_info(g.nodes[i].type)->category;
        if (cat == NodeCategory::Ability) CHECK((g.nodes[i].active & kActiveMask) == kActiveMask);
        else CHECK(g.nodes[i].active == g0.nodes[i].active);
    }
    std::vector<uint8_t> d = orig;
    CHECK(write_grid(d, g) && only_grid_bytes_differ(orig, d));
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock tot{}, old{};
        record_total_stats(d, c, tot);
        record_total_stats(orig, c, old);
        CHECK(tot == old);  // no stat node touched
        for (const auto& t : node_types())
            if (t.ability >= 0 && count_types(g0, NodeCategory::Ability).count(t.id)) CHECK(has_ability(d, c, t.ability));
    }
    // clear abilities of everyone: stat bits stay, no ability bit is left
    grid_clear(g, -1, abil);
    for (int i = 0; i < g.node_count; ++i) {
        NodeCategory cat = node_type_info(g.nodes[i].type)->category;
        if (cat == NodeCategory::Ability) CHECK((g.nodes[i].active & kActiveMask) == 0);
        else CHECK(g.nodes[i].active == g0.nodes[i].active);
    }
    again = g;
    grid_clear(again, -1, abil);
    CHECK(diff_grids(g, again).empty());
    // default filter = grid_activate_all / clear = reset (for real nodes)
    for (int c = 0; c < kGridCharacters; ++c) {
        Grid a = g0, b = g0;
        grid_activate(a, c, ActivationFilter{});
        grid_activate_all(b, c);
        CHECK(types_in_range(a) == types_in_range(b) && diff_grids(a, b).empty());
        for (int i = 0; i < g0.node_count; ++i) CHECK(a.nodes[i].active == b.nodes[i].active);
        grid_clear(a, c, ActivationFilter{});
        grid_reset_character(b, c);
        for (int i = 0; i < g0.node_count; ++i) CHECK(a.nodes[i].active == b.nodes[i].active);
    }
    // stats only, Luck excluded: Luck nodes untouched; empty mask = nothing
    g = g0;
    ActivationFilter no_luck{false, true, static_cast<uint16_t>(0x3FF & ~(1u << static_cast<int>(Stat::Luck)))};
    grid_activate(g, 3, no_luck);
    for (int i = 0; i < g.node_count; ++i) {
        const NodeTypeInfo* t = node_type_info(g.nodes[i].type);
        if (t->category == NodeCategory::Stat && t->stat != Stat::Luck) CHECK(g.nodes[i].is_active(3));
        else CHECK(g.nodes[i].active == g0.nodes[i].active);
    }
    g = g0;
    grid_activate(g, -1, ActivationFilter{false, true, 0});
    grid_activate(g, 7, ActivationFilter{});
    grid_activate(g, -2, ActivationFilter{});
    grid_clear(g, 9, ActivationFilter{});
    for (int i = 0; i < kGridSlots; ++i) CHECK(g.nodes[i].active == g0.nodes[i].active);
}

static void test_presets(const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    StatBlock weak{};
    CHECK(weakest_base_stats(orig, weak));
    std::vector<uint8_t> small(10);
    StatBlock dummy{};
    CHECK(!weakest_base_stats(small, dummy));
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock b{};
        record_base_stats(orig, c, b);
        for (int k = 0; k < kStatCount; ++k) CHECK(weak[k] <= b[k]);
    }
    // the guide's weakest bases and its sanity values
    CHECK(weak[2] == 5 && weak[6] == 5 && weak[7] == 17 && weak[8] == 5);
    auto stat_count = [](const Grid& g) {
        int n = 0;
        for (int i = 0; i < g.node_count; ++i) n += node_type_info(g.nodes[i].type)->category == NodeCategory::Stat;
        return n;
    };
    // The guide's 775 stat nodes = the 860 nodes of the standard grid minus its 85 ability nodes, i.e. after every lock
    // was opened and every Empty Node filled. The saves are not there yet (fewer stat nodes, see the plan lines).
    Grid filled = g0;
    PresetPlan raw_plan = plan_preset(g0, GridPreset::Balanced, weak);
    CHECK(grid_fill_empty(filled, true) == raw_plan.fillable_nodes && raw_plan.fillable_nodes > 0);
    CHECK(stat_count(filled) == 775 && stat_count(filled) == raw_plan.stat_nodes_available + raw_plan.fillable_nodes);
    CHECK(count_types(filled, NodeCategory::Lock).empty() && count_types(filled, NodeCategory::Empty).empty());
    CHECK(count_types(filled, NodeCategory::Ability) == count_types(g0, NodeCategory::Ability));
    for (int i = 0; i < kGridSlots; ++i)
        if (filled.nodes[i].type != g0.nodes[i].type) CHECK(filled.nodes[i].type == 0x23 && (filled.nodes[i].active & kActiveMask) == 0);
        else CHECK(filled.nodes[i].active == g0.nodes[i].active);
    Grid nofill = g0;
    CHECK(grid_fill_empty(nofill, false, 0x2A) == 0 && diff_grids(g0, nofill).empty());  // not a stat type
    CHECK(grid_fill_empty(nofill, false, 0x05) == count_types(g0, NodeCategory::Empty)[0x01]);
    CHECK(count_types(nofill, NodeCategory::Lock) == count_types(g0, NodeCategory::Lock));

    PresetPlan bal = plan_preset(filled, GridPreset::Balanced, weak);
    PresetPlan lhp = plan_preset(filled, GridPreset::MaxLuckHp, weak);
    PresetPlan mnl = plan_preset(filled, GridPreset::MinLuck, weak);
    CHECK(bal.nodes_needed[2] == 63 && bal.nodes_needed[6] == 42);                                // guide: Str 63, Agi 42
    CHECK(lhp.nodes_needed[7] == 54 && lhp.nodes_needed[8] == 14 && lhp.nodes_needed[9] == 0);   // Luck 54, Eva 14, no Acc
    CHECK(mnl.nodes_needed[7] == 17 && bal.nodes_needed[7] == 29);
    CHECK(bal.stat_nodes_needed == 507 && lhp.stat_nodes_needed == 720 && mnl.stat_nodes_needed == 495);
    CHECK(preset_targets(GridPreset::MaxLuckHp).stats[0] == 99999 && preset_targets(GridPreset::Balanced).stats[0] == 9999);
    CHECK(preset_targets(GridPreset::MinLuck).stats[7] == 85 && preset_targets(GridPreset::MaxLuckHp).stats[9] == 0);
    CHECK(std::string(preset_name(GridPreset::Balanced)) == "Balanced (9.999 HP, 999 MP)");
    CHECK(std::string(preset_name(GridPreset::MaxLuckHp)) == "Max Luck + 99.999 HP");
    CHECK(std::string(preset_name(GridPreset::MinLuck)) == "Minimum Luck (Platinum)");

    auto check_apply = [&](const Grid& start, GridPreset p, bool keep) {
        PresetPlan plan = plan_preset(start, p, weak);
        const int stat_nodes = stat_count(start);
        Grid g = start;
        CHECK(grid_apply_preset(g, p, weak, keep));
        CHECK(grid_valid(g));
        // counts of each best type equal the plan; leftovers go to HP +300 / MP +40 3:1
        int left = plan.stat_nodes_available - plan.stat_nodes_needed;
        std::map<uint8_t, int> cnt = count_types(g, NodeCategory::Stat);
        int total = 0;
        for (auto& kv : cnt) total += kv.second;
        CHECK(total == stat_nodes);
        for (int k = 0; k < kStatCount; ++k) {
            uint8_t t = best_stat_type(static_cast<Stat>(k));
            int expect = plan.nodes_needed[k] + (k == 0 ? left - left / 4 : k == 1 ? left / 4 : 0);
            CHECK(cnt[t] == expect);
        }
        for (auto& kv : cnt) CHECK(kv.first == best_stat_type(node_type_info(kv.first)->stat));
        // abilities/locks/empty untouched; activation rule
        int changed_active = 0;
        for (int i = 0; i < kGridSlots; ++i) {
            const Node &a = start.nodes[i], &b = g.nodes[i];
            bool stat = i < start.node_count && node_type_info(a.type)->category == NodeCategory::Stat;
            if (!stat) CHECK(a.type == b.type && a.active == b.active);
            else if (keep || a.type == b.type) CHECK(a.active == b.active);
            else CHECK(b.active == (a.active & 0x80));
            changed_active += a.type != b.type && (a.active & kActiveMask);
        }
        CHECK(changed_active > 0);  // both keep_active branches are really exercised
        // spread: every stat with >= 10 nodes reaches over most of the grid (not one clump)
        for (int k = 0; k < kStatCount; ++k) {
            if (plan.nodes_needed[k] < 10) continue;
            uint8_t t = best_stat_type(static_cast<Stat>(k));
            int first = -1, last = -1;
            for (int i = 0; i < g.node_count; ++i)
                if (g.nodes[i].type == t) { if (first < 0) first = i; last = i; }
            CHECK(last - first > g.node_count / 2);
        }
        // deterministic, idempotent
        Grid g2 = start, g3 = g;
        CHECK(grid_apply_preset(g2, p, weak, keep));
        CHECK(types_in_range(g2) == types_in_range(g) && diff_grids(g, g2).empty());
        CHECK(grid_apply_preset(g3, p, weak, keep) && diff_grids(g, g3).empty());
        for (int i = 0; i < kGridSlots; ++i) CHECK(g2.nodes[i].active == g.nodes[i].active && g3.nodes[i].active == g.nodes[i].active);
        // written, the CRC still fixes and the totals follow
        std::vector<uint8_t> d = orig;
        CHECK(write_grid(d, g) && only_grid_bytes_differ(orig, d));
        CHECK(fix_crc(GameKind::FFX, d) && inspect("ffx_001", d).valid);
        for (int c = 0; c < kGridCharacters; ++c) {
            StatBlock base{}, tot{};
            record_base_stats(d, c, base);
            record_total_stats(d, c, tot);
            CHECK(tot == predicted_totals(base, grid_stat_bonus(g, c)));
        }
    };
    for (GridPreset p : {GridPreset::Balanced, GridPreset::MaxLuckHp, GridPreset::MinLuck}) {
        CHECK(*preset_description(p));
        PresetPlan plan = plan_preset(filled, p, weak);
        int sum = 0;
        for (int k = 0; k < kStatCount; ++k) sum += plan.nodes_needed[k];
        CHECK(plan.stat_nodes_needed == sum && plan.stat_nodes_available == 775 && plan.fits && plan.fillable_nodes == 0);
        std::printf("preset %s: %d of %d stat nodes (HP %d MP %d Str %d Def %d Mag %d MDef %d Agi %d Luck %d Eva %d Acc %d)\n",
                    preset_name(p), plan.stat_nodes_needed, plan.stat_nodes_available, plan.nodes_needed[0],
                    plan.nodes_needed[1], plan.nodes_needed[2], plan.nodes_needed[3], plan.nodes_needed[4],
                    plan.nodes_needed[5], plan.nodes_needed[6], plan.nodes_needed[7], plan.nodes_needed[8],
                    plan.nodes_needed[9]);
        for (bool keep : {true, false}) {
            check_apply(filled, p, keep);
            if (plan_preset(g0, p, weak).fits) check_apply(g0, p, keep);  // the save as is (locks and Empty Nodes stay)
        }
    }
    // a plan that does not fit changes nothing: Max Luck + 99.999 HP on the save as is (720 > 677 stat nodes)
    PresetPlan big = plan_preset(g0, GridPreset::MaxLuckHp, weak);
    CHECK(!big.fits && big.stat_nodes_needed == 720 && big.stat_nodes_available + big.fillable_nodes >= 720);
    Grid same = g0;
    CHECK(!grid_apply_preset(same, GridPreset::MaxLuckHp, weak));
    CHECK(types_in_range(same) == types_in_range(g0) && diff_grids(g0, same).empty());
}


static void test_values(const std::vector<uint8_t>& orig) {
    const Grid g0 = grid_of(orig);
    RandomizeOptions v;
    v.stats = v.abilities = false;
    v.values = true;
    Grid a = g0, b = g0, c = g0;
    grid_randomize(a, 42, v);
    grid_randomize(b, 42, v);
    grid_randomize(c, 43, v);
    CHECK(types_in_range(a) == types_in_range(b) && types_in_range(a) != types_in_range(c));
    CHECK(grid_valid(a));
    std::map<Stat, std::map<uint16_t, int>> tiers;
    int changed = 0;
    for (int i = 0; i < kGridSlots; ++i) {
        const NodeTypeInfo* x = node_type_info(g0.nodes[i].type);
        const NodeTypeInfo* y = node_type_info(a.nodes[i].type);
        if (i >= g0.node_count || x->category != NodeCategory::Stat) {
            CHECK(g0.nodes[i].type == a.nodes[i].type && g0.nodes[i].active == a.nodes[i].active);
            continue;
        }
        CHECK(y && y->category == NodeCategory::Stat && y->stat == x->stat);  // kind unchanged
        CHECK(a.nodes[i].active == g0.nodes[i].active);                    // keep_active default
        ++tiers[y->stat][y->amount];
        changed += x->id != y->id;
    }
    CHECK(changed > 100);
    CHECK(tiers[Stat::Strength].size() == 4 && tiers[Stat::HP].size() == 2 && tiers[Stat::MP].size() == 3);
    // keep_active false: changed nodes lose their bits, unchanged ones keep them
    RandomizeOptions off = v;
    off.keep_active = false;
    Grid d = g0;
    grid_randomize(d, 42, off);
    CHECK(types_in_range(d) == types_in_range(a));
    for (int i = 0; i < g0.node_count; ++i)
        CHECK(d.nodes[i].active == (d.nodes[i].type != g0.nodes[i].type ? (g0.nodes[i].active & 0x80) : g0.nodes[i].active));
    CHECK(active_bits(d) < active_bits(g0));
    // shuffles + values: the shuffles are those of values off (own stream), then only tiers move
    RandomizeOptions both;
    both.values = true;
    Grid s = g0, sv = g0;
    grid_randomize(s, 12345);
    grid_randomize(sv, 12345, both);
    for (int i = 0; i < g0.node_count; ++i) {
        const NodeTypeInfo *x = node_type_info(s.nodes[i].type), *y = node_type_info(sv.nodes[i].type);
        CHECK(x->category == y->category && x->stat == y->stat);
        if (x->category != NodeCategory::Stat) CHECK(x == y);
    }
    // keep_active false on a plain shuffle: exactly the changed nodes lose their bits
    RandomizeOptions sh;
    sh.keep_active = false;
    Grid k = g0;
    grid_randomize(k, 12345, sh);
    CHECK(types_in_range(k) == types_in_range(s));
    for (int i = 0; i < g0.node_count; ++i)
        CHECK(k.nodes[i].active == (k.nodes[i].type != g0.nodes[i].type ? (g0.nodes[i].active & 0x80) : g0.nodes[i].active));
    std::vector<uint8_t> w = orig;
    CHECK(write_grid(w, sv) && fix_crc(GameKind::FFX, w) && inspect("ffx_001", w).valid);
}

// Cross-platform determinism: these hashes were produced by this implementation; a different value means the PRNG or
// the shuffle changed and old seeds no longer reproduce their grids.
static void test_golden(const std::vector<uint8_t>& ffx001) {
    Grid g = grid_of(ffx001);
    grid_randomize(g, 12345);
    CHECK(fnv(types_in_range(g)) == 0xc69b8fa7e64a3e81ULL);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_grid FIXTURE_DIR\n"); return 2; }
    std::string dir = argv[1];
    test_table();
    int checked = 0, mismatched = 0;
    std::vector<uint8_t> first;
    for (const char* name : kSaves) {
        auto d = load(dir + "/" + name);
        CHECK(d.size() == layout_for(GameKind::FFX).file_size);
        if (d.size() != layout_for(GameKind::FFX).file_size) continue;
        if (first.empty()) first = d;
        test_layout(name, d);
        test_stat_model(name, d, checked, mismatched);
    }
    // the owner's own copy (identical to the fixture today), when present
    auto extra = load("/tmp/inb2/saves/ffx_003");
    if (extra.size() == layout_for(GameKind::FFX).file_size) {
        test_layout("ffx_003", extra);
        test_stat_model("inb2/ffx_003", extra, checked, mismatched);
    }
    std::printf("stat model: %d of %d stored totals reproduced (tolerance 0)\n", checked - mismatched, checked);
    CHECK(checked >= 4 * 7 * kStatCount && mismatched == 0);
    if (!first.empty()) {
        test_edits(first);
        test_tools(first);
        test_golden(first);
        test_keep_active(first);
        test_filters(first);
        test_presets(first);
        test_values(first);
    }
    // the plans on every fixture (they differ only if the base blocks were edited)
    for (const char* name : kSaves) {
        auto d = load(dir + "/" + name);
        Grid g;
        StatBlock weak{};
        if (!read_grid(d, g) || !weakest_base_stats(d, weak)) continue;
        for (GridPreset p : {GridPreset::Balanced, GridPreset::MaxLuckHp, GridPreset::MinLuck}) {
            PresetPlan plan = plan_preset(g, p, weak);
            std::printf("plan %s %s: %d needed, %d stat nodes as is%s, %d after grid_fill_empty\n", name, preset_name(p),
                        plan.stat_nodes_needed, plan.stat_nodes_available, plan.fits ? "" : " (does not fit)",
                        plan.stat_nodes_available + plan.fillable_nodes);
            CHECK(plan.stat_nodes_available + plan.fillable_nodes == 775);  // fits the full grid in every save
            if (p != GridPreset::MaxLuckHp) CHECK(plan.fits);
        }
    }
    // Restore standard grid: every real node returns to its fresh type, from any state, and it is idempotent.
    for (const char* name : kSaves) {
        auto d = load(dir + "/" + name);
        Grid g = grid_of(d);
        Grid maxed = g;
        grid_max_stats(maxed, true, true);
        grid_unlock_all(maxed);
        for (Grid* x : {&g, &maxed}) {
            CHECK(grid_restore_standard(*x, true));
            for (int i = 0; i < x->node_count; ++i) CHECK(x->nodes[i].type == standard_node_type(i));
            CHECK(grid_valid(*x));
        }
        CHECK(types_in_range(g) == types_in_range(maxed));
        Grid again = g;
        CHECK(grid_restore_standard(again, true));
        CHECK(types_in_range(again) == types_in_range(g));
        // no activation survives on a node that is not activatable
        for (int i = 0; i < g.node_count; ++i)
            if (!node_activatable(g.nodes[i].type)) CHECK((g.nodes[i].active & 0x7F) == 0);
        std::vector<uint8_t> out = d;
        CHECK(write_grid(out, g));
        Grid back = grid_of(out);
        CHECK(types_in_range(back) == types_in_range(g));
    }
    // The untouched grid has all 6 types of lock and a plausible number of stat nodes.
    {
        Grid fresh;
        fresh.nodes.resize(kGridSlots);
        for (int i = 0; i < kGridSlots; ++i) fresh.nodes[i].index = static_cast<uint16_t>(i);
        CHECK(grid_restore_standard(fresh, false));
        int locks = 0, stats = 0;
        for (int i = 0; i < fresh.node_count; ++i) {
            auto c = node_type_info(fresh.nodes[i].type)->category;
            locks += c == NodeCategory::Lock;
            stats += c == NodeCategory::Stat;
        }
        std::printf("standard grid: %d stat nodes, %d locks\n", stats, locks);
        CHECK(stats > 400 && locks > 20);
    }
    std::printf("%s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}

// SPDX-License-Identifier: MIT
// FFX Sphere Grid model and tools (game/include/ffxsm/grid.h, docs/SPHERE_GRID.md).
//
// Layout (node table at PC 0x222C, 2 bytes per node: type, then one activation bit per character; positions at
// PC 0x312C; grid version at PC 0x3D4D bit 7) and the node type names come from
// RyudoSynbios/game-tools-collection, src/lib/templates/final-fantasy-x/saveEditor/ (template.ts, utils/resource.ts
// `sphereList` and `abilityList`), MIT License, Copyright (c) RyudoSynbios. That template uses the PC HD layout (no
// prefix): pc() adds the 8-byte Switch prefix. Names use the US spelling of the game ("Defense", "Armor Break").
// The stat model, the node count of the standard grid and the ability-bit mirroring were measured on the fixtures.
#include "ffxsm/grid.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <utility>

#include "ffxsm/save.h"

namespace ffxsm {
namespace {
#include "grid_standard.inc"
}  // namespace
namespace {

constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

constexpr size_t kNodes = pc(0x222C);      // u8 type, u8 flags per node
constexpr size_t kPositions = pc(0x312C);  // u16 LE per character
constexpr size_t kVersion = pc(0x3D4D);    // bit 7: 0 standard, 1 expert
constexpr uint8_t kVersionBit = 0x80;
constexpr size_t kParty = pc(0x560C);
constexpr size_t kRecord = 0x94;
constexpr size_t kAbilities = 0x3E;        // learned-ability bit flags (bit n = abilityList index n)

const NodeTypeInfo kTypes[] = {
    {0x00, "Lv. 3 Lock", NodeCategory::Lock, Stat::None, 0, 3, -1},
    {0x01, "Empty Node", NodeCategory::Empty, Stat::None, 0, 0, -1},
    {0x02, "Strength +1", NodeCategory::Stat, Stat::Strength, 1, 0, -1},
    {0x03, "Strength +2", NodeCategory::Stat, Stat::Strength, 2, 0, -1},
    {0x04, "Strength +3", NodeCategory::Stat, Stat::Strength, 3, 0, -1},
    {0x05, "Strength +4", NodeCategory::Stat, Stat::Strength, 4, 0, -1},
    {0x06, "Defense +1", NodeCategory::Stat, Stat::Defense, 1, 0, -1},
    {0x07, "Defense +2", NodeCategory::Stat, Stat::Defense, 2, 0, -1},
    {0x08, "Defense +3", NodeCategory::Stat, Stat::Defense, 3, 0, -1},
    {0x09, "Defense +4", NodeCategory::Stat, Stat::Defense, 4, 0, -1},
    {0x0A, "Magic +1", NodeCategory::Stat, Stat::Magic, 1, 0, -1},
    {0x0B, "Magic +2", NodeCategory::Stat, Stat::Magic, 2, 0, -1},
    {0x0C, "Magic +3", NodeCategory::Stat, Stat::Magic, 3, 0, -1},
    {0x0D, "Magic +4", NodeCategory::Stat, Stat::Magic, 4, 0, -1},
    {0x0E, "Magic Defense +1", NodeCategory::Stat, Stat::MagicDefense, 1, 0, -1},
    {0x0F, "Magic Defense +2", NodeCategory::Stat, Stat::MagicDefense, 2, 0, -1},
    {0x10, "Magic Defense +3", NodeCategory::Stat, Stat::MagicDefense, 3, 0, -1},
    {0x11, "Magic Defense +4", NodeCategory::Stat, Stat::MagicDefense, 4, 0, -1},
    {0x12, "Agility +1", NodeCategory::Stat, Stat::Agility, 1, 0, -1},
    {0x13, "Agility +2", NodeCategory::Stat, Stat::Agility, 2, 0, -1},
    {0x14, "Agility +3", NodeCategory::Stat, Stat::Agility, 3, 0, -1},
    {0x15, "Agility +4", NodeCategory::Stat, Stat::Agility, 4, 0, -1},
    {0x16, "Luck +1", NodeCategory::Stat, Stat::Luck, 1, 0, -1},
    {0x17, "Luck +2", NodeCategory::Stat, Stat::Luck, 2, 0, -1},
    {0x18, "Luck +3", NodeCategory::Stat, Stat::Luck, 3, 0, -1},
    {0x19, "Luck +4", NodeCategory::Stat, Stat::Luck, 4, 0, -1},
    {0x1A, "Evasion +1", NodeCategory::Stat, Stat::Evasion, 1, 0, -1},
    {0x1B, "Evasion +2", NodeCategory::Stat, Stat::Evasion, 2, 0, -1},
    {0x1C, "Evasion +3", NodeCategory::Stat, Stat::Evasion, 3, 0, -1},
    {0x1D, "Evasion +4", NodeCategory::Stat, Stat::Evasion, 4, 0, -1},
    {0x1E, "Accuracy +1", NodeCategory::Stat, Stat::Accuracy, 1, 0, -1},
    {0x1F, "Accuracy +2", NodeCategory::Stat, Stat::Accuracy, 2, 0, -1},
    {0x20, "Accuracy +3", NodeCategory::Stat, Stat::Accuracy, 3, 0, -1},
    {0x21, "Accuracy +4", NodeCategory::Stat, Stat::Accuracy, 4, 0, -1},
    {0x22, "HP +200", NodeCategory::Stat, Stat::HP, 200, 0, -1},
    {0x23, "HP +300", NodeCategory::Stat, Stat::HP, 300, 0, -1},
    {0x24, "MP +40", NodeCategory::Stat, Stat::MP, 40, 0, -1},
    {0x25, "MP +20", NodeCategory::Stat, Stat::MP, 20, 0, -1},
    {0x26, "MP +10", NodeCategory::Stat, Stat::MP, 10, 0, -1},
    {0x27, "Lv. 1 Lock", NodeCategory::Lock, Stat::None, 0, 1, -1},
    {0x28, "Lv. 2 Lock", NodeCategory::Lock, Stat::None, 0, 2, -1},
    {0x29, "Lv. 4 Lock", NodeCategory::Lock, Stat::None, 0, 4, -1},
    {0x2A, "Delay Attack", NodeCategory::Ability, Stat::None, 0, 0, 0x06},
    {0x2B, "Delay Buster", NodeCategory::Ability, Stat::None, 0, 0, 0x07},
    {0x2C, "Sleep Attack", NodeCategory::Ability, Stat::None, 0, 0, 0x08},
    {0x2D, "Silence Attack", NodeCategory::Ability, Stat::None, 0, 0, 0x09},
    {0x2E, "Dark Attack", NodeCategory::Ability, Stat::None, 0, 0, 0x0A},
    {0x2F, "Zombie Attack", NodeCategory::Ability, Stat::None, 0, 0, 0x0B},
    {0x30, "Sleep Buster", NodeCategory::Ability, Stat::None, 0, 0, 0x0C},
    {0x31, "Silence Buster", NodeCategory::Ability, Stat::None, 0, 0, 0x0D},
    {0x32, "Dark Buster", NodeCategory::Ability, Stat::None, 0, 0, 0x0E},
    {0x33, "Triple Foul", NodeCategory::Ability, Stat::None, 0, 0, 0x0F},
    {0x34, "Power Break", NodeCategory::Ability, Stat::None, 0, 0, 0x10},
    {0x35, "Magic Break", NodeCategory::Ability, Stat::None, 0, 0, 0x11},
    {0x36, "Armor Break", NodeCategory::Ability, Stat::None, 0, 0, 0x12},
    {0x37, "Mental Break", NodeCategory::Ability, Stat::None, 0, 0, 0x13},
    {0x38, "Mug", NodeCategory::Ability, Stat::None, 0, 0, 0x14},
    {0x39, "Quick Hit", NodeCategory::Ability, Stat::None, 0, 0, 0x15},
    {0x3A, "Steal", NodeCategory::Ability, Stat::None, 0, 0, 0x16},
    {0x3B, "Use", NodeCategory::Ability, Stat::None, 0, 0, 0x17},
    {0x3C, "Flee", NodeCategory::Ability, Stat::None, 0, 0, 0x18},
    {0x3D, "Pray", NodeCategory::Ability, Stat::None, 0, 0, 0x19},
    {0x3E, "Cheer", NodeCategory::Ability, Stat::None, 0, 0, 0x1A},
    {0x3F, "Focus", NodeCategory::Ability, Stat::None, 0, 0, 0x1C},
    {0x40, "Reflex", NodeCategory::Ability, Stat::None, 0, 0, 0x1D},
    {0x41, "Aim", NodeCategory::Ability, Stat::None, 0, 0, 0x1B},
    {0x42, "Luck", NodeCategory::Ability, Stat::None, 0, 0, 0x1E},
    {0x43, "Jinx", NodeCategory::Ability, Stat::None, 0, 0, 0x1F},
    {0x44, "Lancet", NodeCategory::Ability, Stat::None, 0, 0, 0x20},
    {0x45, "Guard", NodeCategory::Ability, Stat::None, 0, 0, 0x22},
    {0x46, "Sentinel", NodeCategory::Ability, Stat::None, 0, 0, 0x23},
    {0x47, "Spare Change", NodeCategory::Ability, Stat::None, 0, 0, 0x24},
    {0x48, "Threaten", NodeCategory::Ability, Stat::None, 0, 0, 0x25},
    {0x49, "Provoke", NodeCategory::Ability, Stat::None, 0, 0, 0x26},
    {0x4A, "Entrust", NodeCategory::Ability, Stat::None, 0, 0, 0x27},
    {0x4B, "Copycat", NodeCategory::Ability, Stat::None, 0, 0, 0x28},
    {0x4C, "Doublecast", NodeCategory::Ability, Stat::None, 0, 0, 0x29},
    {0x4D, "Bribe", NodeCategory::Ability, Stat::None, 0, 0, 0x2A},
    {0x4E, "Cure", NodeCategory::Ability, Stat::None, 0, 0, 0x2B},
    {0x4F, "Cura", NodeCategory::Ability, Stat::None, 0, 0, 0x2C},
    {0x50, "Curaga", NodeCategory::Ability, Stat::None, 0, 0, 0x2D},
    {0x51, "NulFrost", NodeCategory::Ability, Stat::None, 0, 0, 0x2E},
    {0x52, "NulBlaze", NodeCategory::Ability, Stat::None, 0, 0, 0x2F},
    {0x53, "NulShock", NodeCategory::Ability, Stat::None, 0, 0, 0x30},
    {0x54, "NulTide", NodeCategory::Ability, Stat::None, 0, 0, 0x31},
    {0x55, "Scan", NodeCategory::Ability, Stat::None, 0, 0, 0x32},
    {0x56, "Esuna", NodeCategory::Ability, Stat::None, 0, 0, 0x33},
    {0x57, "Life", NodeCategory::Ability, Stat::None, 0, 0, 0x34},
    {0x58, "Full-Life", NodeCategory::Ability, Stat::None, 0, 0, 0x35},
    {0x59, "Haste", NodeCategory::Ability, Stat::None, 0, 0, 0x36},
    {0x5A, "Hastega", NodeCategory::Ability, Stat::None, 0, 0, 0x37},
    {0x5B, "Slow", NodeCategory::Ability, Stat::None, 0, 0, 0x38},
    {0x5C, "Slowga", NodeCategory::Ability, Stat::None, 0, 0, 0x39},
    {0x5D, "Shell", NodeCategory::Ability, Stat::None, 0, 0, 0x3A},
    {0x5E, "Protect", NodeCategory::Ability, Stat::None, 0, 0, 0x3B},
    {0x5F, "Reflect", NodeCategory::Ability, Stat::None, 0, 0, 0x3C},
    {0x60, "Dispel", NodeCategory::Ability, Stat::None, 0, 0, 0x3D},
    {0x61, "Regen", NodeCategory::Ability, Stat::None, 0, 0, 0x3E},
    {0x62, "Holy", NodeCategory::Ability, Stat::None, 0, 0, 0x3F},
    {0x63, "Auto-Life", NodeCategory::Ability, Stat::None, 0, 0, 0x40},
    {0x64, "Blizzard", NodeCategory::Ability, Stat::None, 0, 0, 0x41},
    {0x65, "Fire", NodeCategory::Ability, Stat::None, 0, 0, 0x42},
    {0x66, "Thunder", NodeCategory::Ability, Stat::None, 0, 0, 0x43},
    {0x67, "Water", NodeCategory::Ability, Stat::None, 0, 0, 0x44},
    {0x68, "Fira", NodeCategory::Ability, Stat::None, 0, 0, 0x45},
    {0x69, "Blizzara", NodeCategory::Ability, Stat::None, 0, 0, 0x46},
    {0x6A, "Thundara", NodeCategory::Ability, Stat::None, 0, 0, 0x47},
    {0x6B, "Watera", NodeCategory::Ability, Stat::None, 0, 0, 0x48},
    {0x6C, "Firaga", NodeCategory::Ability, Stat::None, 0, 0, 0x49},
    {0x6D, "Blizzaga", NodeCategory::Ability, Stat::None, 0, 0, 0x4A},
    {0x6E, "Thundaga", NodeCategory::Ability, Stat::None, 0, 0, 0x4B},
    {0x6F, "Waterga", NodeCategory::Ability, Stat::None, 0, 0, 0x4C},
    {0x70, "Bio", NodeCategory::Ability, Stat::None, 0, 0, 0x4D},
    {0x71, "Demi", NodeCategory::Ability, Stat::None, 0, 0, 0x4E},
    {0x72, "Death", NodeCategory::Ability, Stat::None, 0, 0, 0x4F},
    {0x73, "Drain", NodeCategory::Ability, Stat::None, 0, 0, 0x50},
    {0x74, "Osmose", NodeCategory::Ability, Stat::None, 0, 0, 0x51},
    {0x75, "Flare", NodeCategory::Ability, Stat::None, 0, 0, 0x52},
    {0x76, "Ultima", NodeCategory::Ability, Stat::None, 0, 0, 0x53},
    {0x77, "Pilfer Gil", NodeCategory::Ability, Stat::None, 0, 0, 0x58},
    {0x78, "Full Break", NodeCategory::Ability, Stat::None, 0, 0, 0x59},
    {0x79, "Extract Power", NodeCategory::Ability, Stat::None, 0, 0, 0x5A},
    {0x7A, "Extract Mana", NodeCategory::Ability, Stat::None, 0, 0, 0x5B},
    {0x7B, "Extract Speed", NodeCategory::Ability, Stat::None, 0, 0, 0x5C},
    {0x7C, "Extract Ability", NodeCategory::Ability, Stat::None, 0, 0, 0x5D},
    {0x7D, "Nab Gil", NodeCategory::Ability, Stat::None, 0, 0, 0x5E},
    {0x7E, "Quick Pockets", NodeCategory::Ability, Stat::None, 0, 0, 0x5F},
};
static_assert(sizeof(kTypes) / sizeof(kTypes[0]) == kMaxNodeType + 1, "one row per node type");

const char* const kCharacters[kGridCharacters] = {"Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku"};
const char* const kStatNames[kStatCount] = {"HP",      "MP",   "Strength", "Defense", "Magic", "Magic Defense",
                                            "Agility", "Luck", "Evasion",  "Accuracy"};

bool is_ffx(const std::vector<uint8_t>& d) { return d.size() == layout_for(GameKind::FFX).file_size; }

uint32_t rd(const std::vector<uint8_t>& d, size_t o, int width) {
    uint32_t v = 0;
    for (int i = width - 1; i >= 0; --i) v = (v << 8) | d[o + i];
    return v;
}
void wr(std::vector<uint8_t>& d, size_t o, int width, uint32_t v) {
    for (int i = 0; i < width; ++i) d[o + i] = static_cast<uint8_t>(v >> (8 * i));
}

// Offsets of the 10 stats inside a record: base block and the derived totals.
struct StatField { size_t base, total; int width; };
const StatField kStatFields[kStatCount] = {
    {0x04, 0x24, 4}, {0x08, 0x28, 4}, {0x0C, 0x2F, 1}, {0x0D, 0x30, 1}, {0x0E, 0x31, 1},
    {0x0F, 0x32, 1}, {0x10, 0x33, 1}, {0x11, 0x34, 1}, {0x12, 0x35, 1}, {0x13, 0x36, 1},
};
constexpr size_t kCurHp = 0x1C, kCurMp = 0x20;

bool valid_char(int c) { return c >= 0 && c < kGridCharacters; }

NodeCategory category_of(uint8_t t) { return t <= kMaxNodeType ? kTypes[t].category : NodeCategory::Empty; }

// Learned grid abilities of one character: bit n of the 96-bit record flags (only bits some node can grant).
using AbilitySet = std::array<bool, 0x60>;
AbilitySet grid_abilities(const Grid& g, int c) {
    AbilitySet s{};
    for (const Node& n : g.nodes)
        if (n.type <= kMaxNodeType && kTypes[n.type].ability >= 0 && n.is_active(c)) s[kTypes[n.type].ability] = true;
    return s;
}

// splitmix64: tiny, well-known, identical on every platform (std::rand and std::shuffle are not).
struct Rng {
    uint64_t s;
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    uint64_t below(uint64_t n) {  // uniform in [0, n), no modulo bias
        uint64_t threshold = (0 - n) % n;
        for (;;) {
            uint64_t r = next();
            if (r >= threshold) return r % n;
        }
    }
};

std::vector<uint8_t> types_of(NodeCategory c) {
    std::vector<uint8_t> v;
    for (const auto& t : kTypes)
        if (t.category == c) v.push_back(t.id);
    return v;
}

int real_nodes(const Grid& g) { return std::min<int>(g.node_count, static_cast<int>(g.nodes.size())); }

// Changes a node's type under the keep_active rule (grid.h): no-op when the type is the same; the bits go when the new
// type cannot be activated or when keep_active is off. Bit 7 is kept as read.
void retype(Node& n, uint8_t type, bool keep_active) {
    if (n.type == type) return;
    n.type = type;
    if (!keep_active || !node_activatable(type)) n.active &= static_cast<uint8_t>(~kActiveMask);
}

bool filter_matches(uint8_t t, const ActivationFilter& f) {
    if (t > kMaxNodeType) return false;
    if (kTypes[t].category == NodeCategory::Ability) return f.abilities;
    if (kTypes[t].category == NodeCategory::Stat) return f.stats && (f.stat_mask >> static_cast<int>(kTypes[t].stat) & 1);
    return false;
}

// Character bits a tool works on: one character, or all 7 for -1; 0 for anything else.
uint8_t character_bits(int c) { return c == -1 ? kActiveMask : valid_char(c) ? static_cast<uint8_t>(1u << c) : 0; }

void randomize_shuffles(Grid& g, uint64_t seed, const RandomizeOptions& opt);  // defined after the presets

}  // namespace

const char* grid_character_name(int c) { return valid_char(c) ? kCharacters[c] : ""; }
const char* stat_name(Stat s) { return s == Stat::None ? "" : kStatNames[static_cast<int>(s)]; }

const std::vector<NodeTypeInfo>& node_types() {
    static const std::vector<NodeTypeInfo> v(std::begin(kTypes), std::end(kTypes));
    return v;
}
const NodeTypeInfo* node_type_info(uint8_t id) { return id <= kMaxNodeType ? &kTypes[id] : nullptr; }
std::string node_type_name(uint8_t id) {
    if (id <= kMaxNodeType) return kTypes[id].name;
    static const char hex[] = "0123456789ABCDEF";
    return std::string("Unknown (0x") + hex[id >> 4] + hex[id & 15] + ")";
}
bool node_activatable(uint8_t id) {
    NodeCategory c = category_of(id);
    return id <= kMaxNodeType && (c == NodeCategory::Stat || c == NodeCategory::Ability);
}
uint8_t best_stat_type(Stat s) {
    uint8_t best = 0xFF;
    for (const auto& t : kTypes)
        if (t.category == NodeCategory::Stat && t.stat == s && (best == 0xFF || t.amount > kTypes[best].amount)) best = t.id;
    return best;
}

bool read_grid(const std::vector<uint8_t>& d, Grid& out) {
    if (!is_ffx(d)) return false;
    Grid g;
    g.version = (d[kVersion] & kVersionBit) ? GridVersion::Expert : GridVersion::Standard;
    g.nodes.resize(kGridSlots);
    int last = -1;
    for (int i = 0; i < kGridSlots; ++i) {
        Node& n = g.nodes[i];
        n.index = static_cast<uint16_t>(i);
        n.type = d[kNodes + 2 * i];
        n.active = d[kNodes + 2 * i + 1];
        if (n.type != 0 || (n.active & kActiveMask)) last = i;
    }
    for (int c = 0; c < kGridCharacters; ++c) {
        g.positions[c] = static_cast<uint16_t>(rd(d, kPositions + 2 * c, 2));
        if (g.positions[c] < kGridSlots && g.positions[c] > last) last = g.positions[c];
    }
    // Slots past the last real node hold type 0 (which is also "Lv. 3 Lock"), so the end of the grid is not stored.
    // Standard: 860 nodes (all fixtures). Expert: unverified, the last slot in use (trailing Lv. 3 locks would be left out).
    int count = last + 1;
    if (g.version == GridVersion::Standard && count < kStandardGridNodes) count = kStandardGridNodes;
    if (count < 1) count = 1;
    g.node_count = static_cast<uint16_t>(count);
    out = std::move(g);
    return true;
}

bool grid_valid(const Grid& g) {
    if (g.nodes.size() != static_cast<size_t>(kGridSlots) || g.node_count < 1 || g.node_count > kGridSlots) return false;
    for (int i = 0; i < kGridSlots; ++i)
        if (g.nodes[i].index != i || (i < g.node_count && g.nodes[i].type > kMaxNodeType)) return false;
    for (uint16_t p : g.positions)
        if (p >= g.node_count) return false;
    return true;
}

bool record_base_stats(const std::vector<uint8_t>& d, int c, StatBlock& out) {
    if (!is_ffx(d) || !valid_char(c)) return false;
    for (int k = 0; k < kStatCount; ++k) out[k] = rd(d, kParty + c * kRecord + kStatFields[k].base, kStatFields[k].width);
    return true;
}
bool record_total_stats(const std::vector<uint8_t>& d, int c, StatBlock& out) {
    if (!is_ffx(d) || !valid_char(c)) return false;
    for (int k = 0; k < kStatCount; ++k) out[k] = rd(d, kParty + c * kRecord + kStatFields[k].total, kStatFields[k].width);
    return true;
}
StatBlock grid_stat_bonus(const Grid& g, int c) {
    StatBlock s{};
    if (!valid_char(c)) return s;
    for (const Node& n : g.nodes)
        if (n.type <= kMaxNodeType && kTypes[n.type].category == NodeCategory::Stat && n.is_active(c))
            s[static_cast<int>(kTypes[n.type].stat)] += kTypes[n.type].amount;
    return s;
}
StatBlock predicted_totals(const StatBlock& base, const StatBlock& bonus) {
    StatBlock t{};
    for (int k = 0; k < kStatCount; ++k) {
        uint64_t v = static_cast<uint64_t>(base[k]) + bonus[k];
        t[k] = static_cast<uint32_t>(v < kStatCaps[k] ? v : kStatCaps[k]);
    }
    return t;
}

bool write_grid(std::vector<uint8_t>& d, const Grid& g, bool sync_record) {
    Grid old;
    if (!read_grid(d, old) || !grid_valid(g)) return false;
    for (int i = 0; i < kGridSlots; ++i) {
        d[kNodes + 2 * i] = g.nodes[i].type;
        d[kNodes + 2 * i + 1] = g.nodes[i].active;
    }
    for (int c = 0; c < kGridCharacters; ++c) wr(d, kPositions + 2 * c, 2, g.positions[c]);
    d[kVersion] = static_cast<uint8_t>((d[kVersion] & ~kVersionBit) | (g.version == GridVersion::Expert ? kVersionBit : 0));
    if (!sync_record) return true;
    for (int c = 0; c < kGridCharacters; ++c) {
        size_t rec = kParty + c * kRecord;
        AbilitySet a_old = grid_abilities(old, c), a_new = grid_abilities(g, c);
        if (a_old != a_new) {
            AbilitySet grantable{};
            for (const auto& t : kTypes)
                if (t.ability >= 0) grantable[t.ability] = true;
            for (int b = 0; b < 0x60; ++b) {
                if (!grantable[b]) continue;  // Attack, Item, Shield... are not grid abilities: left alone
                uint8_t& byte = d[rec + kAbilities + b / 8];
                byte = static_cast<uint8_t>(a_new[b] ? (byte | (1u << (b % 8))) : (byte & ~(1u << (b % 8))));
            }
        }
        StatBlock b_new = grid_stat_bonus(g, c);
        if (grid_stat_bonus(old, c) != b_new) {
            StatBlock base{};
            record_base_stats(d, c, base);
            StatBlock tot = predicted_totals(base, b_new);
            for (int k = 0; k < kStatCount; ++k) wr(d, rec + kStatFields[k].total, kStatFields[k].width, tot[k]);
            if (rd(d, rec + kCurHp, 4) > tot[0]) wr(d, rec + kCurHp, 4, tot[0]);
            if (rd(d, rec + kCurMp, 4) > tot[1]) wr(d, rec + kCurMp, 4, tot[1]);
        }
    }
    return true;
}

bool set_node_type(Grid& g, int index, uint8_t type) {
    if (index < 0 || index >= g.node_count || static_cast<size_t>(index) >= g.nodes.size() || type > kMaxNodeType) return false;
    Node& n = g.nodes[index];
    n.type = type;
    if (!node_activatable(type)) n.active &= static_cast<uint8_t>(~kActiveMask);
    return true;
}
bool set_node_active(Grid& g, int index, int character, bool on) {
    if (index < 0 || index >= g.node_count || static_cast<size_t>(index) >= g.nodes.size() || !valid_char(character)) return false;
    Node& n = g.nodes[index];
    if (on && !node_activatable(n.type)) return false;
    n.active = static_cast<uint8_t>(on ? (n.active | (1u << character)) : (n.active & ~(1u << character)));
    return true;
}
bool set_position(Grid& g, int character, int node) {
    if (!valid_char(character) || node < 0 || node >= g.node_count) return false;
    g.positions[character] = static_cast<uint16_t>(node);
    return true;
}
void set_grid_version(Grid& g, GridVersion v) { g.version = v; }

void grid_max_stats(Grid& g, bool with_luck, bool keep_active) {
    static const Stat kLuckReplacements[] = {Stat::Strength, Stat::Magic,    Stat::Defense, Stat::MagicDefense,
                                             Stat::Agility,  Stat::Accuracy, Stat::Evasion};
    size_t next = 0;
    for (int i = 0; i < real_nodes(g); ++i) {
        Node& n = g.nodes[i];
        if (category_of(n.type) != NodeCategory::Stat || n.type > kMaxNodeType) continue;
        Stat s = kTypes[n.type].stat;
        if (s == Stat::Luck && !with_luck) s = kLuckReplacements[next++ % (sizeof(kLuckReplacements) / sizeof(kLuckReplacements[0]))];
        retype(n, best_stat_type(s), keep_active);
    }
}

void grid_activate(Grid& g, int character, const ActivationFilter& f) {
    uint8_t bits = character_bits(character);
    for (int i = 0; i < real_nodes(g) && bits; ++i)
        if (filter_matches(g.nodes[i].type, f)) g.nodes[i].active |= bits;
}

void grid_clear(Grid& g, int character, const ActivationFilter& f) {
    uint8_t bits = character_bits(character);
    for (int i = 0; i < real_nodes(g) && bits; ++i)
        if (filter_matches(g.nodes[i].type, f)) g.nodes[i].active &= static_cast<uint8_t>(~bits);
}

void grid_activate_all(Grid& g, int character) {
    if (!valid_char(character)) return;
    for (int i = 0; i < g.node_count && i < static_cast<int>(g.nodes.size()); ++i)
        if (node_activatable(g.nodes[i].type)) g.nodes[i].active |= static_cast<uint8_t>(1u << character);
}

void grid_reset_character(Grid& g, int character) {
    if (!valid_char(character)) return;
    for (Node& n : g.nodes) n.active &= static_cast<uint8_t>(~(1u << character));
}

void grid_unlock_all(Grid& g) {
    for (int i = 0; i < g.node_count && i < static_cast<int>(g.nodes.size()); ++i)
        if (category_of(g.nodes[i].type) == NodeCategory::Lock) set_node_type(g, i, 0x01);
}

void grid_randomize(Grid& g, uint64_t seed, const RandomizeOptions& opt) {
    std::vector<uint8_t> before;
    for (int i = 0; i < real_nodes(g); ++i) before.push_back(g.nodes[i].type);
    randomize_shuffles(g, seed, opt);
    if (opt.values) {
        // Own stream (a fixed offset of the seed), so turning values on does not change what the shuffles produce.
        Rng rng{seed ^ 0x56414C5545534D31ULL};
        for (int i = 0; i < real_nodes(g); ++i) {
            Node& n = g.nodes[i];
            if (category_of(n.type) != NodeCategory::Stat || n.type > kMaxNodeType) continue;
            std::vector<uint8_t> tiers;
            for (const auto& t : kTypes)
                if (t.category == NodeCategory::Stat && t.stat == kTypes[n.type].stat) tiers.push_back(t.id);
            retype(n, tiers[rng.below(tiers.size())], true);
        }
    }
    if (!opt.keep_active)
        for (int i = 0; i < real_nodes(g); ++i)
            if (g.nodes[i].type != before[i]) g.nodes[i].active &= static_cast<uint8_t>(~kActiveMask);
}

namespace {

constexpr StatBlock kPresetTargets[kGridPresetCount] = {
    {9999, 999, 255, 255, 255, 255, 170, 130, 255, 255},   // Balanced
    {99999, 999, 255, 255, 255, 255, 170, 230, 60, 0},     // MaxLuckHp
    {9999, 999, 255, 255, 255, 255, 170, 85, 255, 255},    // MinLuck
};
const char* const kPresetNames[kGridPresetCount] = {"Balanced (9.999 HP, 999 MP)", "Max Luck + 99.999 HP",
                                                    "Minimum Luck (Platinum)"};
const char* const kPresetDescriptions[kGridPresetCount] = {
    "Every stat at 255 except Agility 170 and Luck 130, 9.999 HP and 999 MP.\n"
    "All-round grid for the whole party; leftover stat nodes become HP +300 / MP +40.",
    "Strength, Defense, Magic and Magic Defense 255, Agility 170, Luck 230, Evasion 60, no Accuracy nodes,\n"
    "HP for 99.999 (shown above 9.999 only with Break HP Limit), 999 MP. Leftover nodes become HP +300 / MP +40.\n"
    "Needs 720 stat nodes: open the locks and fill the Empty Nodes first.",
    "Every stat at 255 except Agility 170 and Luck 85, 9.999 HP and 999 MP.\n"
    "Like Balanced with the least Luck (the guide's Platinum route); leftover stat nodes become HP +300 / MP +40.",
};

int preset_index(GridPreset p) {
    int i = static_cast<int>(p);
    return i >= 0 && i < kGridPresetCount ? i : 0;
}

}  // namespace

PresetTargets preset_targets(GridPreset p) { return PresetTargets{kPresetTargets[preset_index(p)]}; }
const char* preset_name(GridPreset p) { return kPresetNames[preset_index(p)]; }
const char* preset_description(GridPreset p) { return kPresetDescriptions[preset_index(p)]; }

PresetPlan plan_preset(const Grid& g, GridPreset p, const StatBlock& base) {
    PresetPlan plan;
    const StatBlock& target = kPresetTargets[preset_index(p)];
    for (int k = 0; k < kStatCount; ++k) {
        uint32_t amount = kTypes[best_stat_type(static_cast<Stat>(k))].amount;
        uint32_t gap = target[k] > base[k] ? target[k] - base[k] : 0;
        plan.nodes_needed[k] = static_cast<int>((gap + amount - 1) / amount);
        plan.stat_nodes_needed += plan.nodes_needed[k];
    }
    for (int i = 0; i < real_nodes(g); ++i) {
        uint8_t t = g.nodes[i].type;
        if (t > kMaxNodeType) continue;
        if (kTypes[t].category == NodeCategory::Stat) ++plan.stat_nodes_available;
        if (kTypes[t].category == NodeCategory::Empty || kTypes[t].category == NodeCategory::Lock) ++plan.fillable_nodes;
    }
    plan.fits = plan.stat_nodes_needed <= plan.stat_nodes_available;
    return plan;
}

bool grid_apply_preset(Grid& g, GridPreset p, const StatBlock& base, bool keep_active) {
    PresetPlan plan = plan_preset(g, p, base);
    if (!plan.fits) return false;
    std::vector<int> slots;
    for (int i = 0; i < real_nodes(g); ++i)
        if (category_of(g.nodes[i].type) == NodeCategory::Stat && g.nodes[i].type <= kMaxNodeType) slots.push_back(i);
    // One stream per stat (its best type, nodes_needed items) plus the leftover stream (HP +300, HP +300, HP +300,
    // MP +40, ...). Item j of a stream of c items wants the relative position (j + 1/2) / c; all items are merged by
    // that position (exact rational compare, ties by stream), which interleaves the streams evenly over the nodes.
    struct Item { int64_t num, den; int stream; uint8_t type; };
    std::vector<Item> items;
    const uint8_t hp = best_stat_type(Stat::HP), mp = best_stat_type(Stat::MP);
    for (int k = 0; k <= kStatCount; ++k) {
        int64_t c = k < kStatCount ? plan.nodes_needed[k] : plan.stat_nodes_available - plan.stat_nodes_needed;
        for (int64_t j = 0; j < c; ++j)
            items.push_back({2 * j + 1, 2 * c, k, k < kStatCount ? best_stat_type(static_cast<Stat>(k)) : (j % 4 == 3 ? mp : hp)});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        int64_t l = a.num * b.den, r = b.num * a.den;
        return l != r ? l < r : a.stream < b.stream;
    });
    for (size_t i = 0; i < slots.size(); ++i) retype(g.nodes[slots[i]], items[i].type, keep_active);
    return true;
}

int grid_fill_empty(Grid& g, bool include_locks, uint8_t type) {
    if (category_of(type) != NodeCategory::Stat || type > kMaxNodeType) return 0;
    int n = 0;
    for (int i = 0; i < real_nodes(g); ++i) {
        NodeCategory c = category_of(g.nodes[i].type);
        if (g.nodes[i].type > kMaxNodeType || !(c == NodeCategory::Empty || (include_locks && c == NodeCategory::Lock))) continue;
        g.nodes[i].type = type;
        g.nodes[i].active &= static_cast<uint8_t>(~kActiveMask);
        ++n;
    }
    return n;
}

uint8_t standard_node_type(int index) { return index >= 0 && index < kStandardGridNodes ? kStandardGridTypes[index] : 0; }

bool grid_restore_standard(Grid& g, bool keep_active) {
    if (g.version != GridVersion::Standard || g.node_count != kStandardGridNodes || g.nodes.size() < static_cast<size_t>(kStandardGridNodes)) return false;
    for (int i = 0; i < kStandardGridNodes; ++i) {
        const uint8_t t = kStandardGridTypes[i];
        if (g.nodes[i].type == t) continue;
        g.nodes[i].type = t;
        if (!keep_active || !node_activatable(t)) g.nodes[i].active &= static_cast<uint8_t>(~kActiveMask);
    }
    return true;
}

bool weakest_base_stats(const std::vector<uint8_t>& d, StatBlock& out) {
    if (!is_ffx(d)) return false;
    StatBlock m{};
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock b{};
        record_base_stats(d, c, b);
        for (int k = 0; k < kStatCount; ++k) m[k] = c == 0 ? b[k] : std::min(m[k], b[k]);
    }
    out = m;
    return true;
}

namespace {

// The shuffles of grid_randomize (unchanged since the golden hash was pinned).
void randomize_shuffles(Grid& g, uint64_t seed, const RandomizeOptions& opt) {
    Rng rng{seed};
    struct Pool {
        std::vector<int> nodes;
        std::vector<uint8_t> candidates;  // keep_counts == false: the types a node may draw
    };
    const NodeCategory cats[] = {NodeCategory::Stat, NodeCategory::Ability, NodeCategory::Empty, NodeCategory::Lock};
    const bool on[] = {opt.stats, opt.abilities, opt.empty, opt.keys};
    std::vector<Pool> pools;
    Pool mixed;
    for (int k = 0; k < 4; ++k) {
        if (!on[k]) continue;
        bool own = !opt.mix_categories || (cats[k] == NodeCategory::Lock && opt.keep_lock_positions);
        Pool p;
        for (int i = 0; i < g.node_count && i < static_cast<int>(g.nodes.size()); ++i)
            if (g.nodes[i].type <= kMaxNodeType && category_of(g.nodes[i].type) == cats[k]) p.nodes.push_back(i);
        p.candidates = types_of(cats[k]);
        if (own) {
            pools.push_back(std::move(p));
        } else {
            mixed.nodes.insert(mixed.nodes.end(), p.nodes.begin(), p.nodes.end());
            mixed.candidates.insert(mixed.candidates.end(), p.candidates.begin(), p.candidates.end());
        }
    }
    if (!mixed.nodes.empty()) {
        std::sort(mixed.nodes.begin(), mixed.nodes.end());
        pools.push_back(std::move(mixed));
    }
    for (Pool& p : pools) {
        if (p.nodes.empty()) continue;
        std::vector<uint8_t> types;
        if (opt.keep_counts) {
            for (int i : p.nodes) types.push_back(g.nodes[i].type);
            for (size_t i = types.size() - 1; i > 0; --i) std::swap(types[i], types[rng.below(i + 1)]);  // Fisher-Yates
        } else {
            for (size_t i = 0; i < p.nodes.size(); ++i) types.push_back(p.candidates[rng.below(p.candidates.size())]);
        }
        for (size_t i = 0; i < p.nodes.size(); ++i) set_node_type(g, p.nodes[i], types[i]);
    }
}

}  // namespace

bool GridDiff::empty() const {
    if (version_changed || types_changed) return false;
    for (int c = 0; c < kGridCharacters; ++c)
        if (position_changed[c] || active_before[c] != active_after[c]) return false;
    return true;
}

GridDiff diff_grids(const Grid& a, const Grid& b) {
    GridDiff d;
    d.version_changed = a.version != b.version;
    size_t n = a.nodes.size() < b.nodes.size() ? a.nodes.size() : b.nodes.size();
    for (size_t i = 0; i < n; ++i)
        if (a.nodes[i].type != b.nodes[i].type) ++d.types_changed;
    for (int c = 0; c < kGridCharacters; ++c) {
        for (const Node& x : a.nodes) d.active_before[c] += x.is_active(c);
        for (const Node& x : b.nodes) d.active_after[c] += x.is_active(c);
        d.position_changed[c] = a.positions[c] != b.positions[c];
    }
    return d;
}

std::string grid_diff_summary(const GridDiff& d) {
    if (d.empty()) return "Sphere Grid: no change";
    std::string s;
    auto add = [&](const std::string& part) { s += (s.empty() ? "" : "; ") + part; };
    if (d.version_changed) add("version changed");
    if (d.types_changed) add(std::to_string(d.types_changed) + " node types changed");
    for (int c = 0; c < kGridCharacters; ++c)
        if (d.active_before[c] != d.active_after[c])
            add(std::string(kCharacters[c]) + " " + std::to_string(d.active_before[c]) + " > " +
                std::to_string(d.active_after[c]) + " nodes");
    for (int c = 0; c < kGridCharacters; ++c)
        if (d.position_changed[c]) add(std::string(kCharacters[c]) + " moved");
    return "Sphere Grid: " + s;
}

namespace {
// "HP +300 x5, HP +200 x2" for up to 4 node types; for more, grouped by stat ("Strength nodes x52", "abilities x46").
// Up to 4 entries, else the 3 largest and "N more kinds". Largest first, ties in node type id order.
std::string node_breakdown(const std::map<uint8_t, int>& by_type) {
    std::vector<std::pair<std::string, int>> rows;  // filled in id order (std::map)
    if (by_type.size() <= 4) {
        for (const auto& t : by_type) rows.push_back({node_type_name(t.first), t.second});
    } else {
        std::map<std::string, size_t> at;  // group name -> index in rows
        for (const auto& t : by_type) {
            const NodeTypeInfo* info = node_type_info(t.first);
            std::string name = !info ? node_type_name(t.first)
                               : info->category == NodeCategory::Stat    ? std::string(stat_name(info->stat)) + " nodes"
                               : info->category == NodeCategory::Ability ? std::string("abilities")
                               : info->category == NodeCategory::Lock    ? std::string("locks")
                                                                         : std::string("empty nodes");
            auto f = at.find(name);
            if (f == at.end()) {
                at[name] = rows.size();
                rows.push_back({name, t.second});
            } else {
                rows[f->second].second += t.second;
            }
        }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
    const size_t shown = rows.size() <= 4 ? rows.size() : 3;  // never "1 more kind" in place of the entry itself
    std::string s;
    for (size_t i = 0; i < shown; ++i) s += (i ? ", " : "") + rows[i].first + " x" + std::to_string(rows[i].second);
    if (rows.size() > shown) s += ", " + std::to_string(rows.size() - shown) + " more kinds";
    return s;
}
}  // namespace

std::vector<Change> describe_grid_changes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    std::vector<Change> out;
    Grid a, b;
    if (!read_grid(before, a) || !read_grid(after, b)) return out;
    GridDiff d = diff_grids(a, b);
    const size_t n = std::min(a.nodes.size(), b.nodes.size());
    auto ver = [](const Grid& g) { return g.version == GridVersion::Expert ? "Expert" : "Standard"; };
    if (d.version_changed) out.push_back({"Sphere Grid version", ver(a), ver(b)});

    // node types, aggregated per (old type, new type), most frequent first
    if (d.types_changed) {
        std::map<std::pair<uint8_t, uint8_t>, int> pairs;
        for (size_t i = 0; i < n; ++i)
            if (a.nodes[i].type != b.nodes[i].type) ++pairs[{a.nodes[i].type, b.nodes[i].type}];
        std::vector<std::pair<std::pair<uint8_t, uint8_t>, int>> rows(pairs.begin(), pairs.end());
        std::stable_sort(rows.begin(), rows.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
        if (rows.size() > 1) out.push_back({"Sphere Grid (node types changed)", "0", std::to_string(d.types_changed)});
        const size_t shown = rows.size() <= kGridTypeRows ? rows.size() : kGridTypeRows - 1;
        for (size_t i = 0; i < shown; ++i) {
            const uint8_t from = rows[i].first.first, to = rows[i].first.second;
            const bool unlock = from <= kMaxNodeType && category_of(from) == NodeCategory::Lock &&
                                !(to <= kMaxNodeType && category_of(to) == NodeCategory::Lock);
            out.push_back({std::string(unlock ? "Sphere Grid locks removed" : "Sphere Grid node type") + " (x" +
                               std::to_string(rows[i].second) + ")",
                           node_type_name(from), node_type_name(to)});
        }
        if (shown < rows.size()) {
            int rest = 0;
            for (size_t i = shown; i < rows.size(); ++i) rest += rows[i].second;
            out.push_back({"Sphere Grid node type (x" + std::to_string(rest) + ", " + std::to_string(rows.size() - shown) +
                               " more kinds)",
                           "various", "various"});
        }
    }

    // activation: one row per character, the count plus what was activated / cleared
    for (int c = 0; c < kGridCharacters; ++c) {
        std::map<uint8_t, int> on, off;  // by the node's type after (activated) / before (cleared)
        int n_on = 0, n_off = 0;
        for (size_t i = 0; i < n; ++i) {
            const bool x = a.nodes[i].is_active(c), y = b.nodes[i].is_active(c);
            if (!x && y) { ++on[b.nodes[i].type]; ++n_on; }
            if (x && !y) { ++off[a.nodes[i].type]; ++n_off; }
        }
        if (!n_on && !n_off && d.active_before[c] == d.active_after[c]) continue;
        std::string detail;
        if (n_on) detail += "+" + std::to_string(n_on) + " activated: " + node_breakdown(on);
        if (n_off) detail += std::string(detail.empty() ? "" : "; ") + std::to_string(n_off) + " cleared: " + node_breakdown(off);
        std::string after_s = std::to_string(d.active_after[c]);
        if (!detail.empty()) after_s += " (" + detail + ")";
        out.push_back({std::string("Sphere Grid nodes (") + kCharacters[c] + ")", std::to_string(d.active_before[c]), after_s});
    }
    for (int c = 0; c < kGridCharacters; ++c)
        if (d.position_changed[c])
            out.push_back({std::string("Sphere Grid position (") + kCharacters[c] + ")", std::to_string(a.positions[c]),
                           std::to_string(b.positions[c])});
    return out;
}

}  // namespace ffxsm

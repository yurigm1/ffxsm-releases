// SPDX-License-Identifier: MIT
// FFX Sphere Grid: read/write model over a save buffer plus pure, host-testable tools (docs/SPHERE_GRID.md).
// FFX only. Like edit.h and fields.h nothing here touches the CRC: call fix_crc() once, after all edits.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/changes.h"

namespace ffxsm {

constexpr int kGridCharacters = 7;         // Tidus, Yuna, Auron, Kimahri, Wakka, Lulu, Rikku (activation bits 0..6)
constexpr int kGridSlots = 1024;           // node slots in the save (2 bytes each)
constexpr int kStandardGridNodes = 860;    // real nodes of the standard grid (slots 860..1023 are unused)
constexpr uint8_t kMaxNodeType = 0x7E;     // highest node type the game knows (Quick Pockets)
constexpr uint8_t kActiveMask = 0x7F;      // character bits of a node's flag byte (bit 7 is kept as read)

enum class GridVersion : uint8_t { Standard = 0, Expert = 1 };
enum class NodeCategory : uint8_t { Lock, Empty, Stat, Ability };
// Order of the record's stat block (+0x04 HP, +0x08 MP, +0x0C.. Strength ... Accuracy). Also the bit order of
// ActivationFilter::stat_mask.
enum class Stat : uint8_t { HP, MP, Strength, Defense, Magic, MagicDefense, Agility, Luck, Evasion, Accuracy, None };
constexpr int kStatCount = 10;

const char* grid_character_name(int character);  // "Tidus".."Rikku", "" when out of range
const char* stat_name(Stat s);                   // "Strength", "Magic Defense", "HP"...

struct NodeTypeInfo {
    uint8_t id;
    const char* name;       // "Strength +4", "Lv. 2 Lock", "Empty Node", "Holy"
    NodeCategory category;
    Stat stat;              // Stat nodes only, else Stat::None
    uint16_t amount;        // Stat nodes: +1..+4, HP +200/+300, MP +10/+20/+40
    uint8_t lock_level;     // Lock nodes: 1..4
    int8_t ability;         // Ability nodes: bit of the learned-ability flags at record +0x3E, else -1
};
const std::vector<NodeTypeInfo>& node_types();      // ids 0x00..0x7E, in id order (index == id)
const NodeTypeInfo* node_type_info(uint8_t id);     // nullptr above kMaxNodeType
std::string node_type_name(uint8_t id);             // "Unknown (0x80)" above kMaxNodeType
bool node_activatable(uint8_t id);                  // Stat or Ability (the game never sets bits on locks/empty nodes)
uint8_t best_stat_type(Stat s);                     // Strength -> Strength +4, HP -> HP +300, MP -> MP +40

struct Node {
    uint16_t index = 0;
    uint8_t type = 0;
    uint8_t active = 0;  // bit c = activated by character c (0..6); bit 7 is unknown and preserved
    bool is_active(int character) const { return character >= 0 && character < kGridCharacters && (active >> character & 1); }
};

struct Grid {
    GridVersion version = GridVersion::Standard;
    std::array<uint16_t, kGridCharacters> positions{};  // node index each character stands on
    uint16_t node_count = kStandardGridNodes;           // real nodes; tools never touch slots >= node_count
    std::vector<Node> nodes;                            // all kGridSlots slots, nodes[i].index == i
};

// False when the buffer is not an FFX save (wrong size).
bool read_grid(const std::vector<uint8_t>& data, Grid& out);

// Writes node types, flags, positions and the version bit (neighbouring option bits stay). With sync_record (the
// default) it also updates, for every character whose grid contribution changed, the records the game keeps in step
// with the grid: the learned-ability bits of grid abilities (= activated ability nodes, true in every real save) and
// the derived totals (base + grid, capped), clamping current HP/MP to the new maxima. False for a wrong buffer or an
// invalid grid (see grid_valid); nothing is written then.
bool write_grid(std::vector<uint8_t>& data, const Grid& g, bool sync_record = true);

// Every slot present, types <= kMaxNodeType, positions < node_count, node_count in [1, kGridSlots].
bool grid_valid(const Grid& g);

// Model edits (false and no change when the index/character/type is out of range).
bool set_node_type(Grid& g, int index, uint8_t type);  // index < node_count; becoming a lock/empty node clears its bits
bool set_node_active(Grid& g, int index, int character, bool on);  // only on activatable nodes when on
bool set_position(Grid& g, int character, int node);
void set_grid_version(Grid& g, GridVersion v);  // see docs/SPHERE_GRID.md before exposing it

// Stats. The game recomputes the totals on load as min(cap, base + sum of the activated stat nodes); this reproduces
// every stored total of the fixtures exactly (docs/SPHERE_GRID.md).
using StatBlock = std::array<uint32_t, kStatCount>;
constexpr StatBlock kStatCaps = {9999, 999, 255, 255, 255, 255, 255, 255, 255, 255};
StatBlock grid_stat_bonus(const Grid& g, int character);
bool record_base_stats(const std::vector<uint8_t>& data, int character, StatBlock& out);    // record +0x04..+0x13
bool record_total_stats(const std::vector<uint8_t>& data, int character, StatBlock& out);   // record +0x24/+0x28/+0x2F..
StatBlock predicted_totals(const StatBlock& base, const StatBlock& bonus);                  // min(cap, base + bonus)

// Tools: pure functions over the model (only slots < node_count).
// keep_active (every tool that changes node types): true = a node whose new type can still be activated keeps its
// activation bits (nodes that become a lock/empty node always lose them); false = every node whose type CHANGED loses
// all its activation bits. Nodes whose type did not change are never touched.
//
// Every Stat node becomes the best node of its stat. with_luck: Luck nodes become Luck +4; without: Luck nodes become
// Strength/Magic/Defense/Magic Defense/Agility/Accuracy/Evasion +4 in turn (in node order). Idempotent.
void grid_max_stats(Grid& g, bool with_luck, bool keep_active = true);
void grid_activate_all(Grid& g, int character);   // every Stat/Ability node; idempotent
void grid_reset_character(Grid& g, int character);  // clears the character's bits everywhere (position kept)
void grid_unlock_all(Grid& g);                    // every lock becomes an Empty Node (what a Key Sphere does)

// Which activatable nodes the filtered activation tools touch.
struct ActivationFilter {
    bool abilities = true;        // ability nodes
    bool stats = true;            // stat nodes ...
    uint16_t stat_mask = 0x3FF;   // ... of these stats only (bit = static_cast<int>(Stat), 10 stats)
};
// Sets the character's bit (character -1 = all 7) on every matching Stat/Ability node < node_count. Idempotent; an
// out-of-range character (not -1..6) changes nothing. Examples: only Strength nodes = {false, true, 1 << Strength};
// all abilities = {true, false, 0}.
void grid_activate(Grid& g, int character, const ActivationFilter& f);
// Clears the character's bit (character -1 = all 7) on every matching node < node_count. Idempotent.
void grid_clear(Grid& g, int character, const ActivationFilter& f);

struct RandomizeOptions {
    bool stats = true;        // shuffle the Stat nodes
    bool abilities = true;    // shuffle the Ability nodes
    bool empty = false;       // shuffle the Empty nodes (only meaningful with mix_categories)
    bool keys = false;        // shuffle the lock levels
    bool keep_counts = true;  // permute the existing types; false = each node draws a type of its pool at random
    bool keep_lock_positions = true;  // locks stay locks (keys only permutes their levels); false + mix: locks join the pool
    bool mix_categories = false;      // one pool for every selected category instead of one pool per category
    // Re-roll the VALUE tier of every stat node: a Strength node stays Strength but becomes +1/+2/+3/+4 at random
    // (HP +200/+300 and MP +10/+20/+40 likewise); applied after the shuffles; not count preserving.
    bool values = false;
    bool keep_active = true;  // see keep_active above (compares each node's type before and after the whole call)
};
// Deterministic for a seed on every platform (own PRNG and shuffle). Only types of the table are produced; nodes that
// become a lock or an Empty Node lose their activation bits.
void grid_randomize(Grid& g, uint64_t seed, const RandomizeOptions& opt = {});

// Pre-defined grids ("presets") after the owner's stat-maxing guide (docs/SPHERE_GRID.md). Needed nodes per stat =
// ceil((target - weakest base) / amount of the best node of the stat), 0 when the base already reaches the target.
enum class GridPreset { Balanced, MaxLuckHp, MinLuck };
constexpr int kGridPresetCount = 3;
struct PresetTargets {
    StatBlock stats{};  // targets in Stat order: HP, MP, Strength, Defense, Magic, MagicDefense, Agility, Luck, Evasion, Accuracy
};
PresetTargets preset_targets(GridPreset p);
const char* preset_name(GridPreset p);         // "Balanced (9.999 HP, 999 MP)", "Max Luck + 99.999 HP", "Minimum Luck (Platinum)"
const char* preset_description(GridPreset p);  // 2-3 lines, English
struct PresetPlan {
    std::array<int, kStatCount> nodes_needed{};  // best nodes per stat (Stat order)
    int stat_nodes_available = 0;                // Stat nodes of the grid (< node_count)
    int stat_nodes_needed = 0;                   // sum of nodes_needed
    bool fits = false;                           // needed <= available
    int fillable_nodes = 0;  // Empty + lock nodes (< node_count): grid_fill_empty(g, true) adds them to the stat nodes
};
PresetPlan plan_preset(const Grid& g, GridPreset p, const StatBlock& weakest_base);
// Rewrites the STAT nodes (ability, lock and empty nodes are untouched): for every stat, the number of its best node
// type ("+4", HP +300, MP +40) given by plan_preset, spread evenly over the stat nodes in node order (interleaved,
// deterministic, not clustered); leftover stat nodes become HP +300 / MP +40 in a 3:1 pattern. Returns false (and
// changes nothing) when the plan does not fit. Idempotent.
bool grid_apply_preset(Grid& g, GridPreset p, const StatBlock& weakest_base, bool keep_active = true);
// What the game does with a Key Sphere and then an attribute sphere: every Empty Node (and with include_locks every
// lock) < node_count becomes `type` (a Stat type; anything else changes nothing). The new nodes have no activation bits.
// Returns the number of nodes changed. The guide's 775 stat nodes of the standard grid are 860 nodes minus the 85
// ability nodes, i.e. a grid where this was done; the fixtures have 532..677 stat nodes, so Max Luck + 99.999 HP
// (720 nodes) only fits after grid_fill_empty(g, true).
int grid_fill_empty(Grid& g, bool include_locks, uint8_t type = 0x23 /* HP +300 */);

// Puts every node back to the type it has in a fresh Standard Sphere Grid (taken from a save made at the game's first
// save point): undoes max stats, fills, unlocks, the randomizer and node edits. Activation follows keep_active as in
// the other tools; positions are not touched. False (nothing changed) unless the grid is the 860-node Standard one.
bool grid_restore_standard(Grid& g, bool keep_active = true);
// The standard type of node `index` (< kStandardGridNodes).
uint8_t standard_node_type(int index);
// Convenience: reads the base block of the 7 characters from the save and returns, per stat, the MINIMUM base (the
// weakest character). False for a wrong buffer.
bool weakest_base_stats(const std::vector<uint8_t>& data, StatBlock& out);

// What changed between two grids (counts for the changes list and history lines).
struct GridDiff {
    bool version_changed = false;
    int types_changed = 0;
    std::array<int, kGridCharacters> active_before{}, active_after{};  // activated nodes per character
    std::array<bool, kGridCharacters> position_changed{};
    bool empty() const;
};
GridDiff diff_grids(const Grid& before, const Grid& after);
// "Sphere Grid: 412 node types changed; Tidus 120 > 540 nodes" ("Sphere Grid: no change").
std::string grid_diff_summary(const GridDiff& d);
// A handful of readable rows (empty for wrong buffers), in this order:
//   "Sphere Grid version: Standard > Expert"
//   "Sphere Grid (node types changed): 0 > 412"            total, only when more than one kind of type change
//   "Sphere Grid locks removed (x10): Lv. 1 Lock > Empty Node"   one row per (old type > new type), most frequent
//   "Sphere Grid node type (x7): Strength +1 > Strength +4"      first, at most kGridTypeRows rows, the last one being
//   "Sphere Grid node type (x37, 12 more kinds): various > various" when there are more kinds
//   "Sphere Grid nodes (Tidus): 671 > 676 (+5 activated: HP +300 x5)"   one row per character whose activation changed
//   "Sphere Grid nodes (Auron): 86 > 0 (86 cleared: HP nodes x27, Strength nodes x15, abilities x12, 7 more kinds)"
//     (up to 4 node types are named; more are grouped per stat / abilities, 3 shown)
//   "Sphere Grid position (Tidus): 115 > 454"
// Labels "Sphere Grid nodes (X)", "Sphere Grid (node types changed)", "Sphere Grid position (X)" and "Sphere Grid
// version" are the ones history files of earlier versions hold.
constexpr size_t kGridTypeRows = 8;
std::vector<Change> describe_grid_changes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

}  // namespace ffxsm

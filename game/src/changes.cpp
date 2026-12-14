// SPDX-License-Identifier: MIT
#include "ffxsm/changes.h"

#include <array>
#include <cctype>
#include <map>

#include "ffxsm/edit.h"
#include "ffxsm/equipment.h"
#include "ffxsm/fields.h"
#include "ffxsm/grid.h"
#include "ffxsm/lastmission.h"
#include "ffxsm/story.h"

namespace ffxsm {
namespace {
uint32_t gil_of(GameKind g, const std::vector<uint8_t>& d) {
    const Layout& l = layout_for(g);
    if (d.size() != l.file_size) return 0;
    return static_cast<uint32_t>(d[l.gil]) | (static_cast<uint32_t>(d[l.gil + 1]) << 8) |
           (static_cast<uint32_t>(d[l.gil + 2]) << 16) | (static_cast<uint32_t>(d[l.gil + 3]) << 24);
}

// What write_grid's record sync (grid.h) leaves in the edited copy, per character, to recognise its side effects.
struct GridSync {
    bool ok = false;
    std::array<bool, kGridCharacters> bonus_changed{};          // the character's activated stat nodes give other totals
    std::array<StatBlock, kGridCharacters> predicted{}, after{};  // min(cap, base + grid) of the edited copy; stored totals
};
GridSync grid_sync_of(const std::vector<uint8_t>& orig, const std::vector<uint8_t>& edited) {
    GridSync s;
    Grid a, b;
    if (!read_grid(orig, a) || !read_grid(edited, b)) return s;
    for (int c = 0; c < kGridCharacters; ++c) {
        StatBlock base{};
        const StatBlock bonus = grid_stat_bonus(b, c);
        s.bonus_changed[c] = grid_stat_bonus(a, c) != bonus;
        if (!record_base_stats(edited, c, base) || !record_total_stats(edited, c, s.after[c])) return s;
        s.predicted[c] = predicted_totals(base, bonus);
    }
    s.ok = true;
    return s;
}

// "ffx.party.<character>.<key>" -> character index and key; false for other ids.
bool party_field(const std::string& id, int& character, std::string& key) {
    static const std::string kPrefix = "ffx.party.";
    if (id.compare(0, kPrefix.size(), kPrefix) != 0) return false;
    const size_t dot = id.find('.', kPrefix.size());
    if (dot == std::string::npos) return false;
    const std::string who = id.substr(kPrefix.size(), dot - kPrefix.size());
    for (int c = 0; c < kGridCharacters; ++c) {
        std::string slug = grid_character_name(c);
        for (char& ch : slug) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (slug == who) {
            character = c;
            key = id.substr(dot + 1);
            return true;
        }
    }
    return false;
}

// Party record totals in Stat order (fields_ffx.cpp kTotals ids).
const char* const kTotalKeys[kStatCount] = {"max_hp", "max_mp", "strength", "defense", "magic",
                                            "magic_defense", "agility", "luck", "evasion", "accuracy"};

// True when a field's change is a consequence of another change of the same diff, not a change of its own, so the
// changes list leaves it out:
// - a derived Party total (Max HP, Strength...) equal to what the game computes on load from the edited copy's base
//   stats and Sphere Grid (write_grid keeps them in step; the Base and grid rows already say what changed);
// - current HP/MP of a character whose grid stat bonus changed, lowered to the new Max HP/MP (write_grid's clamp);
// - any other derived field (Jecht's sphere count...) whose value apply_field_dependencies recomputes from the rest.
// A derived value set to anything else (an inconsistent total) still shows: the list never hides a real difference.
bool explained_change(GameKind g, const FieldDef& f, uint32_t before_v, uint32_t after_v, const std::vector<uint8_t>& edited,
                      const GridSync& sync) {
    int c = -1;
    std::string key;
    if (g == GameKind::FFX && sync.ok && party_field(f.id, c, key)) {
        if (f.derived)
            for (int k = 0; k < kStatCount; ++k)
                if (key == kTotalKeys[k]) return after_v == sync.predicted[c][k];
        if (key == "hp" || key == "mp") {
            const uint32_t max = sync.after[c][key == "hp" ? 0 : 1];
            return sync.bonus_changed[c] && after_v < before_v && after_v == max;
        }
    }
    if (!f.derived) return false;
    std::vector<uint8_t> probe = edited;  // undo just this field, then let the dependency pass recompute it
    if (set_field(f, probe, before_v) == SetResult::Rejected) return false;
    apply_field_dependencies(g, probe);
    uint32_t v = 0;
    return get_field(f, probe, v) && v == after_v;
}

// "Variable Steel (Tidus, weapon)", "Empty"
std::string piece_text(const EquipmentPiece& p) {
    if (!p.present) return "Empty";
    const char* who = equipment_character_name(p.owner);
    return p.name + " (" + (who ? who : "?") + (p.type ? ", armor)" : ", weapon)");
}
}  // namespace

std::vector<Change> describe_changes(GameKind g, const std::vector<uint8_t>& orig, const std::vector<uint8_t>& edited) {
    std::vector<Change> out;
    if (g == GameKind::Unknown) return out;
    uint32_t a = gil_of(g, orig), b = gil_of(g, edited);
    if (a != b) out.push_back({"Gil", group_digits(a), group_digits(b)});

    // occupied slots of either copy, in slot order; a slot occupied on one side only is "Empty" on the other
    std::map<int, ItemSlot> before_slots, after_slots;
    for (const auto& it : list_items(g, orig)) before_slots[it.slot] = it;
    for (const auto& it : list_items(g, edited)) after_slots[it.slot] = it;
    std::map<int, bool> slots;
    for (const auto& s : before_slots) slots[s.first] = true;
    for (const auto& s : after_slots) slots[s.first] = true;
    auto text = [](const ItemSlot& it) { return it.name + " x" + std::to_string(it.qty); };
    // one row per changed slot; a kind of change with more than kItemRowsPerKind slots (a bulk action) becomes one row
    enum Kind { Filled, Emptied, Replaced, Quantity, KindCount };
    struct Row {
        int kind;
        Change change;
        uint8_t qty_before, qty_after;
    };
    std::vector<Row> rows;
    size_t per_kind[KindCount] = {};
    for (const auto& s : slots) {
        auto b = before_slots.find(s.first), a = after_slots.find(s.first);
        const std::string label = "Item slot " + std::to_string(s.first + 1);
        Row r{};
        if (b == before_slots.end()) r = {Filled, {label, "Empty", text(a->second)}, 0, a->second.qty};  // slot filled
        else if (a == after_slots.end()) r = {Emptied, {label, text(b->second), "Empty"}, b->second.qty, 0};  // slot emptied
        else if (a->second.id != b->second.id) r = {Replaced, {label, text(b->second), text(a->second)}, b->second.qty, a->second.qty};
        else if (a->second.qty != b->second.qty)
            r = {Quantity, {"Item (" + b->second.name + ")", std::to_string(b->second.qty), std::to_string(a->second.qty)},
                 b->second.qty, a->second.qty};
        else continue;
        ++per_kind[r.kind];
        rows.push_back(std::move(r));
    }
    bool emitted[KindCount] = {};
    for (const auto& r : rows) {
        const size_t n = per_kind[r.kind];
        if (n <= kItemRowsPerKind) { out.push_back(r.change); continue; }
        if (emitted[r.kind]) continue;
        emitted[r.kind] = true;  // the aggregated row takes the place of the kind's first slot
        bool same_before = true, same_after = true;
        for (const auto& o : rows)
            if (o.kind == r.kind) {
                same_before = same_before && o.qty_before == r.qty_before;
                same_after = same_after && o.qty_after == r.qty_after;
            }
        const std::string x = " (x" + std::to_string(n) + ")";
        const std::string qb = same_before ? std::to_string(r.qty_before) : "various";
        const std::string qa = same_after ? std::to_string(r.qty_after) : "various";
        if (r.kind == Filled) out.push_back({"Items added" + x, "Empty", same_after ? "x" + qa : "various"});
        else if (r.kind == Emptied) out.push_back({"Items removed" + x, "various", "Empty"});
        else if (r.kind == Replaced) out.push_back({"Item slots changed" + x, "various", "various"});
        else out.push_back({"Item quantities" + x, qb, qa});
    }
    if (g == GameKind::FFX2LM)  // the Last Mission item table (its own rows; list_items is empty for it)
        for (auto& c : lm_describe_changes(orig, edited)) out.push_back(std::move(c));
    if (g == GameKind::FFX)  // which piece a record holds (create_equipment); its values follow as field rows
        for (int i = 0; i < kEquipmentRecords; ++i) {
            EquipmentPiece a, b;
            if (!read_equipment(orig, i, a) || !read_equipment(edited, i, b)) break;
            if (a.present != b.present || a.index != b.index)
                out.push_back({"Equipment slot " + std::to_string(i), piece_text(a), piece_text(b)});
        }
    const size_t size = layout_for(g).file_size;
    if (orig.size() == size && edited.size() == size) {
        const GridSync sync = g == GameKind::FFX ? grid_sync_of(orig, edited) : GridSync{};
        for (const auto& f : all_fields(g)) {  // describe_field_changes minus the side effects (explained_change)
            uint32_t a = 0, b = 0;
            if (!get_field(f, orig, a) || !get_field(f, edited, b) || a == b) continue;
            if (explained_change(g, f, a, b, edited, sync)) continue;
            out.push_back({field_change_label(f), field_text(f, a), field_text(f, b)});
        }
    }
    if (g == GameKind::FFX)
        for (auto& c : describe_grid_changes(orig, edited)) out.push_back(std::move(c));
    if (g == GameKind::FFX2)
        for (auto& c : describe_story_changes(orig, edited)) out.push_back(std::move(c));
    return out;
}


size_t change_count(const Change& c) {
    const size_t open = c.label.rfind(" (x");
    if (open == std::string::npos) return 1;
    size_t n = 0, i = open + 3;
    for (; i < c.label.size() && std::isdigit(static_cast<unsigned char>(c.label[i])); ++i) n = n * 10 + (c.label[i] - '0');
    return n && i < c.label.size() && (c.label[i] == ')' || c.label[i] == ',') ? n : 1;
}

}  // namespace ffxsm

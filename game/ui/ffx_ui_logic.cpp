// SPDX-License-Identifier: MIT
// GAME FILE. FFXSM's own UI decisions (group screens, bulk actions, items, story, Last Mission); the shared ones are in
// framework/app/logic/ui_logic.cpp. Moved here from app_common/src/logic/ui_logic.cpp in the template migration.
#include "ffx_ui_logic.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "ffxsm/edit.h"
#include "ffxsm/equipment.h"

using namespace ffxsm;
using ffsm::Change;
using ffsm::group_digits;

namespace uilogic {

namespace {
bool starts_with(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }
bool ends_with(const std::string& s, const char* suf) {
    size_t n = std::strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}
bool is_stat_block(const std::vector<const FieldDef*>& fs) {
    for (auto* f : fs)
        if (ends_with(f->id, ".base_hp") || ends_with(f->id, ".bonus_hp")) return true;
    return false;
}
void collect_fields(GameKind g, const std::string& path, std::vector<const FieldDef*>& out) {
    for (auto* f : fields_in_group(g, path)) out.push_back(f);
    for (const auto& s : field_groups(g, path)) collect_fields(g, path + "/" + s, out);
}
size_t visible_count(GameKind g, const std::string& path) {
    size_t n = 0;
    for (auto* f : fields_in_group(g, path)) n += !f->derived;
    return n;
}
const char* const kPendingTail = "\n\nIt stays pending until you write the save.";
}  // namespace

const char* const kProgressionWarning =
    "WARNING: Progression is the story-progress counter. A wrong value can break the story or soft-lock the game. "
    "Change it only if you know exactly what you are doing (what each value means has not been researched yet).";

const char* const kStoryWarning =
    "WARNING: marking events done without playing them can skip scenes, rewards or whole quests, and can break events "
    "that depend on them later. Use it to fix a missed event, and keep the backup.";


// ---- group plan ----

void refresh_plan(GroupPlan& p, GameKind g, const Bytes& work) {
    const std::string& path = p.path;
    p.aeon_links.clear();
    if (starts_with(path, "Aeons/")) {
        const std::string name = path.substr(6);
        const auto aeons = field_groups(g, "Aeons");
        int idx = 0;
        for (size_t i = 0; i < aeons.size(); ++i)
            if (aeons[i] == name) idx = static_cast<int>(i);
        for (int armor = 0; armor < 2; ++armor) {
            int rec = equipped_record(work, 8 + idx, armor != 0);
            EquipmentPiece piece;
            if (rec >= 0 && read_equipment(work, rec, piece) && !piece.name.empty())
                p.aeon_links.push_back({armor ? "Armor" : "Weapon", piece.name, "Equipment/Slot " + std::to_string(rec)});
        }
        const std::string abil = "Aeon Abilities/" + name;
        p.aeon_links.push_back({"Learned abilities", std::to_string(fields_in_group(g, abil).size()), abil});
    }
    if (p.equipment_list) {
        p.equipment.clear();
        for (const auto& piece : list_equipment(work)) {
            if (piece.owner > 6) continue;  // the aeons' own pieces are on their Aeons page
            p.equipment.push_back({piece.name, std::string(equipment_character_name(piece.owner)) + (piece.type ? ", armor" : ", weapon"),
                                   "Equipment/Slot " + std::to_string(piece.slot)});
        }
    }
    // title (UI_LOGIC 1.3): top level = the name; deeper = "<leaf> (<parent path>)"; equipment slot = the piece's name
    size_t cut = path.rfind('/');
    p.title = cut == std::string::npos ? path : path.substr(cut + 1) + " (" + path.substr(0, cut) + ")";
    if (starts_with(path, "Equipment/Slot ")) {
        EquipmentPiece piece;
        if (read_equipment(work, std::atoi(path.c_str() + 15), piece) && !piece.name.empty()) p.title = piece.name;
    }
}

GroupPlan plan_group(GameKind g, const std::string& path, const Bytes& work) {
    GroupPlan p;
    p.path = path;
    p.progression_warning = g == GameKind::FFX && path == "General";
    p.equipment_list = path == "Equipment";
    refresh_plan(p, g, work);
    if (p.equipment_list) return p;  // nothing else on that page

    for (const auto& s : field_groups(g, path)) {
        const std::string child = path + "/" + s;
        size_t ng = field_groups(g, child).size();
        p.subgroups.push_back({s, ng ? std::to_string(ng) + " groups" : std::to_string(visible_count(g, child)) + " values", child});
    }
    if (!p.subgroups.empty() && g == GameKind::FFX2 && starts_with(path, "Abilities/") && path.find('/', 10) == std::string::npos) {
        collect_fields(g, path, p.below);
        p.subgroup_actions.push_back({Action::LearnAllChar, "Learn all abilities", "AP to the maximum, every dressphere"});
        p.subgroup_actions.push_back({Action::ResetAllApChar, "Reset all AP", "every dressphere"});
    }

    for (auto* f : fields_in_group(g, path))
        if (!f->derived) p.fields.push_back(f);  // derived values are recomputed by the game
    for (auto* f : p.fields) ((f->kind == FieldKind::Number || f->kind == FieldKind::Float) ? p.numbers : p.options).push_back(f);
    for (auto* f : p.fields) p.toggles += f->kind == FieldKind::Toggle;
    const bool stat_block = is_stat_block(p.fields);
    p.numbers_header = stat_block ? (starts_with(path, "Aeons") ? "Aeon bonuses (added to the stats the game computes) and values"
                                                                : "Base stats (the game adds the Sphere Grid on top) and values")
                                  : "Values";
    if (g == GameKind::FFX2LM && path == "Character")
        p.numbers_header = "Base values (the status screen's Overall adds the equipped dresspheres' bonuses)";
    if (p.fields.empty()) return p;
    if (p.toggles >= 4) {
        p.actions.push_back({Action::SetAllToggles, "Set all", "turn every option on"});
        p.actions.push_back({Action::ClearAllToggles, "Clear all", "turn every option off"});
    }
    if (g == GameKind::FFX2) {
        const bool ability_page = starts_with(path, "Abilities/");
        if (ability_page) {
            p.actions.push_back({Action::LearnAll, "Learn all", "AP to the maximum"});
            p.actions.push_back({Action::ResetAllAp, "Reset all AP", "back to 0"});
        } else if (path == "Collections/Dresspheres") {
            p.actions.push_back({Action::AddAllDresspheres, "Add all (99)", "99 of each"});
            p.actions.push_back({Action::ClearAllDresspheres, "Clear all", "back to 0"});
        } else if (starts_with(path, "Characters/")) {
            p.actions.push_back({Action::MaxFfx2Character, "Max all stats", "HP 99.999, MP 999, stats 255"});
        }
    }
    if (g == GameKind::FFX2LM && path == "Character")
        p.actions.push_back({Action::MaxFfx2Character, "Max all stats", "HP 9.999, MP 999, stats 255"});
    if (stat_block) p.actions.push_back({Action::MaxAllStats, "Max all stats", "HP 99.999, MP 999, stats 255"});
    return p;
}

Confirm action_confirm(const GroupPlan& p, Action a) {
    const std::string who = p.path.size() > 10 ? p.path.substr(10) : p.path;  // "Abilities/<who>"
    switch (a) {
        case Action::SetAllToggles: return {"Set all " + std::to_string(p.toggles) + " options here?" + kPendingTail, "Set"};
        case Action::ClearAllToggles: return {"Clear all " + std::to_string(p.toggles) + " options here?" + kPendingTail, "Clear"};
        case Action::LearnAllChar: return {"Learn every ability of " + who + "?" + kPendingTail, "Learn"};
        case Action::ResetAllApChar: return {"Reset the AP of every ability of " + who + "?" + kPendingTail, "Reset"};
        case Action::LearnAll: return {std::string("Learn every ability here (AP to the maximum)?") + kPendingTail, "Learn"};
        case Action::ResetAllAp: return {std::string("Reset the AP of every ability here?") + kPendingTail, "Reset"};
        case Action::AddAllDresspheres: return {std::string("Add every dressphere (99 each)?") + kPendingTail, "Add"};
        case Action::ClearAllDresspheres: return {std::string("Clear every dressphere count?") + kPendingTail, "Clear"};
        case Action::MaxFfx2Character:
            return {"Set HP, MP (current and maximum) and every stat to their maximum?\nLevel and experience stay as they are. "
                    "The game may recompute some values on a level-up." + std::string(kPendingTail), "Max all"};
        case Action::MaxAllStats:
            return {"Set HP to 99.999, MP to 999 and every stat to 255 here (the base values; the game adds the rest)?" +
                        std::string(kPendingTail), "Max all"};
    }
    return {"?", "OK"};
}

namespace {
void numbers_to(const std::vector<const FieldDef*>& fs, Bytes& work, bool to_max) {
    for (auto* f : fs)
        if (f->kind == FieldKind::Number && !f->derived) set_field(*f, work, to_max ? f->max : f->min);
}
// FFX "Max all stats": HP 99.999, MP 999, the 8 stats 255 (base block for characters, bonus block for aeons).
void max_all_ffx(const std::vector<const FieldDef*>& fs, Bytes& work) {
    static const char* const stats[] = {"strength", "defense", "magic", "magic_defense", "agility", "luck", "evasion", "accuracy"};
    for (auto* f : fs) {
        if (f->kind != FieldKind::Number || f->derived) continue;
        std::string name = f->id.substr(f->id.rfind('.') + 1);
        if (name.compare(0, 5, "base_") == 0) name.erase(0, 5);
        else if (name.compare(0, 6, "bonus_") == 0) name.erase(0, 6);
        if (name == "hp") set_field(*f, work, 99999);
        else if (name == "mp") set_field(*f, work, 999);
        else
            for (const char* st : stats)
                if (name == st) set_field(*f, work, 255);
    }
}
// FFX-2: every Number except level and experience (they stay consistent with each other) to its max.
void max_ffx2_character(const std::vector<const FieldDef*>& fs, Bytes& work) {
    for (auto* f : fs) {
        if (f->kind != FieldKind::Number) continue;
        const std::string name = f->id.substr(f->id.rfind('.') + 1);
        if (name == "level" || name == "experience") continue;
        set_field(*f, work, f->max);
    }
}
}  // namespace

void run_action(GameKind g, const GroupPlan& p, Action a, Bytes& work) {
    switch (a) {
        case Action::SetAllToggles:
        case Action::ClearAllToggles:
            for (auto* f : p.fields)
                if (f->kind == FieldKind::Toggle) set_field(*f, work, a == Action::SetAllToggles ? 1 : 0);
            break;
        case Action::LearnAllChar: numbers_to(p.below, work, true); break;
        case Action::ResetAllApChar: numbers_to(p.below, work, false); break;
        case Action::LearnAll:
        case Action::AddAllDresspheres: numbers_to(p.fields, work, true); break;
        case Action::ResetAllAp:
        case Action::ClearAllDresspheres: numbers_to(p.fields, work, false); break;
        case Action::MaxFfx2Character: max_ffx2_character(p.fields, work); break;
        case Action::MaxAllStats: max_all_ffx(p.fields, work); break;
    }
    apply_field_dependencies(g, work);
}

std::vector<std::string> mods_grid_group_names(GameKind g) {
    std::vector<std::string> out;
    for (const auto& name : field_groups(g, "")) {
        if (name == "Aeon Abilities") continue;  // reached from each aeon's own page
        if (g == GameKind::FFX && name == "Config") continue;  // the game's own Config menu sets these: not a mod
        out.push_back(name);
    }
    return out;
}

std::vector<Link> mods_grid_groups(GameKind g, const Bytes& work) {
    std::vector<Link> out;
    for (const auto& name : mods_grid_group_names(g)) {
        size_t n = field_groups(g, name).size();
        if (name == "Equipment") {
            n = 0;
            for (const auto& p : list_equipment(work)) n += p.owner <= 6;  // the characters' pieces
        } else if (n == 0) {
            n = visible_count(g, name);  // a group of plain values: how many are shown
        }
        out.push_back({name, std::to_string(n), name});
    }
    return out;
}

std::string choice_note(GameKind g, const FieldDef& def, uint32_t v, const Bytes& work) {
    if (def.group != "Formation" || v == 0xFF) return "";
    for (auto* other : fields_in_group(g, def.group)) {  // the same character in another formation slot?
        uint32_t ov = 0;
        if (other->id != def.id && get_field(*other, work, ov) && ov == v)
            return field_text(def, v) + " is now in two formation slots (" + def.label + " and " + other->label +
                   "). Duplicate characters are allowed, but the game may not like it.";
    }
    return "";
}

std::vector<Milestone> story_milestones() {
    return {
        {"Game start (Zanarkand)", "132 / 0 / 0"},
        {"After the Kilika sending", "152 / 1 / 302"},
        {"Luca, laughing scene", "107 / 1 / 630"},
        {"After the Chocobo Eater (Mi'ihen Highroad)", "131 / 3 / 922"},
        {"Bevelle, Passage of Cleansing", "305 / 2 / 2130"},
        {"Ending, before the final sending", "325 / 0 / 3400"},
        {"Note", "from community notes, not verified here; Progress must match Room and Spawn"},
    };
}

bool adjust_item(GameKind g, Bytes& work, int slot, int delta) {
    for (const auto& cur : list_items(g, work)) {
        if (cur.slot != slot) continue;
        int q = cur.qty + delta;
        q = q < 0 ? 0 : q > kItemMax ? kItemMax : q;
        if (q == cur.qty) return false;
        return set_item_qty(g, work, slot, static_cast<uint8_t>(q));
    }
    return false;
}

ItemBulkText item_bulk_text(ItemBulk b, const ItemBulkCounts& c, unsigned max_qty) {
    ItemBulkText t;
    const std::string max = std::to_string(max_qty);
    auto items = [](size_t n) { return std::to_string(n) + (n == 1 ? " item" : " items"); };
    switch (b) {
        case ItemBulk::SetAllMax:
            t.label = "Set all owned to " + max;
            t.detail = c.below_max ? std::to_string(c.below_max) + " below " + max : "all at " + max;
            t.possible = c.below_max > 0;
            t.text = !c.owned ? "There are no items to change."
                     : !c.below_max ? "Every owned item already has " + max + "."
                                    : "Set the quantity of " + items(c.below_max) + " to " + max + "?" +
                                          (c.owned > c.below_max ? " (" + std::to_string(c.owned - c.below_max) + " already have " + max + ".)" : "");
            t.button = "Set " + items(c.below_max) + " to " + max;
            break;
        case ItemBulk::AddMissing:
            t.label = "Add every item x" + max;
            t.detail = c.missing ? std::to_string(c.missing) + " missing" : "none missing";
            t.possible = c.addable > 0;
            if (!c.missing) t.text = "Every item is already in the list.";
            else if (!c.empty) t.text = std::to_string(c.missing) + " items are missing, but the list has no empty slot.";
            else {
                t.text = "Add " + items(c.addable) + " you do not have yet, with quantity " + max + ", into the first " +
                         std::to_string(c.addable) + " empty slots (in the game's item order)? Items you own keep their quantity.";
                if (c.addable < c.missing)
                    t.text += " Only " + std::to_string(c.addable) + " of the " + std::to_string(c.missing) + " missing items fit.";
            }
            t.button = "Add " + items(c.addable);
            break;
        case ItemBulk::ClearAll:
            t.label = "Clear all items";
            t.detail = std::to_string(c.owned) + " owned";
            t.possible = c.owned > 0;
            t.text = c.owned ? "Remove all " + items(c.owned) + "? Every slot becomes Empty." : "There are no items to clear.";
            t.button = "Clear " + items(c.owned);
            break;
    }
    return t;
}

size_t run_item_bulk(GameKind g, ItemBulk b, Bytes& work) {
    switch (b) {
        case ItemBulk::SetAllMax: return set_all_items_qty(g, work, kItemMax);
        case ItemBulk::AddMissing: return add_missing_items(g, work, kItemMax);
        case ItemBulk::ClearAll: return clear_all_items(g, work);
    }
    return 0;
}

// ---- saves / detail ----

// ---- FFX-2 Last Mission ----

ItemBulkText lm_item_bulk_text(ItemBulk b, const ItemBulkCounts& c) {
    ItemBulkText t = item_bulk_text(b, c, kLmQtyMax);
    if (b == ItemBulk::ClearAll && c.owned) t.text += " Dresspheres and accessories stay.";
    return t;
}

size_t run_lm_item_bulk(ItemBulk b, Bytes& work) {
    switch (b) {
        case ItemBulk::SetAllMax: return lm_set_all_qty(work, kLmQtyMax);
        case ItemBulk::AddMissing: return lm_add_missing_items(work, kLmQtyMax);
        case ItemBulk::ClearAll: return lm_clear_all_items(work);
    }
    return 0;
}

std::string lm_slot_label(const LmSlot& s) {
    const std::string n = std::to_string(s.slot + 1) + " - ";
    if (s.empty) return n + "Empty";
    if (s.e.kind() == LmKind::Dressphere) return n + lm_type_name(s.e.type) + " Lv." + std::to_string(s.e.level);
    return n + lm_type_name(s.e.type);
}

std::string lm_slot_detail(const LmSlot& s) {
    if (s.empty) return "";
    switch (s.e.kind()) {
        case LmKind::Item: return lm_item_single_use(s.e.type) ? std::string("no quantity") : std::to_string(s.e.qty);
        case LmKind::Dressphere: return lm_equip_text(s.e.qty);
        case LmKind::Accessory: return "accessory";
        default: return "?";
    }
}

std::string lm_new_dressphere_text(uint16_t type, const LmSphereStats& s, int slot) {
    std::array<uint32_t, 6> m{}, sub{};
    for (int i = 0; i < 6; ++i) { m[i] = s.main[i]; sub[i] = s.sub[i]; }
    std::string t = "Add " + lm_type_name(type) + " to slot " + std::to_string(slot + 1) + " (in the bag): level " + std::to_string(s.level) +
                    ", HP " + std::to_string(s.max_hp) + "/" + std::to_string(s.max_hp) + ", main bonus " + lm_stats_text(m) +
                    ", sub bonus " + lm_stats_text(sub) + ".\n\n";
    if (s.from_save) t += "The values are copied from the " + lm_type_name(type) + " you already have (the lowest level one).";
    else if (s.known) t += "These are the level-1 values of this dressphere in a sample save.";
    else t += "No " + lm_type_name(type) + " is known yet: level 1, HP 20 and no bonuses are a GUESS. Check it in the game and fix "
              "the values on the next page.";
    return t + kPendingTail;
}

std::string lm_stats_text(const std::array<uint32_t, 6>& s) {
    static const char* const kShort[6] = {"Str", "Mag", "Def", "MDef", "Acc", "Eva"};
    std::string out;
    for (int i = 0; i < 6; ++i) out += std::string(i ? ", " : "") + kShort[i] + " " + std::to_string(s[i]);
    return out;
}

std::string story_grid_detail(const StoryProgress& p) { return p.ok ? story_percent_text(p.tenths) : "-"; }

std::string story_overall_text(const StoryProgress& p) {
    if (!p.ok) return "-";
    return story_percent_text(p.tenths) + " (in game: " + std::to_string(p.game_percent) + " %)";
}

std::string story_count_text(const StoryCount& c) {
    return std::to_string(c.done) + " / " + std::to_string(c.total) + ", " + story_percent_text(story_share_tenths(c));
}

std::string story_chapter_detail(int chapter, const StoryCount& c) {
    const std::string n = std::to_string(c.done) + " / " + std::to_string(c.total);
    if (chapter == 0) return n + " (not counted in chapters)";
    return n + " (" + story_percent_text(story_share_tenths(c)) + "), story +" + story_percent_text(c.done * kStoryTenthsPerFlag);
}

std::string story_reference_text(int chapter, const std::string& location) {
    std::vector<int> segs;
    for (const StoryFlag* f : story_flags_at(chapter, location)) {
        bool seen = false;
        for (int s : segs) seen = seen || s == f->segment;
        if (!seen) segs.push_back(f->segment);
    }
    std::string out;
    for (int i : segs) {
        const StorySegment& s = story_segments()[i];
        if (s.share_tenths < 0 || s.cumulative_tenths < 0) continue;
        out += (out.empty() ? "" : ", ") + std::string("+") + story_percent_text(s.share_tenths) + " at " + story_percent_text(s.cumulative_tenths);
    }
    return out;
}

std::string story_flag_label(const StoryFlag& f) {
    return f.faction ? std::string(f.name) + " [" + story_faction_name(f.faction) + "]" : std::string(f.name);
}

StoryBulkText story_bulk_text(const Bytes& work, int chapter, const std::string& location, bool complete) {
    StoryBulkText t;
    Bytes probe = work;  // story_bulk takes a mutable buffer; a dry run does not change it
    const StoryBulk r = story_bulk(probe, chapter, location, complete, true);
    const std::string scope = location.empty() ? (chapter ? "chapter" : "page") : "location";
    t.label = (complete ? "Complete this " : "Clear this ") + scope;
    t.possible = r.changed > 0;
    t.detail = t.possible ? std::to_string(r.changed) + (complete ? " to mark done" : " to mark not done") : "nothing to do";
    const std::string where = story_scope_label(chapter, location);
    std::string skipped;
    if (complete && r.skipped_faction) {
        const int faction = work.size() > 8 + kStoryFactionPc ? work[8 + kStoryFactionPc] : 0;
        skipped = "\n" + std::to_string(r.skipped_faction) + " event(s) of " +
                  (faction == 1 || faction == 2 ? std::string("the other faction (not ") + story_faction_name(faction) + ")"
                                                : std::string("a faction branch (no faction chosen yet in this save)")) +
                  " stay as they are: both branches are never completed together.";
    }
    if (complete && r.skipped_alternative) skipped += "\nAlternative-path events are never completed in bulk.";
    if (!t.possible) {
        t.text = std::string("Nothing to change in ") + where + ": every event is already " + (complete ? "done" : "not done") +
                 (complete && (r.skipped_faction || r.skipped_alternative) ? " (or left out on purpose)." : ".") + skipped;
        return t;
    }
    if (complete)
        t.text = "Mark " + std::to_string(r.changed) + " event(s) of " + where + " as done?" + skipped + "\n\n" + kStoryWarning;
    else
        t.text = "Mark " + std::to_string(r.changed) + " event(s) of " + where +
                 " as not done (as in a new game)? The game may show those scenes again or block what depends on them.";
    t.text += kPendingTail;
    t.button = complete ? "Mark done" : "Clear";
    return t;
}

}  // namespace uilogic

// SPDX-License-Identifier: MIT
// GAME FILE. FFXSM's own toolkit-independent UI decisions (docs/UI_LOGIC.md): the group-screen row plan, bulk actions,
// items, story and Last Mission texts. The shared ones (pending text, confirm texts, history / restore helpers) are in
// framework/app/logic/ui_logic.hpp, in the same namespace.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/fields.h"
#include "ffxsm/lastmission.h"
#include "ffxsm/save.h"
#include "ffxsm/story.h"
#include "logic/ui_logic.hpp"

namespace uilogic {

using ffxsm::FieldDef;
using ffxsm::GameKind;

// ---- group screens (UI_LOGIC 2.1) ----
enum class Action {
    SetAllToggles, ClearAllToggles,            // >= 4 toggles
    LearnAllChar, ResetAllApChar,              // FFX-2 Abilities/<character> (every field below it)
    LearnAll, ResetAllAp,                      // FFX-2 Abilities/<character>/<dressphere>
    AddAllDresspheres, ClearAllDresspheres,    // FFX-2 Collections/Dresspheres
    MaxFfx2Character,                          // FFX-2 Characters/x, Last Mission Character
    MaxAllStats,                               // FFX stat block (Party/x, Aeons/x)
};
struct Link {
    std::string label, detail, path;  // path = group to open
};
struct ActionRow {
    Action action;
    std::string label, detail;
};
struct GroupPlan {
    std::string path, title;
    bool progression_warning = false;   // General: warning text + "Known story milestones"
    std::vector<Link> aeon_links;       // Aeons/<name>: Weapon, Armor, Learned abilities (Grid 3)
    bool equipment_list = false;        // Equipment: only the list of pieces (Grid 2), nothing else
    std::vector<Link> equipment;
    std::vector<Link> subgroups;        // Grid 3
    std::vector<ActionRow> subgroup_actions;  // "Actions" below the subgroups (FFX-2 Abilities/<character>)
    std::vector<const FieldDef*> fields;      // visible fields (derived ones are hidden)
    std::vector<const FieldDef*> numbers, options;
    std::string numbers_header;               // "Values" or the stat-block text
    std::vector<ActionRow> actions;           // "Actions" below the fields
    std::vector<const FieldDef*> below;       // every field below the path (character-level FFX-2 actions)
    size_t toggles = 0;
};
GroupPlan plan_group(GameKind g, const std::string& path, const Bytes& work);
// Parts of the plan that depend on the save's content (aeon equipment, equipment list, title of an equipment slot).
void refresh_plan(GroupPlan& p, GameKind g, const Bytes& work);

struct Confirm {
    std::string text, button;
};
Confirm action_confirm(const GroupPlan& p, Action a);
void run_action(GameKind g, const GroupPlan& p, Action a, Bytes& work);  // also applies the field dependencies

// Mods grid entries after Gil / Items / Sphere Grid: one per top-level group (not Aeon Abilities), detail = count.
std::vector<Link> mods_grid_groups(GameKind g, const Bytes& work);
std::vector<std::string> mods_grid_group_names(GameKind g);  // the same groups, names only (the grid's registrations)

// Choice note after a pick (Formation duplicate warning), "" for none.
std::string choice_note(GameKind g, const FieldDef& def, uint32_t value, const Bytes& work);

struct Milestone {
    std::string label, value;
};
std::vector<Milestone> story_milestones();
extern const char* const kProgressionWarning;

// ---- FFX-2 story (UI_LOGIC 1.6) ----
extern const char* const kStoryWarning;
// Mods grid cell detail and the overall line: "1.8 %" / "1.8 % (in game: 1 %)".
std::string story_grid_detail(const ffxsm::StoryProgress& p);
std::string story_overall_text(const ffxsm::StoryProgress& p);
// "9 / 126, 7.1 %" (x / y events of the scope and the share of the scope).
std::string story_count_text(const ffxsm::StoryCount& c);
// Chapter row: "9 / 126 (7.1 %), story +1.8 %"; the alternative paths: "0 / 8 (not counted in chapters)".
std::string story_chapter_detail(int chapter, const ffxsm::StoryCount& c);
// Reference walkthrough blocks of a location: "+1.8 % at 3.4 %, +0.6 % at 6.6 %" ("" when the reference gives none).
std::string story_reference_text(int chapter, const std::string& location);
// Row label of one flag: the name, plus " [Youth League]" / " [New Yevon]" for a faction branch.
std::string story_flag_label(const ffxsm::StoryFlag& f);
// Bulk row and its confirmation (story_bulk dry run): the row detail ("117 to mark done" / "nothing to do"), and
// either a confirmation (count, skipped faction rows, warning) or a message when there is nothing to change.
struct StoryBulkText {
    std::string label, detail;
    bool possible = false;
    std::string text, button;
};
StoryBulkText story_bulk_text(const Bytes& work, int chapter, const std::string& location, bool complete);

// ---- items ----
bool adjust_item(GameKind g, Bytes& work, int slot, int delta);  // quantity +-delta, clamped 0..99; true if changed

// Bulk rows at the top of the Items screen (edit.h does the work).
enum class ItemBulk { SetAllMax, AddMissing, ClearAll };
struct ItemBulkText {
    std::string label, detail;  // the row: "Set all owned to 99" / "80 below 99"
    bool possible = false;      // false: `text` is a message (nothing to do), no confirmation
    std::string text, button;   // confirmation (shows the count of slots it changes) or the message
};
ItemBulkText item_bulk_text(ItemBulk b, const ffxsm::ItemBulkCounts& c, unsigned max_qty = ffxsm::kItemMax);  // max_qty: 99 normal games, 20 Last Mission
size_t run_item_bulk(GameKind g, ItemBulk b, Bytes& work);  // slots changed

// ---- FFX-2 Last Mission (lastmission.h; UI_LOGIC 3.4b) ----
// The Items screen's bulk rows for the Last Mission table: item_bulk_text's rows (quantities 1-20), items only; the
// Clear row says that dresspheres and accessories stay.
ItemBulkText lm_item_bulk_text(ItemBulk b, const ffxsm::ItemBulkCounts& c);
size_t run_lm_item_bulk(ItemBulk b, Bytes& work);  // slots changed
// Slot cell: "3 - Basic Healing" + "3", "6 - Songstress Lv.1" + "equipped 2nd", "2 - Empty" + "".
std::string lm_slot_label(const ffxsm::LmSlot& s);
std::string lm_slot_detail(const ffxsm::LmSlot& s);
// Confirmation for a new dressphere: where it goes and where its values come from (a guess is said to be one).
std::string lm_new_dressphere_text(uint16_t type, const ffxsm::LmSphereStats& s, int slot);
// "Str 8, Mag 5, Def 10, MDef 8, Acc 12, Eva 4" (lm_overall_stats).
std::string lm_stats_text(const std::array<uint32_t, 6>& s);


}  // namespace uilogic

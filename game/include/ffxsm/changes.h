// SPDX-License-Identifier: MIT
// Human-readable difference between a save and its edited copy (shown to the user and written to the history).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ffsm/changes.h"
#include "ffxsm/save.h"

namespace ffxsm {

// The framework's change row and number helpers (framework/core/include/ffsm/changes.h). FFXSM's rows fill label,
// before and after; ffsm::game's describer (game/src/ffx_game.cpp) adds the summary kind and count.
using ffsm::Change;
using ffsm::format_change;  // "Gil: 6.589 > 9.999.999"
using ffsm::group_digits;   // 6911786 -> "6.911.786"
using ffsm::parse_amount;
// FFXSM builds its rows as {label, before, after}; kind and count keep their defaults until the describer sets them.
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

// Gil first, then items ordered by inventory slot ("Item (Potion): 43 > 98" for a quantity, "Item slot 5: Potion x3 >
// Ether x3" for another item, "Item slot 9: Empty > Elixir x1" / "...: Elixir x1 > Empty" for a slot filled / emptied;
// a kind of item change with more than kItemRowsPerKind slots, as after a bulk action, is one row in the place of its
// first slot: "Items added (x37): Empty > x99", "Items removed (x102): various > Empty", "Item slots changed (x12):
// various > various", "Item quantities (x95): various > 99" (a quantity shows when every slot of the row had it)),
// then (FFX-2 Last Mission) the item table rows (lastmission.h, lm_describe_changes), then (FFX) equipment records that now hold another piece ("Equipment slot 83: Empty > Longsword (Tidus, weapon)"),
// then table fields (fields.h) in table order, then the FFX Sphere Grid rows (grid.h, describe_grid_changes) or the
// FFX-2 story rows (story.h, describe_story_changes: one per flag, or one per location / chapter after a bulk action).
// The field rows are describe_field_changes minus side effects of another change of the same diff: derived Party
// totals equal to what the game computes from the edited base stats + Sphere Grid, current HP/MP clamped by
// write_grid's record sync, and other derived fields apply_field_dependencies recomputes. Direct edits (base stats,
// current HP set by hand, an inconsistent total) always show.
// Empty when nothing differs.
std::vector<Change> describe_changes(GameKind g, const std::vector<uint8_t>& orig, const std::vector<uint8_t>& edited);

constexpr size_t kItemRowsPerKind = 8;

// How many values a row stands for: N for an aggregated row ("Items added (x37)", "Sphere Grid node type (x5, 3 more
// kinds)"), else 1.
size_t change_count(const Change& c);



}  // namespace ffxsm

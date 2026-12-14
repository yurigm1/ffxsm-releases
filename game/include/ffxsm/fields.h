// SPDX-License-Identifier: MIT
// Table-driven field engine: every editable value of a save described by one FieldDef row
// (see docs/FIELD_ENGINE.md). Like edit.h it never touches the CRC: call fix_crc() once, after all edits.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/save.h"

namespace ffxsm {

// Float: an IEEE-754 float32 (little endian, width 4, no mask). Its value in get_field/set_field is the raw bit pattern,
// so a read value written back is lossless; min/max are the bit patterns of non-negative floats (float_bits()), whose
// unsigned order is the order of the floats. Use get_field_float/set_field_float to work with the number itself.
enum class FieldKind { Number, Toggle, Choice, Float };

// How field_text shows a Number: Seconds = "h:mm:ss" (hours not limited, "321:04:05").
enum class FieldUnit { None, Seconds };

struct ChoiceName {
    uint32_t value;
    const char* name;
};

struct FieldDef {
    std::string id;     // stable, never reused: "ffx.party.tidus.max_hp"
    std::string label;  // "Max HP"
    std::string group;  // "Party/Tidus" ('/' separates levels; a group holds fields or subgroups, not both)
    GameKind game = GameKind::Unknown;
    size_t offset = 0;  // absolute offset in the Switch file, 8-byte prefix included (same convention as Layout)
    uint8_t width = 1;  // 1, 2 or 4 bytes, little endian
    uint32_t mask = 0;  // 0 = the whole value; else only these bits (value = (raw & mask) >> lowest set bit)
    FieldKind kind = FieldKind::Number;
    uint32_t min = 0;   // always enforced by set_field
    uint32_t max = 0;
    const ChoiceName* choices = nullptr;  // Choice only: the allowed values and their names
    size_t choice_count = 0;
    bool derived = false;  // recomputed by the game on load or by apply_field_dependencies: readable, hidden from the UI
    FieldUnit unit = FieldUnit::None;  // Number only: display (field_text); values stay plain integers
};

// Bit pattern of a float32 and back (for Float rows: min/max, raw values).
uint32_t float_bits(float f);
float bits_float(uint32_t bits);

// Every field of a game, in table (display) order.
const std::vector<FieldDef>& all_fields(GameKind g);
const FieldDef* find_field(const std::string& id);  // nullptr if unknown

// Direct children of a group path in table order: field_groups(FFX, "") -> {"Party", "Aeons", ...},
// field_groups(FFX, "Party") -> {"Tidus", "Yuna", ...}.
std::vector<std::string> field_groups(GameKind g, const std::string& parent);
std::vector<const FieldDef*> fields_in_group(GameKind g, const std::string& group);  // exact group match

// False when the buffer is not a save of def.game (wrong size) or the def is broken.
bool get_field(const FieldDef& def, const std::vector<uint8_t>& data, uint32_t& out);

// Clamp policy (docs/FIELD_ENGINE.md):
//   Number, Toggle: out-of-range values are clamped to [min, max] and written; the result says Clamped.
//   Choice: a value that is not in the name table (or outside [min, max]) is Rejected; nothing is written.
//   Float: value = raw bits (see FieldKind). A negative float (sign bit) clamps to min, a NaN is Rejected, anything
//   above max (including +infinity) clamps to max.
//   Wrong buffer: Rejected, nothing is written.
// Only the bits of def.mask (or the def.width bytes) change; every other byte stays as it was.
enum class SetResult { Ok, Clamped, Rejected };
SetResult set_field(const FieldDef& def, std::vector<uint8_t>& data, int64_t value, uint32_t* written = nullptr);

// Float rows as numbers. get_field_float is false for a non-Float def or a wrong buffer. set_field_float clamps to
// [min, max] like set_field (NaN: Rejected); the value is rounded to the nearest float32. Non-Float defs: Rejected.
bool get_field_float(const FieldDef& def, const std::vector<uint8_t>& data, double& out);
SetResult set_field_float(const FieldDef& def, std::vector<uint8_t>& data, double value, double* written = nullptr);

// Values kept in step with other fields after any edit (a no-op on a consistent save; nothing for wrong-size buffers):
// FFX: the Al Bhed primer count and flags from the key item bits, Jecht's sphere count from its flags, the save preview
// playtime (PC 0x10) from the playtime (PC 0xFC), and for a Location (PC 0xFA) whose preview location (PC 0x18) does
// not match: the location's spawn point (PC 0xF8) and preview, as game-tools does when the location is set.
// FFX-2: the save preview play time (PC 0x10) from PC 0xFC, each character's dressphere copy (record +0x42) from the
// current dressphere (+0x22), the Al Bhed primer count (PC 0x11A6) from the primer bits.
// FFX-2 Last Mission: the save preview play time, and the second copy of the six base stats (PC 0x147A4) from the first
// (PC 0x14798).
void apply_field_dependencies(GameKind g, std::vector<uint8_t>& data);

// "9.999" (Number), "321:04:05" (Number with unit Seconds), "On"/"Off" (Toggle), the table name or "Unknown (0x12)"
// (Choice), "1.101" / "1.234,5" (Float: same grouping, ',' and up to 2 decimals).
std::string field_text(const FieldDef& def, uint32_t value);

// "Max HP (Party/Tidus)": the label used in the changes list and the history.
std::string field_change_label(const FieldDef& def);

// One Change per field whose value differs, in table order. Empty for wrong buffers.
std::vector<Change> describe_field_changes(GameKind g, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

}  // namespace ffxsm

namespace ffxsm::detail {
std::vector<FieldDef> ffx_field_table();  // game/src/fields_ffx.cpp (Party, Aeons, Overdrives) + the tables below
std::vector<FieldDef> ffx_events_fields();     // game/src/fields_ffx_events.cpp: Events / sidequests
std::vector<FieldDef> ffx_misc_fields();       // game/src/fields_ffx_misc.cpp: General, Key Items, Airship, Config
std::vector<FieldDef> ffx_blitz_fields();      // game/src/fields_ffx_blitz.cpp: Blitzball
std::vector<FieldDef> ffx_equip_fields();      // game/src/fields_ffx_equip.cpp: Equipment
std::vector<FieldDef> ffx_abilities_fields();  // game/src/fields_ffx_abilities.cpp: abilities learned by each aeon
std::vector<FieldDef> ffx2_collect_fields();   // game/src/fields_ffx2_collect.cpp: FFX-2 Collections, Abilities
std::vector<FieldDef> ffx2lm_fields();         // game/src/fields_ffx2lm.cpp: FFX-2 Last Mission (Character)

// FFX locations of the game-tools template (game/src/fields_ffx_misc.cpp): spawn point and save preview location of a
// Location value; nullptr if the template does not list it.
struct FfxLocation {
    uint16_t index;
    uint8_t spawn;
    uint16_t preview;
};
const FfxLocation* ffx_location(uint32_t index);
}  // namespace ffxsm::detail

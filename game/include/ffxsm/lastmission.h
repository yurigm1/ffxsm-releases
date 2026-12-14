// SPDX-License-Identifier: MIT
// FFX-2 Last Mission item table (GameKind::FFX2LM): consumables, dresspheres and (untested) accessories, one 0x48-byte
// entry each (docs/FFX2_LAST_MISSION_NOTES.md, "Item table"). Like edit.h it never touches the CRC: call fix_crc() once,
// after all edits. Every function refuses (BadSave) a buffer whose table is not consistent (lm_read), so an edit never
// builds on data it does not understand.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"

namespace ffxsm {

constexpr int kLmSlots = 40;                    // entries the file table can hold (read/validate)
constexpr int kLmMenuSlots = 20;                // item slots the game shows (owner: two item pages of 10): all editing, listing and bulk adds stay within these
constexpr int kLmEquipSlots = 5;                // dressphere positions on the status screen (1st = main)
constexpr uint32_t kLmNotEquipped = 0xFFFFFFFFu;  // a dressphere in the bag (and an empty slot / equip position)
constexpr uint32_t kLmQtyMax = 99;              // confirmed on the console: the game accepts 99 (two-digit numbers just draw with a space)
constexpr uint32_t kLmSphereLevelMax = 99;      // the guide's example dressphere is level 99
constexpr uint32_t kLmSphereHpMax = 9999;       // conservative (u32 in the file; the guide's level-99 Warrior has 763)
constexpr uint32_t kLmBonusMax = 255;           // conservative (u16; a level-16 sphere in the PC sample has 16)

enum class LmKind { Item, Dressphere, Accessory, Unknown };
LmKind lm_kind(uint16_t type);  // 0x20xx item, 0x50xx dressphere, 0x60xx accessory
struct LmType {
    uint16_t id;
    const char* name;
};
const std::vector<LmType>& lm_types(LmKind k);  // the names of the Cheat Engine table FFX-2LM.CT, in id order
std::string lm_type_desc(uint16_t type);        // the in-game description of an item / accessory / dressphere ("" if none)
bool lm_item_single_use(uint16_t type);           // potions 0x2001..0x2013: no quantity in the game menu, always 1
std::string lm_type_name(uint16_t type);        // "Basic Healing", "Gunner", "Item 0x202a" for an unknown id

extern const char* const kLmStatLabels[6];  // Strength, Magic, Defense, Magic Defense, Accuracy, Evasion (file order)

struct LmEntry {
    int index = -1;          // position in the table (entries are packed from index 0, in slot order)
    uint32_t pointer = 0;    // entry +0x00: the game's in-memory list pointer, written as it was (not used on load?)
    uint32_t uid = 0;        // +0x04: unique id; the slot list and the equip list refer to entries by it
    uint16_t type = 0;       // +0x08
    int slot = -1;           // +0x14: position in the item menu (0 = first)
    uint32_t status = 0;     // +0x18: 0 clear, 2 cursed, 4 bombed (CT names; read only)
    uint32_t qty = 0;        // +0x20: item quantity; dressphere: equip position 0-4 or kLmNotEquipped
    uint32_t level = 0;      // +0x24 dressphere level
    uint32_t hp = 0;         // +0x28 dressphere current HP
    uint32_t max_hp = 0;     // +0x2C dressphere max HP
    std::array<uint16_t, 6> main{};  // +0x30 bonus set used when this is the 1st dressphere
    std::array<uint16_t, 6> sub{};   // +0x3C bonus set used as 2nd-5th dressphere (half of main, rounded up, in every sample)
    LmKind kind() const { return lm_kind(type); }
    bool equipped() const { return kind() == LmKind::Dressphere && qty < static_cast<uint32_t>(kLmEquipSlots); }
};

struct LmTable {
    bool ok = false;
    std::string error;                 // why the table is not consistent (ok false)
    std::vector<LmEntry> entries;      // the valid entries (count at PC 0x14820), table order
    std::array<uint32_t, kLmSlots> slot_uid{};       // PC 0x14824: uid per menu slot, kLmNotEquipped = empty
    std::array<uint32_t, kLmEquipSlots> equip_uid{};  // PC 0x148C4: uid per equip position
    const LmEntry* at_slot(int slot) const;
};
LmTable lm_read(const std::vector<uint8_t>& d);

// "Basic Healing x3", "Gunner Lv.1, equipped 1st", "Gunner Lv.1, in the bag", "Bandage (accessory)".
std::string lm_entry_text(const LmEntry& e);
std::string lm_equip_text(uint32_t pos);  // "equipped 1st" .. "equipped 5th", "in the bag"

// The 40 menu slots, empty ones included (ItemSlot-like rows for the Items screen).
struct LmSlot {
    int slot = 0;
    bool empty = true;
    LmEntry e;
};
std::vector<LmSlot> lm_slots(const std::vector<uint8_t>& d);  // empty when the table is not consistent
int lm_first_empty_slot(const std::vector<uint8_t>& d);       // -1: none (or not consistent)

enum class LmResult { Ok, BadSave, BadSlot, SlotTaken, SlotEmpty, TableFull, UnknownType, WrongKind, Equipped };
const char* lm_result_text(LmResult r);  // user-facing sentence

// Creating an entry (lm_add_item / lm_add_dressphere): the entry goes to the table position of its slot (entries stay
// in slot order like in both samples), with uid = highest uid + 1, pointer = highest pointer + 0x48 (looks like the
// game's own; its use is unknown), status 0, every other field 0 (the game's freshly made entries are all zero); the
// slot list gets the uid and the count goes up.
LmResult lm_add_item(std::vector<uint8_t>& d, int slot, uint16_t type, uint32_t qty);  // items 1..kLmQtyMax; accessories
                                                                                        // (untested): equip = not equipped
struct LmSphereStats {
    uint32_t level = 1, max_hp = 0;
    std::array<uint16_t, 6> main{}, sub{};
    bool from_save = false;   // copied from a dressphere of the same type in the save
    bool known = false;       // from_save or one of the level-1 values seen in the samples (Gunner, Songstress, Warrior)
};
// Defaults for a new dressphere of `type`: the lowest-level one of the same type in the save (HP full), else the
// level-1 values the Switch sample shows, else level 1, max HP 20, no bonuses (known = false: a guess).
LmSphereStats lm_sphere_defaults(const std::vector<uint8_t>& d, uint16_t type);
LmResult lm_add_dressphere(std::vector<uint8_t>& d, int slot, uint16_t type, const LmSphereStats& s);  // in the bag, HP full
LmResult lm_remove(std::vector<uint8_t>& d, int slot, bool unequip = false);  // an equipped dressphere is refused (Equipped) unless unequip: then its equip position is cleared too (UNTESTED in the game)
LmResult lm_set_qty(std::vector<uint8_t>& d, int slot, uint32_t qty);  // items only, clamped to 1..kLmQtyMax
LmResult lm_set_item_type(std::vector<uint8_t>& d, int slot, uint16_t type);  // an item slot to another item (keeps qty, uid)

enum class LmSphereValue { Level, Hp, MaxHp, Main, Sub };
// Clamped: level 1..99, max HP 1..9999 (HP lowered to it), HP 0..max HP, bonuses 0..255. Main with follow_sub also
// writes the sub value (main + 1) / 2, the relation of every dressphere in both samples.
LmResult lm_set_sphere(std::vector<uint8_t>& d, int slot, LmSphereValue v, int stat, uint32_t value, bool follow_sub = false);
uint32_t lm_sphere_value(const LmEntry& e, LmSphereValue v, int stat);

// The status screen's "Overall" stats: base stats + the 1st dressphere's main set + every other equipped one's sub set.
std::array<uint32_t, 6> lm_overall_stats(const std::vector<uint8_t>& d);

// Items screen bulk rows (counts and texts reuse edit.h's ItemBulkCounts / ui_logic's item_bulk_text): items only,
// dresspheres and accessories are never touched. "missing" = item types (lm_types(Item)) held by no slot.
ItemBulkCounts lm_item_counts(const std::vector<uint8_t>& d);
size_t lm_set_all_qty(std::vector<uint8_t>& d, uint32_t qty);
size_t lm_add_missing_items(std::vector<uint8_t>& d, uint32_t qty);  // free slots in order, item names in id order
size_t lm_clear_all_items(std::vector<uint8_t>& d);
bool lm_adjust_qty(std::vector<uint8_t>& d, int slot, int delta);  // +-delta clamped to 1..kLmQtyMax ; true if changed (never for single-use items)

// Changes list rows (changes.h describe_changes, after Gil): per slot "Item slot 4: Empty > Ether x1", "Item (Basic
// Healing, slot 4): 3 > 5", "Item slot 9: Gunner Lv.1, in the bag > Empty"; a kind with more than kItemRowsPerKind
// slots becomes one row ("Items added (x30): Empty > x99"); then per dressphere value "Level (Gunner, item slot 10): 1 > 5",
// "Main bonus Strength (Gunner, item slot 10): 0 > 3".
std::vector<Change> lm_describe_changes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

}  // namespace ffxsm

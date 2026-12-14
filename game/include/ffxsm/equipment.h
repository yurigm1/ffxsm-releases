// SPDX-License-Identifier: MIT
// FFX equipment records: which piece a record holds, its owner, who wears it, the weapon/armor each character wears,
// and creating a new piece in a free record. The editable parts of a record (attack, critical hit, slots, appearance, abilities) are field
// rows "ffx.equipment.<n>.*" (game/src/fields_ffx_equip.cpp).
// Logic and tables: RyudoSynbios/game-tools-collection (MIT), template final-fantasy-x/saveEditor, utils.ts
// getEquipmentIndex()/getEquipmentNames(); tables generated into game/generated/ffx_equip.inc.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ffxsm {

constexpr int kEquipmentRecords = 200;

struct EquipmentPiece {
    int slot = 0;                // record index 0..199 (the number a character record points to)
    bool present = false;        // status byte != 0 (the game keeps stale bytes in free records)
    uint8_t status = 0;
    uint16_t name_id = 0;        // u16 at +0x00 (0x50xx; 0 for the aeons' and Seymour's pieces)
    uint8_t owner = 0;           // character index (0 Tidus .. 6 Rikku, 7 Seymour, 8 Valefor .. 17 Mindy)
    uint8_t type = 0;            // 0 weapon, 1 armor
    uint8_t equipped_by = 0xFF;  // character index, 0xFF = nobody
    uint32_t index = 0xFFFFF;    // template index: owner << 12 | type << 8 | low byte of name_id; 0xFFFFF = free record
    std::string name;            // "Caladbolg"; "" for a free record; "Equipment 0x1234" if not in the name table
};

// False for a buffer that is not an FFX save or a slot outside 0..199.
bool read_equipment(const std::vector<uint8_t>& data, int slot, EquipmentPiece& out);
std::vector<EquipmentPiece> list_equipment(const std::vector<uint8_t>& data);  // present records only, slot order

// Template name of an index (owner << 12 | type << 8 | name byte): nullptr if unknown.
const char* equipment_name(uint32_t index);
// "Tidus" .. "Mindy", "-" for 0xFF, nullptr otherwise.
const char* equipment_character_name(uint8_t character);

// Record index of the weapon / armor worn by a character (0..17, party then aeons). -1 for a wrong buffer or character.
int equipped_record(const std::vector<uint8_t>& data, int character, bool armor);

// ---- Creating a piece in a free record (GitHub issue #1) ----
// Record layout (template overrideSetInt "equipment-" + every party piece of the four fixtures, 299 records):
//   +0x00 u16 name id 0x5000 | name byte   +0x02 status 1        +0x03 0x04 for a celestial weapon, else 0
//   +0x04 owner  +0x05 type  +0x06 equipped by (0xFF)  +0x07 0   +0x08 1, celestial 0x11/0x12/0x13 by owner
//   +0x09 0x10 ("Attack")  +0x0A 3 (critical %, some found pieces have 6)  +0x0B slots  +0x0C appearance
//   +0x0D 0x40   +0x0E..0x15 abilities, 0x00FF in every empty slot.
// The game keeps the pieces packed from record 0 (every fixture: records 0..n-1 used, n..199 free with stale
// bytes of sold pieces), so a piece is only ever created in the first free record. No count elsewhere in the save
// tracks the number of pieces (searched all four fixtures for u8/u16 = count, highest record, first free: none).

struct EquipmentChoice {
    uint8_t value;     // name byte (low byte of the name id) or appearance id
    std::string name;  // "Longsword"; "Buckler (0x6e)" when the same name exists twice for that owner and type
};
// Names the Create picker offers for a party character (0..6) and type (0 weapon, 1 armor), in table order. Excludes
// the name byte 0x01 of weapons (Brotherhood for Tidus, the starting weapons for the others: the game sets +0x03 =
// 0x08 on Brotherhood, a flag the template does not know). Empty for other owners.
std::vector<EquipmentChoice> equipment_name_choices(uint8_t owner, uint8_t type);
// Appearances of a party character's weapons or armors (template equipmentAppearancesGroups[owner * 2 + type]).
std::vector<EquipmentChoice> equipment_appearance_choices(uint8_t owner, uint8_t type);
// Appearance the Create flow proposes: the one named like the piece (celestial weapons), else the group's first.
uint8_t default_equipment_appearance(uint8_t owner, uint8_t type, uint8_t name);

// Lowest record with status 0, -1 when all 200 are used or the buffer is not an FFX save.
int first_free_equipment_slot(const std::vector<uint8_t>& data);

struct NewEquipment {
    uint8_t owner = 0;       // 0 Tidus .. 6 Rikku (the aeons and Seymour have one fixed piece each: refused)
    uint8_t type = 0;        // 0 weapon, 1 armor
    uint8_t name = 0;        // name byte, one of equipment_name_choices(owner, type)
    uint8_t appearance = 0;  // one of equipment_appearance_choices(owner, type)
    uint8_t slots = 4;       // 1..4 ability slots, all empty
};
enum class CreateEquipmentResult {
    Ok,
    NotFfx,         // buffer is not an FFX save
    BadSlot,        // slot outside 0..199
    SlotInUse,      // the record holds a piece
    NotFirstFree,   // a lower record is free: the game keeps pieces packed
    NoFreeSlot,     // all 200 records hold a piece
    BadOwner,       // not a party character
    BadType,
    UnknownName,    // not a name of that owner and type, or Brotherhood / starting weapon (name byte 0x01)
    BadAppearance,  // not an appearance of that owner and type
    BadSlots,       // not 1..4
    Duplicate,      // a celestial weapon the owner already has (the game has one per character)
};
// Writes a complete record (all 0x16 bytes, layout above) into `slot`, which must be the first free record. Nothing
// is written unless the result is Ok. Does not touch the CRC (fix_crc after all edits).
CreateEquipmentResult create_equipment(std::vector<uint8_t>& data, int slot, const NewEquipment& spec);
const char* create_equipment_error(CreateEquipmentResult r);  // one line for the user

// Undo of create_equipment: copies the record back from `orig` (the save as loaded). Only for a record that is free
// in `orig`, holds an unequipped piece in `data` and is the last piece (no piece after it: keeps them packed).
bool revert_created_equipment(std::vector<uint8_t>& data, const std::vector<uint8_t>& orig, int slot);

}  // namespace ffxsm

// SPDX-License-Identifier: MIT
// Editing of an in-memory save (Gil and item quantities). Does not touch the CRC:
// call fix_crc() once, after all edits.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/save.h"

namespace ffxsm {

constexpr uint8_t kItemMax = 99;

struct ItemSlot {
    int slot = 0;
    uint16_t id = 0;
    uint8_t qty = 0;
    std::string name;  // "Item 0x20xx" when the id is not in the name table; "Empty" for an empty slot
    bool empty = false;  // list_item_slots only: the slot holds no item (id 0x00FF, quantity 0 in real saves)
};

uint32_t gil_max(GameKind g);
bool set_gil(GameKind g, std::vector<uint8_t>& data, uint32_t gil);  // false if out of range
uint32_t get_gil(GameKind g, const std::vector<uint8_t>& data);    // 0 for a file of the wrong size

std::vector<ItemSlot> list_items(GameKind g, const std::vector<uint8_t>& data);  // occupied slots only
// Every slot the game's item list shows, empty ones included: the first item_capacity(g) slots (FFX 112, FFX-2 68: one
// per item type, the in-game list size; the FFX file has room for 256), plus any occupied slot past that.
std::vector<ItemSlot> list_item_slots(GameKind g, const std::vector<uint8_t>& data);
size_t item_capacity(GameKind g);
constexpr uint8_t kItemQtyNewSlot = 1;  // quantity an empty slot gets when an item is assigned to it
bool set_item_qty(GameKind g, std::vector<uint8_t>& data, int slot, uint8_t qty);  // slot must be occupied

struct ItemType {
    uint16_t id;
    const char* name;
};
const std::vector<ItemType>& item_types(GameKind g);  // every item the name table knows, in table order

// Changes which item a slot holds. An occupied slot keeps its quantity; an empty slot gets the item with quantity
// kItemQtyNewSlot. Duplicates are refused: two slots with the same item are never created.
enum class ItemTypeResult { Ok, BadSlot, UnknownItem, Duplicate };
ItemTypeResult set_item_type(GameKind g, std::vector<uint8_t>& data, int slot, uint16_t id);

// ---- long-list aids and bulk actions of the Items screen ----
// "Owned" = an occupied slot (whatever its quantity); "empty" = a free slot of list_item_slots.
enum class ItemFilter { All, Owned, Empty };
const char* item_filter_name(ItemFilter f);  // "All", "Owned only", "Empty only"
std::vector<ItemSlot> filter_item_slots(const std::vector<ItemSlot>& slots, ItemFilter f);
// Index in `slots` of the entry for file slot `slot`, -1 if it is not listed.
int item_list_index(const std::vector<ItemSlot>& slots, int slot);

int find_item_slot(GameKind g, const std::vector<uint8_t>& data, uint16_t id);  // slot holding the item, -1 if none
int first_empty_item_slot(GameKind g, const std::vector<uint8_t>& data);        // first free slot of the list, -1 if none
bool clear_item_slot(GameKind g, std::vector<uint8_t>& data, int slot);  // makes the slot empty (id 0x00FF, quantity 0)

struct ItemBulkCounts {
    size_t owned = 0;      // occupied slots
    size_t empty = 0;      // free slots of the list (list_item_slots)
    size_t below_max = 0;  // owned with a quantity under kItemMax: what set_all_items_qty(kItemMax) changes
    size_t missing = 0;    // item types (item_types) held by no slot
    size_t addable = 0;    // what add_missing_items adds: min(missing, empty)
};
ItemBulkCounts item_bulk_counts(GameKind g, const std::vector<uint8_t>& data);

// Each returns how many slots it changed (0: nothing changed, the data is untouched).
size_t set_all_items_qty(GameKind g, std::vector<uint8_t>& data, uint8_t qty);  // every owned slot; qty <= kItemMax
// Fills the free slots of the list in slot order with every item type no slot holds yet, in item_types order (the
// game's own item order), each with quantity `qty`; stops when the list has no free slot left. Never creates a duplicate;
// owned items keep their quantity.
size_t add_missing_items(GameKind g, std::vector<uint8_t>& data, uint8_t qty);
size_t clear_all_items(GameKind g, std::vector<uint8_t>& data);  // every owned slot becomes empty

// Next free slot file name for the game given every file name in the save: ffx_024, ffx2_main_002...
std::string next_slot_filename(GameKind g, const std::vector<std::string>& existing);

}  // namespace ffxsm

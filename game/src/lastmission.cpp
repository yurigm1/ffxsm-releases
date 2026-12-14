// SPDX-License-Identifier: MIT
// FFX-2 Last Mission item table (lastmission.h). Layout found on tests/fixtures/extra/ffx2_lastmission_001_switch (Switch,
// matches the owner's in-game item list and status screens) and the older PC sample ffx2_last_mission_001, with the field
// names of the Cheat Engine table FFX-2LM.CT (its in-memory item struct has the type at +8, slot +0x14, status +0x18,
// quantity +0x20, sphere level +0x24, HP +0x28; the saved entry has the same offsets from its start). PC offsets:
//   0x14820  u32 count of valid entries (13 on the Switch sample, 19 on the PC one)
//   0x14824  40 x u32 uid per menu slot, 0xFFFFFFFF = empty slot (40 = the table's room, see below)
//   0x148C4  5 x u32 uid per dressphere equip position (status screen: 5 rows), 0xFFFFFFFF = none
//   0x148D8  2 x u32 0xFFFFFFFF in both samples (accessory positions? unknown, never written)
//   0x1499C  40 entries x 0x48 bytes (to PC 0x154DC, where other data starts on the Switch sample), packed from entry 0
//            in slot order; entries past the count hold stale bytes (the PC sample has one) or zeros.
// Entry: +0x00 u32 in-memory pointer (0x4B21D0D8... on Switch, 0x0F4CA3E8... on PC: a runtime address), +0x04 u32 uid,
// +0x08 u16 type (+0x0A u16 0), +0x0C/+0x10 0, +0x14 u32 slot, +0x18 u32 status, +0x1C 0, +0x20 u32 quantity (items) or
// equip position (dresspheres: 0..4, 0xFFFFFFFF in the bag), +0x24 u32 level, +0x28 u32 HP, +0x2C u32 max HP, +0x30 6 x u16
// main bonus set, +0x3C 6 x u16 sub bonus set (stat order Str, Mag, Def, MDef, Acc, Eva). Item entries carry stale
// sphere-like bytes in +0x24.. (the game reuses memory); fresh ones (Dress Fusion Secrets, Weakening Poison) are zero.
#include "ffxsm/lastmission.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

namespace ffxsm {
namespace {

constexpr size_t kP = 8;  // Switch prefix
constexpr size_t kCount = 0x14820 + kP;
constexpr size_t kSlotList = 0x14824 + kP;
constexpr size_t kEquipList = 0x148C4 + kP;
constexpr size_t kTable = 0x1499C + kP;
constexpr size_t kEntrySize = 0x48;

const LmType kItems[] = {
    {0x2001, "Ether"}, {0x2002, "Turbo Ether"}, {0x2003, "Premiere Ether"}, {0x2004, "Elixir"}, {0x2005, "Antidote Drink"},
    {0x2006, "Echo Nectar"}, {0x2007, "Vision Ale"}, {0x2008, "Viper Extract"}, {0x2009, "Dark Oil"}, {0x200A, "Silence Juice"},
    {0x200B, "Esuna Salve"}, {0x200C, "Enhancing Potion"}, {0x200D, "Growth Tonic"}, {0x200E, "Evolutionary Water"},
    {0x200F, "Weakening Poison"}, {0x2010, "Regressive Venom"}, {0x2011, "De-evolving Ooze"}, {0x2012, "Wind Droplet"},
    {0x2013, "Yubimello"}, {0x2014, "Save Memo"}, {0x2015, "Fleeing Manual"}, {0x2016, "Restart Guide"}, {0x2017, "Tidying Up"},
    {0x2018, "Shop Guide"}, {0x2019, "Dress Shop Guide"}, {0x202A, "Quake Records"}, {0x202B, "The Quiet Life"},
    {0x202C, "Bedtime Novel"}, {0x201B, "Find Secret Rooms"}, {0x201D, "Selling Tips"},
    {0x201E, "Curse Breaking"}, {0x201F, "The Seeing Book"}, {0x2020, "Remaking Basics"}, {0x2021, "The Dressmaker"},
    {0x2022, "Copy Techniques"}, {0x2025, "Goon Bookmark"}, {0x2026, "Trap Evading Primer"}, {0x2027, "Notebook"},
    {0x2028, "Dress Fusion Secrets"}, {0x2029, "Demi Lexicon"}, {0x2030, "Hope: A Memoir"}, {0x2031, "Basic Healing"},
    {0x2032, "Invigorating Tales"}, {0x2033, "Essence of Healing"},
};
const LmType kSpheres[] = {
    {0x5001, "Gunner"}, {0x5002, "Gun Mage"}, {0x5003, "Alchemist"}, {0x5004, "Warrior"}, {0x5005, "Samurai"},
    {0x5006, "Dark Knight"}, {0x5007, "Berserker"}, {0x5008, "Songstress"}, {0x5009, "Black Mage"}, {0x500A, "White Mage"},
    {0x500B, "Thief"}, {0x500C, "Trainer"}, {0x500D, "Lady Luck"}, {0x500E, "Mascot"}, {0x500F, "Psychic"},
};
const LmType kAccessories[] = {
    {0x6001, "Bandage"}, {0x6002, "Pedometer"}, {0x6003, "Asuran Seal"}, {0x6004, "Waxing Moonstone"}, {0x6005, "Magic Lip Gloss"},
    {0x6006, "Larva Claw"}, {0x6007, "Spellspinner Ring"}, {0x6008, "Stealth Cape"}, {0x600B, "Swan Feather"},
    {0x600C, "Amazon Belt"}, {0x600E, "Valkyrie Nails"}, {0x6011, "Triple Tiara"}, {0x6013, "Ace Gloves"}, {0x6015, "Sniper Cuffs"},
    {0x6016, "Viper Fang"}, {0x6019, "Dusk Choker"}, {0x601A, "Master Leaf"}, {0x601B, "Thrifty Purse"}, {0x601D, "Sure Hands"},
    {0x601E, "Silver Spoon"}, {0x6020, "Growth Seed"}, {0x6023, "Armored Vest"}, {0x6024, "Soldier's Banana"},
    {0x6025, "Anti-Poison Mask"}, {0x6026, "Radiant Mascara"}, {0x6027, "Vigilance Mask"}, {0x6028, "Rune of Sanity"},
    {0x602A, "Longevity Charm"}, {0x602B, "Megaphone"}, {0x602C, "Flower Hairpin"}, {0x602D, "Fairy Socks"},
    {0x602F, "Windy Pedicure"}, {0x6030, "Fiendlord Sigil"}, {0x6032, "Purse Strings"}, {0x6033, "Body Chains"},
    {0x6034, "Hex Ward"}, {0x6035, "Safety Pouch"}, {0x6039, "Extinguisher Hood"}, {0x603A, "Heating Pad"},
    {0x603C, "Lightning Rod"}, {0x603D, "Fire King's Rod"}, {0x603E, "Ice Spirit Ring"}, {0x6040, "Ltng. Dragon Ring"},
    {0x6042, "Trap Sensor"}, {0x6043, "Ninja's Comb"}, {0x6044, "Moongoggles"}, {0x6045, "Sharp Spectacles"},
    {0x6048, "Thief's Card"}, {0x6049, "Member's Card"}, {0x604A, "VIP Card"}, {0x604B, "Special Pass"}, {0x604C, "Wristband"},
    {0x604D, "Witch Earrings"}, {0x604E, "Fighter Headband"}, {0x604F, "Spirit Emblem"}, {0x6050, "Third Eye Rune"},
    {0x6051, "Steel Sandals"},
};

// Level-1 dresspheres of the Switch sample (max HP, main set, sub set).
struct Level1 {
    uint16_t type;
    uint32_t max_hp;
    std::array<uint16_t, 6> main, sub;
};
const Level1 kLevel1[] = {
    {0x5001, 16, {0, 0, 1, 0, 2, 0}, {0, 0, 1, 0, 1, 0}},  // Gunner (two in the sample, equal)
    {0x5004, 34, {1, 0, 2, 0, 0, 0}, {1, 0, 1, 0, 0, 0}},  // Warrior
    {0x5008, 26, {0, 0, 1, 1, 0, 1}, {0, 0, 1, 1, 0, 1}},  // Songstress
};

uint32_t rd32(const std::vector<uint8_t>& d, size_t o) {
    return static_cast<uint32_t>(d[o]) | (static_cast<uint32_t>(d[o + 1]) << 8) | (static_cast<uint32_t>(d[o + 2]) << 16) |
           (static_cast<uint32_t>(d[o + 3]) << 24);
}
uint16_t rd16(const std::vector<uint8_t>& d, size_t o) { return static_cast<uint16_t>(d[o] | (d[o + 1] << 8)); }
void wr32(std::vector<uint8_t>& d, size_t o, uint32_t v) {
    for (int i = 0; i < 4; ++i) d[o + i] = static_cast<uint8_t>(v >> (8 * i));
}
void wr16(std::vector<uint8_t>& d, size_t o, uint16_t v) {
    d[o] = static_cast<uint8_t>(v);
    d[o + 1] = static_cast<uint8_t>(v >> 8);
}
size_t entry_at(int index) { return kTable + static_cast<size_t>(index) * kEntrySize; }

LmEntry read_entry(const std::vector<uint8_t>& d, int index) {
    const size_t b = entry_at(index);
    LmEntry e;
    e.index = index;
    e.pointer = rd32(d, b);
    e.uid = rd32(d, b + 0x04);
    e.type = rd16(d, b + 0x08);
    e.slot = static_cast<int>(rd32(d, b + 0x14));
    e.status = rd32(d, b + 0x18);
    e.qty = rd32(d, b + 0x20);
    e.level = rd32(d, b + 0x24);
    e.hp = rd32(d, b + 0x28);
    e.max_hp = rd32(d, b + 0x2C);
    for (int i = 0; i < 6; ++i) {
        e.main[i] = rd16(d, b + 0x30 + 2 * i);
        e.sub[i] = rd16(d, b + 0x3C + 2 * i);
    }
    return e;
}

// The dressphere fields of an entry (level .. sub set); the identity fields are written by add only.
void write_sphere_fields(std::vector<uint8_t>& d, const LmEntry& e) {
    const size_t b = entry_at(e.index);
    wr32(d, b + 0x24, e.level);
    wr32(d, b + 0x28, e.hp);
    wr32(d, b + 0x2C, e.max_hp);
    for (int i = 0; i < 6; ++i) {
        wr16(d, b + 0x30 + 2 * i, e.main[i]);
        wr16(d, b + 0x3C + 2 * i, e.sub[i]);
    }
}

bool size_ok(const std::vector<uint8_t>& d) { return d.size() == layout_for(GameKind::FFX2LM).file_size; }

const LmType* find_type(uint16_t type) {
    for (LmKind k : {LmKind::Item, LmKind::Dressphere, LmKind::Accessory})
        for (const auto& t : lm_types(k))
            if (t.id == type) return &t;
    return nullptr;
}

// Inserts a zeroed entry for `slot` at its sorted position and links it (uid, pointer, slot list, count). Returns the
// table index, -1 if the table is full.
int insert_entry(std::vector<uint8_t>& d, const LmTable& t, int slot, uint16_t type, uint32_t qty) {
    const int count = static_cast<int>(t.entries.size());
    if (count >= kLmSlots) return -1;
    int at = 0;
    uint32_t uid = 0, ptr = 0;
    for (const auto& e : t.entries) {
        at += e.slot < slot;
        uid = std::max(uid, e.uid);
        ptr = std::max(ptr, e.pointer);
    }
    std::memmove(&d[entry_at(at + 1)], &d[entry_at(at)], static_cast<size_t>(count - at) * kEntrySize);
    std::memset(&d[entry_at(at)], 0, kEntrySize);
    const size_t b = entry_at(at);
    wr32(d, b, count ? ptr + static_cast<uint32_t>(kEntrySize) : 0);
    wr32(d, b + 0x04, uid + 1);
    wr16(d, b + 0x08, type);
    wr32(d, b + 0x14, static_cast<uint32_t>(slot));
    wr32(d, b + 0x20, qty);
    wr32(d, kSlotList + 4 * static_cast<size_t>(slot), uid + 1);
    wr32(d, kCount, static_cast<uint32_t>(count + 1));
    return at;
}

LmResult check_free_slot(const LmTable& t, int slot) {
    if (!t.ok) return LmResult::BadSave;
    if (slot < 0 || slot >= kLmMenuSlots) return LmResult::BadSlot;
    if (t.at_slot(slot)) return LmResult::SlotTaken;
    if (t.entries.size() >= static_cast<size_t>(kLmSlots)) return LmResult::TableFull;
    return LmResult::Ok;
}

}  // namespace

const char* const kLmStatLabels[6] = {"Strength", "Magic", "Defense", "Magic Defense", "Accuracy", "Evasion"};

LmKind lm_kind(uint16_t type) {
    switch (type >> 12) {
        case 0x2: return LmKind::Item;
        case 0x5: return LmKind::Dressphere;
        case 0x6: return LmKind::Accessory;
        default: return LmKind::Unknown;
    }
}

const std::vector<LmType>& lm_types(LmKind k) {
    static const std::vector<LmType> items = [&] {
        std::vector<LmType> v(std::begin(kItems), std::end(kItems));
        std::sort(v.begin(), v.end(), [](const LmType& a, const LmType& b) { return a.id < b.id; });
        return v;
    }();
    static const std::vector<LmType> spheres(std::begin(kSpheres), std::end(kSpheres));
    static const std::vector<LmType> acc(std::begin(kAccessories), std::end(kAccessories));
    static const std::vector<LmType> none;
    return k == LmKind::Item ? items : k == LmKind::Dressphere ? spheres : k == LmKind::Accessory ? acc : none;
}

bool lm_item_single_use(uint16_t type) { return type >= 0x2001 && type <= 0x2013; }  // potions: no quantity in the game's menu (console screenshots)

std::string lm_type_name(uint16_t type) {
    if (const LmType* t = find_type(type)) return t->name;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s 0x%04x", lm_kind(type) == LmKind::Dressphere ? "Dressphere" : lm_kind(type) == LmKind::Accessory ? "Accessory" : "Item", type);
    return buf;
}

const LmEntry* LmTable::at_slot(int slot) const {
    for (const auto& e : entries)
        if (e.slot == slot) return &e;
    return nullptr;
}

LmTable lm_read(const std::vector<uint8_t>& d) {
    LmTable t;
    if (!size_ok(d)) { t.error = "not a Last Mission save (size)"; return t; }
    const uint32_t count = rd32(d, kCount);
    if (count > static_cast<uint32_t>(kLmSlots)) { t.error = "item count " + std::to_string(count) + " above 40"; return t; }
    for (int i = 0; i < kLmSlots; ++i) t.slot_uid[i] = rd32(d, kSlotList + 4 * static_cast<size_t>(i));
    for (int i = 0; i < kLmEquipSlots; ++i) t.equip_uid[i] = rd32(d, kEquipList + 4 * static_cast<size_t>(i));
    size_t listed = 0;
    for (uint32_t u : t.slot_uid) listed += u != kLmNotEquipped;
    if (listed != count) { t.error = "slot list holds " + std::to_string(listed) + " items, count says " + std::to_string(count); return t; }
    for (int i = 0; i < static_cast<int>(count); ++i) {
        LmEntry e = read_entry(d, i);
        const std::string at = "entry " + std::to_string(i) + ": ";
        if (e.type == 0 || rd16(d, entry_at(i) + 0x0A) != 0) { t.error = at + "no type"; return t; }
        if (e.slot < 0 || e.slot >= kLmSlots) { t.error = at + "slot out of range"; return t; }
        if (t.slot_uid[e.slot] != e.uid) { t.error = at + "slot list does not point to it"; return t; }
        for (const auto& o : t.entries)
            if (o.uid == e.uid || o.slot == e.slot) { t.error = at + "duplicate uid or slot"; return t; }
        if (e.kind() == LmKind::Dressphere) {
            if (e.qty != kLmNotEquipped && e.qty >= static_cast<uint32_t>(kLmEquipSlots)) { t.error = at + "bad equip position"; return t; }
            if (e.equipped() && t.equip_uid[e.qty] != e.uid) { t.error = at + "equip list does not point to it"; return t; }
        }
        t.entries.push_back(e);
    }
    for (int p = 0; p < kLmEquipSlots; ++p) {
        if (t.equip_uid[p] == kLmNotEquipped) continue;
        bool found = false;
        for (const auto& e : t.entries) found = found || (e.uid == t.equip_uid[p] && e.equipped() && e.qty == static_cast<uint32_t>(p));
        if (!found) { t.error = "equip position " + std::to_string(p + 1) + " points to no equipped dressphere"; return t; }
    }
    t.ok = true;
    return t;
}

std::string lm_equip_text(uint32_t pos) {
    static const char* const kOrd[kLmEquipSlots] = {"1st", "2nd", "3rd", "4th", "5th"};
    return pos < static_cast<uint32_t>(kLmEquipSlots) ? std::string("equipped ") + kOrd[pos] : "in the bag";
}

std::string lm_entry_text(const LmEntry& e) {
    switch (e.kind()) {
        case LmKind::Item: return lm_item_single_use(e.type) ? lm_type_name(e.type) : lm_type_name(e.type) + " x" + std::to_string(e.qty);
        case LmKind::Dressphere: return lm_type_name(e.type) + " Lv." + std::to_string(e.level) + ", " + lm_equip_text(e.qty);
        case LmKind::Accessory: return lm_type_name(e.type) + " (accessory)";
        default: return lm_type_name(e.type);
    }
}

std::vector<LmSlot> lm_slots(const std::vector<uint8_t>& d) {
    std::vector<LmSlot> out;
    const LmTable t = lm_read(d);
    if (!t.ok) return out;
    int shown = kLmMenuSlots;  // the game's two item pages; an entry beyond them (not seen in any save) is still listed
    for (const auto& e : t.entries) shown = std::max(shown, e.slot + 1);
    for (int s = 0; s < shown; ++s) {
        LmSlot row;
        row.slot = s;
        if (const LmEntry* e = t.at_slot(s)) {
            row.empty = false;
            row.e = *e;
        }
        out.push_back(row);
    }
    return out;
}

int lm_first_empty_slot(const std::vector<uint8_t>& d) {
    const LmTable t = lm_read(d);
    if (!t.ok || t.entries.size() >= static_cast<size_t>(kLmSlots)) return -1;
    for (int s = 0; s < kLmMenuSlots; ++s)
        if (!t.at_slot(s)) return s;
    return -1;
}

const char* lm_result_text(LmResult r) {
    switch (r) {
        case LmResult::Ok: return "Done.";
        case LmResult::BadSave: return "The item table of this save does not look as expected, so it is not changed.";
        case LmResult::BadSlot: return "There is no such slot.";
        case LmResult::SlotTaken: return "That slot already holds something.";
        case LmResult::SlotEmpty: return "That slot is empty.";
        case LmResult::TableFull: return "All 40 slots are in use: remove something first.";
        case LmResult::UnknownType: return "Unknown item.";
        case LmResult::WrongKind: return "That does not fit this slot (an item slot only takes items).";
        case LmResult::Equipped: return "That dressphere is equipped: take it off in the game first.";
    }
    return "?";
}

LmResult lm_add_item(std::vector<uint8_t>& d, int slot, uint16_t type, uint32_t qty) {
    const LmTable t = lm_read(d);
    const LmResult r = check_free_slot(t, slot);
    if (r != LmResult::Ok) return r;
    const LmKind k = lm_kind(type);
    if (!find_type(type)) return LmResult::UnknownType;
    if (k != LmKind::Item && k != LmKind::Accessory) return LmResult::WrongKind;
    if (k == LmKind::Item) qty = lm_item_single_use(type) ? 1u : std::min(std::max(qty, 1u), kLmQtyMax);
    else qty = kLmNotEquipped;  // accessory: by analogy with a dressphere in the bag (untested)
    return insert_entry(d, t, slot, type, qty) >= 0 ? LmResult::Ok : LmResult::TableFull;
}

LmSphereStats lm_sphere_defaults(const std::vector<uint8_t>& d, uint16_t type) {
    LmSphereStats s;
    const LmTable t = lm_read(d);
    const LmEntry* best = nullptr;
    for (const auto& e : t.entries)
        if (e.type == type && (!best || e.level < best->level)) best = &e;
    if (best && best->level >= 1 && best->max_hp >= 1) {
        s.level = best->level;
        s.max_hp = best->max_hp;
        s.main = best->main;
        s.sub = best->sub;
        s.from_save = s.known = true;
        return s;
    }
    for (const auto& l : kLevel1)
        if (l.type == type) {
            s.max_hp = l.max_hp;
            s.main = l.main;
            s.sub = l.sub;
            s.known = true;
            return s;
        }
    s.max_hp = 20;
    return s;
}

LmResult lm_add_dressphere(std::vector<uint8_t>& d, int slot, uint16_t type, const LmSphereStats& s) {
    const LmTable t = lm_read(d);
    const LmResult r = check_free_slot(t, slot);
    if (r != LmResult::Ok) return r;
    if (!find_type(type)) return LmResult::UnknownType;
    if (lm_kind(type) != LmKind::Dressphere) return LmResult::WrongKind;
    const int at = insert_entry(d, t, slot, type, kLmNotEquipped);
    if (at < 0) return LmResult::TableFull;
    LmEntry e = read_entry(d, at);
    e.level = std::min(std::max(s.level, 1u), kLmSphereLevelMax);
    e.max_hp = std::min(std::max(s.max_hp, 1u), kLmSphereHpMax);
    e.hp = e.max_hp;
    for (int i = 0; i < 6; ++i) {
        e.main[i] = static_cast<uint16_t>(std::min<uint32_t>(s.main[i], kLmBonusMax));
        e.sub[i] = static_cast<uint16_t>(std::min<uint32_t>(s.sub[i], kLmBonusMax));
    }
    write_sphere_fields(d, e);
    return LmResult::Ok;
}

LmResult lm_remove(std::vector<uint8_t>& d, int slot, bool unequip) {
    const LmTable t = lm_read(d);
    if (!t.ok) return LmResult::BadSave;
    if (slot < 0 || slot >= kLmSlots) return LmResult::BadSlot;
    const LmEntry* e = t.at_slot(slot);
    if (!e) return LmResult::SlotEmpty;
    if (e->equipped()) {
        if (!unequip) return LmResult::Equipped;
        wr32(d, kEquipList + 4 * static_cast<size_t>(e->qty), kLmNotEquipped);  // take it off first: the equip list stays in sync
    }
    const int count = static_cast<int>(t.entries.size()), at = e->index;
    std::memmove(&d[entry_at(at)], &d[entry_at(at + 1)], static_cast<size_t>(count - 1 - at) * kEntrySize);
    std::memset(&d[entry_at(count - 1)], 0, kEntrySize);
    wr32(d, kSlotList + 4 * static_cast<size_t>(slot), kLmNotEquipped);
    wr32(d, kCount, static_cast<uint32_t>(count - 1));
    return LmResult::Ok;
}

LmResult lm_set_qty(std::vector<uint8_t>& d, int slot, uint32_t qty) {
    const LmTable t = lm_read(d);
    if (!t.ok) return LmResult::BadSave;
    const LmEntry* e = t.at_slot(slot);
    if (!e) return slot < 0 || slot >= kLmSlots ? LmResult::BadSlot : LmResult::SlotEmpty;
    if (e->kind() != LmKind::Item) return LmResult::WrongKind;
    if (lm_item_single_use(e->type)) qty = 1;
    wr32(d, entry_at(e->index) + 0x20, std::min(std::max(qty, 1u), kLmQtyMax));
    return LmResult::Ok;
}

bool lm_adjust_qty(std::vector<uint8_t>& d, int slot, int delta) {
    const LmTable t = lm_read(d);
    const LmEntry* e = t.ok ? t.at_slot(slot) : nullptr;
    if (!e || e->kind() != LmKind::Item || lm_item_single_use(e->type)) return false;
    int64_t q = static_cast<int64_t>(e->qty) + delta;
    q = q < 1 ? 1 : q > kLmQtyMax ? kLmQtyMax : q;
    if (static_cast<uint32_t>(q) == e->qty) return false;
    return lm_set_qty(d, slot, static_cast<uint32_t>(q)) == LmResult::Ok;
}

LmResult lm_set_item_type(std::vector<uint8_t>& d, int slot, uint16_t type) {
    const LmTable t = lm_read(d);
    if (!t.ok) return LmResult::BadSave;
    const LmEntry* e = t.at_slot(slot);
    if (!e) return slot < 0 || slot >= kLmSlots ? LmResult::BadSlot : LmResult::SlotEmpty;
    if (!find_type(type)) return LmResult::UnknownType;
    if (e->kind() != LmKind::Item || lm_kind(type) != LmKind::Item) return LmResult::WrongKind;
    wr16(d, entry_at(e->index) + 0x08, type);
    if (lm_item_single_use(type)) wr32(d, entry_at(e->index) + 0x20, 1);
    return LmResult::Ok;
}

uint32_t lm_sphere_value(const LmEntry& e, LmSphereValue v, int stat) {
    switch (v) {
        case LmSphereValue::Level: return e.level;
        case LmSphereValue::Hp: return e.hp;
        case LmSphereValue::MaxHp: return e.max_hp;
        case LmSphereValue::Main: return stat >= 0 && stat < 6 ? e.main[stat] : 0;
        case LmSphereValue::Sub: return stat >= 0 && stat < 6 ? e.sub[stat] : 0;
    }
    return 0;
}

LmResult lm_set_sphere(std::vector<uint8_t>& d, int slot, LmSphereValue v, int stat, uint32_t value, bool follow_sub) {
    const LmTable t = lm_read(d);
    if (!t.ok) return LmResult::BadSave;
    const LmEntry* found = t.at_slot(slot);
    if (!found) return slot < 0 || slot >= kLmSlots ? LmResult::BadSlot : LmResult::SlotEmpty;
    if (found->kind() != LmKind::Dressphere) return LmResult::WrongKind;
    if ((v == LmSphereValue::Main || v == LmSphereValue::Sub) && (stat < 0 || stat >= 6)) return LmResult::BadSlot;
    LmEntry e = *found;
    switch (v) {
        case LmSphereValue::Level: e.level = std::min(std::max(value, 1u), kLmSphereLevelMax); break;
        case LmSphereValue::MaxHp:
            e.max_hp = std::min(std::max(value, 1u), kLmSphereHpMax);
            e.hp = std::min(e.hp, e.max_hp);
            break;
        case LmSphereValue::Hp: e.hp = std::min(value, e.max_hp); break;
        case LmSphereValue::Main:
            e.main[stat] = static_cast<uint16_t>(std::min(value, kLmBonusMax));
            if (follow_sub) e.sub[stat] = static_cast<uint16_t>((e.main[stat] + 1) / 2);
            break;
        case LmSphereValue::Sub: e.sub[stat] = static_cast<uint16_t>(std::min(value, kLmBonusMax)); break;
    }
    write_sphere_fields(d, e);
    return LmResult::Ok;
}

std::array<uint32_t, 6> lm_overall_stats(const std::vector<uint8_t>& d) {
    std::array<uint32_t, 6> s{};
    if (!size_ok(d)) return s;
    for (int i = 0; i < 6; ++i) s[i] = rd16(d, 0x14798 + kP + 2 * static_cast<size_t>(i));
    const LmTable t = lm_read(d);
    for (const auto& e : t.entries)
        if (e.equipped())
            for (int i = 0; i < 6; ++i) s[i] += e.qty == 0 ? e.main[i] : e.sub[i];
    return s;
}

ItemBulkCounts lm_item_counts(const std::vector<uint8_t>& d) {
    ItemBulkCounts c;
    const LmTable t = lm_read(d);
    if (!t.ok) return c;
    for (const auto& e : t.entries)
        if (e.kind() == LmKind::Item) {
            ++c.owned;
            c.below_max += !lm_item_single_use(e.type) && e.qty < kLmQtyMax;
        }
    c.empty = 0;
    for (int s = 0; s < kLmMenuSlots; ++s) c.empty += t.at_slot(s) ? 0 : 1;
    for (const auto& ty : lm_types(LmKind::Item)) {
        bool held = false;
        for (const auto& e : t.entries) held = held || e.type == ty.id;
        c.missing += !held;
    }
    c.addable = std::min(c.missing, c.empty);
    return c;
}

size_t lm_set_all_qty(std::vector<uint8_t>& d, uint32_t qty) {
    size_t n = 0;
    const LmTable t = lm_read(d);
    for (const auto& e : t.entries)
        if (e.kind() == LmKind::Item && !lm_item_single_use(e.type) && e.qty != qty && lm_set_qty(d, e.slot, qty) == LmResult::Ok) ++n;
    return n;
}

size_t lm_add_missing_items(std::vector<uint8_t>& d, uint32_t qty) {
    size_t n = 0;
    for (const auto& ty : lm_types(LmKind::Item)) {
        const LmTable t = lm_read(d);
        if (!t.ok) break;
        bool held = false;
        for (const auto& e : t.entries) held = held || e.type == ty.id;
        if (held) continue;
        const int slot = lm_first_empty_slot(d);
        if (slot < 0 || lm_add_item(d, slot, ty.id, qty) != LmResult::Ok) break;
        ++n;
    }
    return n;
}

size_t lm_clear_all_items(std::vector<uint8_t>& d) {
    size_t n = 0;
    const LmTable t = lm_read(d);
    for (const auto& e : t.entries)
        if (e.kind() == LmKind::Item) n += lm_remove(d, e.slot) == LmResult::Ok;
    return n;
}

std::vector<Change> lm_describe_changes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    std::vector<Change> out;
    const LmTable a = lm_read(before), b = lm_read(after);
    if (!a.ok || !b.ok) {
        if (size_ok(before) && size_ok(after) && a.ok != b.ok) out.push_back({"Item table", a.ok ? "valid" : "not readable", b.ok ? "valid" : "not readable"});
        return out;
    }
    enum Kind { Filled, Emptied, Replaced, Quantity, KindCount };
    struct Row {
        int kind;
        Change change;
        uint32_t qty_after;
    };
    std::vector<Row> rows;
    std::vector<Change> sphere_rows;
    size_t per_kind[KindCount] = {};
    for (int s = 0; s < kLmSlots; ++s) {
        const LmEntry *x = a.at_slot(s), *y = b.at_slot(s);
        if (!x && !y) continue;
        const std::string label = "Item slot " + std::to_string(s + 1);
        Row r{};
        if (!x) r = {Filled, {label, "Empty", lm_entry_text(*y)}, y->qty};
        else if (!y) r = {Emptied, {label, lm_entry_text(*x), "Empty"}, 0};
        else if (x->uid != y->uid || x->type != y->type) r = {Replaced, {label, lm_entry_text(*x), lm_entry_text(*y)}, y->qty};
        else {
            if (x->kind() == LmKind::Dressphere) {
                const std::string who = " (" + lm_type_name(y->type) + ", item slot " + std::to_string(s + 1) + ")";
                auto cmp = [&](const std::string& what, uint32_t p, uint32_t q) {
                    if (p != q) sphere_rows.push_back({what + who, group_digits(p), group_digits(q)});
                };
                cmp("Level", x->level, y->level);
                cmp("HP", x->hp, y->hp);
                cmp("Max HP", x->max_hp, y->max_hp);
                for (int i = 0; i < 6; ++i) cmp(std::string("Main bonus ") + kLmStatLabels[i], x->main[i], y->main[i]);
                for (int i = 0; i < 6; ++i) cmp(std::string("Sub bonus ") + kLmStatLabels[i], x->sub[i], y->sub[i]);
                if (x->qty != y->qty) sphere_rows.push_back({"Equipped" + who, lm_equip_text(x->qty), lm_equip_text(y->qty)});
                continue;
            }
            if (x->qty == y->qty) continue;
            r = {Quantity, {"Item (" + lm_type_name(y->type) + ", slot " + std::to_string(s + 1) + ")", std::to_string(x->qty), std::to_string(y->qty)}, y->qty};
        }
        ++per_kind[r.kind];
        rows.push_back(std::move(r));
    }
    bool emitted[KindCount] = {};
    for (const auto& r : rows) {
        const size_t n = per_kind[r.kind];
        if (n <= kItemRowsPerKind) { out.push_back(r.change); continue; }
        if (emitted[r.kind]) continue;
        emitted[r.kind] = true;
        bool same = true;
        for (const auto& o : rows) same = same && (o.kind != r.kind || o.qty_after == r.qty_after);
        const std::string x = " (x" + std::to_string(n) + ")";
        const std::string qa = same ? std::to_string(r.qty_after) : "various";
        if (r.kind == Filled) out.push_back({"Items added" + x, "Empty", same ? "x" + qa : "various"});
        else if (r.kind == Emptied) out.push_back({"Items removed" + x, "various", "Empty"});
        else if (r.kind == Replaced) out.push_back({"Item slots changed" + x, "various", "various"});
        else out.push_back({"Item quantities" + x, "various", qa});
    }
    out.insert(out.end(), sphere_rows.begin(), sphere_rows.end());
    return out;
}

}  // namespace ffxsm

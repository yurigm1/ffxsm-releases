// SPDX-License-Identifier: MIT
// FFX equipment records. Port of utils.ts getEquipmentIndex() / getEquipmentNames() from
// RyudoSynbios/game-tools-collection, src/lib/templates/final-fantasy-x/saveEditor/ (MIT License,
// Copyright (c) RyudoSynbios). Offsets and tables: game/generated/ffx_equip.inc (tools/gen_ffx_equip.py).
#include "ffxsm/equipment.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include "ffx_equip.inc"
#include "ffxsm/fields.h"
#include "ffxsm/save.h"

namespace ffxsm {
namespace {

constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

const ChoiceName kNames[] = {FFXSM_FFX_EQUIPMENT_NAMES};
const ChoiceName kCharacters[] = {FFXSM_FFX_EQUIP_CHARACTERS};

bool is_ffx(const std::vector<uint8_t>& d) { return d.size() == layout_for(GameKind::FFX).file_size; }

}  // namespace

const char* equipment_name(uint32_t index) {
    for (const auto& n : kNames)
        if (n.value == index) return n.name;
    return nullptr;
}

const char* equipment_character_name(uint8_t c) {
    if (c == 0xFF) return "-";
    for (const auto& n : kCharacters)
        if (n.value == c) return n.name;
    return nullptr;
}

bool read_equipment(const std::vector<uint8_t>& d, int slot, EquipmentPiece& out) {
    if (!is_ffx(d) || slot < 0 || slot >= FFXSM_FFX_EQUIP_COUNT) return false;
    const size_t o = pc(FFXSM_FFX_EQUIP_BASE) + static_cast<size_t>(slot) * FFXSM_FFX_EQUIP_LENGTH;
    out = EquipmentPiece{};
    out.slot = slot;
    out.status = d[o + FFXSM_FFX_EQUIP_STATUS];
    out.name_id = static_cast<uint16_t>(d[o + FFXSM_FFX_EQUIP_NAME] | (d[o + FFXSM_FFX_EQUIP_NAME + 1] << 8));
    out.owner = d[o + FFXSM_FFX_EQUIP_CHARACTER];
    out.type = d[o + FFXSM_FFX_EQUIP_TYPE];
    out.equipped_by = d[o + FFXSM_FFX_EQUIP_EQUIPPED_BY];
    // getEquipmentIndex(): status 0 = free record (0xfffff), else character << 0xc | type << 0x8 | name (uint8)
    out.present = out.status != 0;
    if (!out.present) return true;
    out.index = (static_cast<uint32_t>(out.owner) << 12) | (static_cast<uint32_t>(out.type) << 8) | (out.name_id & 0xFF);
    if (const char* n = equipment_name(out.index)) {
        out.name = n;
    } else {
        char buf[32];
        std::snprintf(buf, sizeof buf, "Equipment 0x%05X", static_cast<unsigned>(out.index));
        out.name = buf;
    }
    return true;
}

std::vector<EquipmentPiece> list_equipment(const std::vector<uint8_t>& d) {
    std::vector<EquipmentPiece> out;
    EquipmentPiece p;
    for (int i = 0; i < FFXSM_FFX_EQUIP_COUNT; ++i)
        if (read_equipment(d, i, p) && p.present) out.push_back(p);
    return out;
}

int equipped_record(const std::vector<uint8_t>& d, int character, bool armor) {
    if (!is_ffx(d) || character < 0 || character >= FFXSM_FFX_PARTY_COUNT + FFXSM_FFX_AEON_COUNT) return -1;
    const size_t rec = character < FFXSM_FFX_PARTY_COUNT
                           ? pc(FFXSM_FFX_PARTY_BASE) + static_cast<size_t>(character) * FFXSM_FFX_CHAR_LENGTH
                           : pc(FFXSM_FFX_AEON_BASE) + static_cast<size_t>(character - FFXSM_FFX_PARTY_COUNT) * FFXSM_FFX_CHAR_LENGTH;
    return d[rec + (armor ? FFXSM_FFX_CHAR_ARMOUR : FFXSM_FFX_CHAR_WEAPON)];
}

// ---- create ----
namespace {

struct AppearanceGroup {
    uint8_t appearance, group;
};
const AppearanceGroup kAppearanceGroups[] = {FFXSM_FFX_EQUIP_APPEARANCE_GROUPS};
const ChoiceName kAppearanceNames[] = {FFXSM_FFX_EQUIP_APPEARANCES};

constexpr int kPartyOwners = 7;  // Tidus .. Rikku
constexpr uint8_t kCelestialName = 0x00;
constexpr uint8_t kBrotherhoodName = 0x01;  // weapons only

size_t record_offset(int slot) {
    return pc(FFXSM_FFX_EQUIP_BASE) + static_cast<size_t>(slot) * FFXSM_FFX_EQUIP_LENGTH;
}
bool name_offered(uint8_t type, uint8_t name) { return !(type == 0 && name == kBrotherhoodName); }

// template overrideSetInt "equipment-": +0x08 of a celestial weapon by owner (the fixtures agree for all 7)
uint8_t celestial_formula(uint8_t owner) {
    switch (owner) {
        case 1: case 5: return 0x12;  // Yuna, Lulu
        case 2: return 0x13;          // Auron
        default: return 0x11;         // Tidus, Kimahri, Wakka, Rikku
    }
}

}  // namespace

std::vector<EquipmentChoice> equipment_name_choices(uint8_t owner, uint8_t type) {
    std::vector<EquipmentChoice> out;
    if (owner >= kPartyOwners || type > 1) return out;
    const uint32_t prefix = (static_cast<uint32_t>(owner) << 12) | (static_cast<uint32_t>(type) << 8);
    for (const auto& n : kNames)
        if ((n.value & 0xFFF00) == prefix && name_offered(type, n.value & 0xFF))
            out.push_back({static_cast<uint8_t>(n.value & 0xFF), n.name});
    std::vector<size_t> same(out.size(), 0);  // "Buckler" twice (0x6e and 0x9d): say which one
    for (size_t i = 0; i < out.size(); ++i)
        for (const auto& o : out) same[i] += o.name == out[i].name;
    for (size_t i = 0; i < out.size(); ++i) {
        auto& c = out[i];
        if (same[i] > 1) {
            char buf[16];
            std::snprintf(buf, sizeof buf, " (0x%02x)", c.value);
            c.name += buf;
        }
    }
    return out;
}

std::vector<EquipmentChoice> equipment_appearance_choices(uint8_t owner, uint8_t type) {
    std::vector<EquipmentChoice> out;
    if (owner >= kPartyOwners || type > 1) return out;
    const uint8_t group = static_cast<uint8_t>(owner * 2 + type);
    for (const auto& g : kAppearanceGroups)
        if (g.group == group)
            for (const auto& n : kAppearanceNames)
                if (n.value == g.appearance) out.push_back({g.appearance, n.name});
    return out;
}

uint8_t default_equipment_appearance(uint8_t owner, uint8_t type, uint8_t name) {
    const auto apps = equipment_appearance_choices(owner, type);
    if (apps.empty()) return 0;
    const char* piece = equipment_name((static_cast<uint32_t>(owner) << 12) | (static_cast<uint32_t>(type) << 8) | name);
    for (const auto& a : apps)
        if (piece && a.name == piece) return a.value;
    return apps.front().value;
}

int first_free_equipment_slot(const std::vector<uint8_t>& d) {
    if (!is_ffx(d)) return -1;
    for (int i = 0; i < FFXSM_FFX_EQUIP_COUNT; ++i)
        if (d[record_offset(i) + FFXSM_FFX_EQUIP_STATUS] == 0) return i;
    return -1;
}

CreateEquipmentResult create_equipment(std::vector<uint8_t>& d, int slot, const NewEquipment& s) {
    using R = CreateEquipmentResult;
    if (!is_ffx(d)) return R::NotFfx;
    if (slot < 0 || slot >= FFXSM_FFX_EQUIP_COUNT) return R::BadSlot;
    const int free = first_free_equipment_slot(d);
    if (free < 0) return R::NoFreeSlot;
    if (d[record_offset(slot) + FFXSM_FFX_EQUIP_STATUS] != 0) return R::SlotInUse;
    if (slot != free) return R::NotFirstFree;
    if (s.owner >= kPartyOwners) return R::BadOwner;
    if (s.type > 1) return R::BadType;
    bool known = false;
    for (const auto& c : equipment_name_choices(s.owner, s.type)) known = known || c.value == s.name;
    if (!known) return R::UnknownName;
    bool app = false;
    for (const auto& c : equipment_appearance_choices(s.owner, s.type)) app = app || c.value == s.appearance;
    if (!app) return R::BadAppearance;
    if (s.slots < 1 || s.slots > 4) return R::BadSlots;
    const bool celestial = s.type == 0 && s.name == kCelestialName;
    if (celestial) {
        EquipmentPiece p;
        for (int i = 0; i < FFXSM_FFX_EQUIP_COUNT; ++i)
            if (read_equipment(d, i, p) && p.present && p.owner == s.owner && p.type == 0 && (p.name_id & 0xFF) == kCelestialName)
                return R::Duplicate;
    }
    uint8_t rec[FFXSM_FFX_EQUIP_LENGTH] = {};
    rec[FFXSM_FFX_EQUIP_NAME] = s.name;
    rec[FFXSM_FFX_EQUIP_NAME + 1] = 0x50;
    rec[FFXSM_FFX_EQUIP_STATUS] = 0x01;
    rec[0x03] = celestial ? 0x04 : 0x00;
    rec[FFXSM_FFX_EQUIP_CHARACTER] = s.owner;
    rec[FFXSM_FFX_EQUIP_TYPE] = s.type;
    rec[FFXSM_FFX_EQUIP_EQUIPPED_BY] = 0xFF;
    rec[0x07] = 0x00;
    rec[0x08] = celestial ? celestial_formula(s.owner) : 0x01;
    rec[FFXSM_FFX_EQUIP_ATTACK] = 0x10;
    rec[FFXSM_FFX_EQUIP_CRITICAL] = 0x03;
    rec[FFXSM_FFX_EQUIP_SLOTS] = s.slots;
    rec[FFXSM_FFX_EQUIP_APPEARANCE] = s.appearance;
    rec[0x0D] = 0x40;
    for (size_t a : {FFXSM_FFX_EQUIP_ABILITY_1, FFXSM_FFX_EQUIP_ABILITY_2, FFXSM_FFX_EQUIP_ABILITY_3, FFXSM_FFX_EQUIP_ABILITY_4}) {
        rec[a] = 0xFF;
        rec[a + 1] = 0x00;
    }
    std::copy(rec, rec + FFXSM_FFX_EQUIP_LENGTH, d.begin() + static_cast<std::ptrdiff_t>(record_offset(slot)));
    return R::Ok;
}

const char* create_equipment_error(CreateEquipmentResult r) {
    using R = CreateEquipmentResult;
    switch (r) {
        case R::Ok: return "Created.";
        case R::NotFfx: return "This is not an FFX save.";
        case R::BadSlot: return "No such equipment slot.";
        case R::SlotInUse: return "That slot already holds a piece.";
        case R::NotFirstFree: return "Pieces are kept packed from slot 0: only the first empty slot can be used.";
        case R::NoFreeSlot: return "All 200 equipment slots are used.";
        case R::BadOwner: return "Only Tidus, Yuna, Auron, Kimahri, Wakka, Lulu and Rikku can get a new piece.";
        case R::BadType: return "The type must be weapon or armor.";
        case R::UnknownName: return "That name does not exist for this character and type.";
        case R::BadAppearance: return "That appearance does not belong to this character and type.";
        case R::BadSlots: return "A piece has 1 to 4 ability slots.";
        case R::Duplicate: return "This character already has that celestial weapon (the game has one each).";
    }
    return "Cannot create the piece.";
}

bool revert_created_equipment(std::vector<uint8_t>& d, const std::vector<uint8_t>& orig, int slot) {
    if (!is_ffx(d) || !is_ffx(orig) || slot < 0 || slot >= FFXSM_FFX_EQUIP_COUNT) return false;
    EquipmentPiece now, before;
    if (!read_equipment(d, slot, now) || !read_equipment(orig, slot, before)) return false;
    if (!now.present || before.present || now.equipped_by != 0xFF) return false;
    for (int c = 0; c < FFXSM_FFX_PARTY_COUNT + FFXSM_FFX_AEON_COUNT; ++c)
        for (bool armor : {false, true})
            if (equipped_record(d, c, armor) == slot) return false;
    for (int i = slot + 1; i < FFXSM_FFX_EQUIP_COUNT; ++i)
        if (d[record_offset(i) + FFXSM_FFX_EQUIP_STATUS] != 0) return false;
    const auto from = orig.begin() + static_cast<std::ptrdiff_t>(record_offset(slot));
    std::copy(from, from + FFXSM_FFX_EQUIP_LENGTH, d.begin() + static_cast<std::ptrdiff_t>(record_offset(slot)));
    return true;
}

}  // namespace ffxsm

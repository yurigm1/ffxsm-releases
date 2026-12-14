// SPDX-License-Identifier: MIT
// FFX fields: Equipment (Inventory > Equipment of the reference editor).
//
// Offsets, record layout and name tables come from RyudoSynbios/game-tools-collection,
// src/lib/templates/final-fantasy-x/saveEditor/ (template.ts, utils.ts, utils/resource.ts), MIT License,
// Copyright (c) RyudoSynbios. They are generated into game/generated/ffx_equip.inc by tools/gen_ffx_equip.py
// (PC HD offsets; pc() adds the 8-byte Switch prefix).
//
// 200 records of 0x16 bytes at pc(0x44DC); record n is group "Equipment/Slot <n>", ids "ffx.equipment.<n>.<field>"
// (n = record index, the number a character's weapon/armor byte holds). Exposed: Attack, Critical Hit (max 100),
// Appearance, Slots, Ability 1-4. Not exposed (see equipment.h for reading them):
//   - Equipment/Name, Character, Type, Status: the template edits them only together (overrideSetInt "equipment-"
//     writes name, status, +3, character, type, +8 and +0xD at once); one byte alone would make an inconsistent piece.
//   - Equipped by: read only in the template; it must agree with the character records (+0x2D/+0x2E).
//   - Character weapon/armor links (+0x2D/+0x2E of a character record): a record index whose valid values depend on
//     the save (pieces of that owner and type); a wrong value would equip a foreign or free record.
//   - The "???" bytes (+0x03, +0x07, +0x08, +0x0D).
// Abilities: the template shows a slot >= Slots as "-" (overrideGetInt reads 0xff for a disabled slot) and never
// writes it; the saves store 0x00FF there, so the raw value is exposed for all four.
#include "fields_ffx_util.h"

#include "ffx_equip.inc"

namespace ffxsm::detail {
namespace {

// getEquipmentAbilityNames(): 0xff "-" then the abilities in picker order. Values the game stores that the
// template has no name for: 0x0000 in records that were never used (ffx_002 has 18 all-zero records).
const ChoiceName kAbilities[] = {
    {0x00FF, "-"},
    FFXSM_FFX_EQUIP_ABILITIES
    {0x0000, "- (blank record)"},
};
// resources.equipmentAppearances: {0x0: "-", ...equipmentAppearances}
const ChoiceName kAppearances[] = {
    {0x00, "-"},
    FFXSM_FFX_EQUIP_APPEARANCES
};

template <size_t N>
FieldDef make_choice(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte,
                     uint8_t width, const ChoiceName (&table)[N]) {
    FieldDef f = make_number(id, label, group, pc_byte, width, 0, width == 1 ? 0xFF : 0xFFFF);
    f.kind = FieldKind::Choice;
    f.choices = table;
    f.choice_count = N;
    return f;
}

}  // namespace

std::vector<FieldDef> ffx_equip_fields() {
    std::vector<FieldDef> out;
    out.reserve(FFXSM_FFX_EQUIP_COUNT * 8);
    for (size_t n = 0; n < FFXSM_FFX_EQUIP_COUNT; ++n) {
        const size_t rec = FFXSM_FFX_EQUIP_BASE + n * FFXSM_FFX_EQUIP_LENGTH;
        const std::string id = "ffx.equipment." + std::to_string(n) + ".";
        const std::string group = "Equipment/Slot " + std::to_string(n);
        out.push_back(make_number(id + "attack", "Attack", group, rec + FFXSM_FFX_EQUIP_ATTACK, 1, 0, 255));
        out.push_back(make_number(id + "critical_hit", "Critical Hit %", group, rec + FFXSM_FFX_EQUIP_CRITICAL, 1, 0,
                                  FFXSM_FFX_EQUIP_CRITICAL_MAX));
        out.push_back(make_choice(id + "appearance", "Appearance", group, rec + FFXSM_FFX_EQUIP_APPEARANCE, 1, kAppearances));
        // "Slots" (limitSlots): no max in the template; an equipment has at most 4 ability slots
        out.push_back(make_number(id + "slots", "Slots", group, rec + FFXSM_FFX_EQUIP_SLOTS, 1, 0, 4));
        const size_t ability[] = {FFXSM_FFX_EQUIP_ABILITY_1, FFXSM_FFX_EQUIP_ABILITY_2, FFXSM_FFX_EQUIP_ABILITY_3,
                                  FFXSM_FFX_EQUIP_ABILITY_4};
        for (size_t k = 0; k < 4; ++k)
            out.push_back(make_choice(id + "ability_" + std::to_string(k + 1), "Ability " + std::to_string(k + 1), group,
                                      rec + ability[k], 2, kAbilities));
    }
    return out;
}

}  // namespace ffxsm::detail

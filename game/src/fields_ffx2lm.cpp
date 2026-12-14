// SPDX-License-Identifier: MIT
// FFX-2 Last Mission fields (GameKind::FFX2LM, ids "ffx2lm.", docs/FFX2_LAST_MISSION_NOTES.md): the one character record.
// Gil is not a row: it is the Layout's Gil (set_gil, the detail screen's Gil cell). Items and dresspheres live in the
// item table (game/src/lastmission.cpp), not in rows: their entries move when one is added or removed.
//
// Evidence (PC offsets; pc() adds the 8-byte Switch prefix):
// - Record at PC 0x14780, checked on tests/fixtures/extra/ffx2_lastmission_001_switch against the owner's status
//   screenshots (lastmission_yuna_status.jpg): u32 level 4, u32 HP 41, u32 max HP 53, u32 MP 16, u32 max MP 21, u32 EXP
//   150, then 6 x u16 base stats Strength 7, Magic 5, Defense 7, Magic Defense 7, Accuracy 10, Evasion 3 (screen: Att 7,
//   Mag 5, Def 7, MDef 7, Acc 10, Eva 3) and the same six again (PC 0x147A4). The older PC sample has 11,11,13,12,14,4
//   twice. What the second copy means is unknown; it equals the first in both samples, so it is a derived row that
//   apply_field_dependencies keeps equal to the first.
// - The status screen's "Overall" numbers are base + the equipped dresspheres' bonus sets (lastmission.h,
//   lm_overall_stats): derived, never rows.
// Limits (no hard evidence of the game's own caps; the conservative choice is noted per value):
// - Level 1-99: the FFX-2 cap (Characters rows, confirmed by the 100% saves); the guide's example dressphere is level 99;
//   the Cheat Engine table FFX-2LM.CT reads CurLevel as 4 bytes and states no maximum.
// - HP / max HP 0 / 1 - 9.999 and MP / max MP 0 / 1 - 999: stored as u32, but the Cheat Engine table reads them as 2 bytes
//   (so the game uses at most 65.535); the character's HP/MP is the ability resource, not the battle HP (that is the main
//   dressphere's HP). 9.999 / 999 are the FFX-2 battle display limits and far above the sample's 53 / 21.
// - EXP 0 - 999.999.999: the FFX-2 cap; u32 here (CT: 4 bytes).
// - Stats 1 - 255: stored as u16; the guide says values above 255 work but warns that 65535 can overflow on a level-up
//   (each level adds 1-3 to a random stat). 255 is the FFX-2 stat cap and leaves room for level-ups and the dressphere
//   bonuses added on top.
#include "fields_ffx2_util.h"

namespace ffxsm::detail {
namespace {

constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

FieldDef number(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte, uint8_t width,
                uint32_t min, uint32_t max) {
    FieldDef f;
    f.id = "ffx2lm." + id; f.label = label; f.group = group; f.game = GameKind::FFX2LM;
    f.offset = pc(pc_byte); f.width = width; f.kind = FieldKind::Number; f.min = min; f.max = max;
    return f;
}

// Stat order of the record and of the dresspheres' bonus sets.
const char* const kLmStatIds[6] = {"strength", "magic", "defense", "magic_defense", "accuracy", "evasion"};
const char* const kLmStatLabels[6] = {"Strength", "Magic", "Defense", "Magic Defense", "Accuracy", "Evasion"};

}  // namespace

std::vector<FieldDef> ffx2lm_fields() {
    std::vector<FieldDef> v;
    const std::string g = "Character";
    v.push_back(number("character.level", "Level", g, 0x14780, 4, 1, 99));
    v.push_back(number("character.experience", "EXP", g, 0x14794, 4, 0, 999999999));
    v.push_back(number("character.hp", "HP", g, 0x14784, 4, 0, 9999));
    v.push_back(number("character.max_hp", "Max HP", g, 0x14788, 4, 1, 9999));
    v.push_back(number("character.mp", "MP", g, 0x1478C, 4, 0, 999));
    v.push_back(number("character.max_mp", "Max MP", g, 0x14790, 4, 1, 999));
    for (int i = 0; i < 6; ++i)
        v.push_back(number(std::string("character.") + kLmStatIds[i], kLmStatLabels[i], g, 0x14798 + 2 * i, 2, 1, 255));
    for (int i = 0; i < 6; ++i) {  // the second copy: follows the first (apply_field_dependencies)
        FieldDef f = number(std::string("character.") + kLmStatIds[i] + "_copy", std::string(kLmStatLabels[i]) + " (copy)", g,
                            0x147A4 + 2 * i, 2, 0, 65535);
        f.derived = true;
        v.push_back(f);
    }
    return v;
}

}  // namespace ffxsm::detail

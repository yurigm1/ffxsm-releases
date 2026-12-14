// SPDX-License-Identifier: MIT
// FFX fields: the abilities each aeon has learned (record + 0x3E, one bit per ability).
// Ability list and bit layout: RyudoSynbios/game-tools-collection (MIT, Copyright (c) RyudoSynbios), utils/fragment.ts
// ("Abilities") and utils/resource.ts (abilityList; entries marked aeonExcluded are not offered to aeons).
#include "fields_ffx_util.h"

namespace ffxsm::detail {
namespace {
struct AbilityRow { int index; const char* name; };
#include "ffx_aeon_abilities.inc"

constexpr size_t kAeonBase = 0x5AAC;  // PC offset of the first aeon record
constexpr size_t kRecordSize = 0x94;
const char* const kAeonNames[] = {"Valefor", "Ifrit", "Ixion", "Shiva", "Bahamut", "Anima", "Yojimbo", "Cindy", "Sandy", "Mindy"};
}  // namespace

std::vector<FieldDef> ffx_abilities_fields() {
    std::vector<FieldDef> out;
    for (size_t a = 0; a < sizeof(kAeonNames) / sizeof(kAeonNames[0]); ++a) {
        const size_t rec = kAeonBase + a * kRecordSize;
        for (const auto& ab : kAeonAbilities)
            out.push_back(make_flag("ffx.aeon_abilities." + slug(kAeonNames[a]) + "." + slug(ab.name), ab.name,
                                    std::string("Aeon Abilities/") + kAeonNames[a], rec + 0x3E + (ab.index >> 3), ab.index & 7));
    }
    return out;
}

}  // namespace ffxsm::detail

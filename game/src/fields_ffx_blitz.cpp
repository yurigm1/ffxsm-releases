// SPDX-License-Identifier: MIT
// FFX fields: Blitzball (docs/FIELD_ENGINE.md).
//
// Offsets, limits and name tables come from RyudoSynbios/game-tools-collection,
// src/lib/templates/final-fantasy-x/saveEditor/ (template.ts Blitzball tab, utils/resource.ts),
// MIT License, Copyright (c) RyudoSynbios. They are not typed here: tools/gen_ffx_blitz.mjs evaluates the
// template and writes game/generated/ffx_blitz.inc (PC offsets; pc() adds the 8-byte Switch prefix).
//
// Groups: Blitzball/General, Blitzball/League Prizes, Blitzball/Tournament Prizes,
// Blitzball/Players/<player>/{Status, Learned Techniques, Equipped Techniques}, Blitzball/Teams/<team>.
// Template transforms: the "slots-" rows (equipped techniques, team members) read as 0x00 / 0x3C when the slot
// is past the player's/team's slot count; in real saves those bytes hold exactly 0x00 / 0x3C, which the tables
// name "Empty", so the raw byte is shown. "Current League Goals" is hidden in the template and not emitted.
#include "fields_ffx_util.h"

namespace ffxsm::detail {
namespace {

struct BlitzRow {
    uint8_t section;   // kBlitzSections
    int8_t instance;   // player / team index, -1 = none
    uint8_t subgroup;  // kBlitzSubgroups ("" = none)
    const char* label;
    const char* key;   // id suffix, nullptr = slug(label)
    uint32_t pc;       // PC offset
    uint8_t width;
    int8_t bit;        // -1 = whole value
    FieldKind kind;
    uint32_t min, max;
    uint8_t choices;   // 0 none, 1 prizes, 2 techniques, 3 players
};

constexpr FieldKind N = FieldKind::Number, T = FieldKind::Toggle, C = FieldKind::Choice;
#include "ffx_blitz.inc"

template <size_t K>
constexpr size_t count(const ChoiceName (&)[K]) { return K; }

}  // namespace

std::vector<FieldDef> ffx_blitz_fields() {
    std::vector<FieldDef> out;
    out.reserve(sizeof(kBlitzRows) / sizeof(kBlitzRows[0]));
    for (const auto& r : kBlitzRows) {
        std::string section = kBlitzSections[r.section];
        std::string group = "Blitzball/" + section, id = "ffx.blitzball." + slug(section);
        if (r.instance >= 0) {
            const char* inst = section == "Players" ? kBlitzPlayerNames[r.instance] : kBlitzTeamNames[r.instance];
            group += std::string("/") + inst;
            id += "." + slug(inst);
        }
        if (r.subgroup) group += std::string("/") + kBlitzSubgroups[r.subgroup];
        if (r.subgroup == 2) id += ".learned";  // learned technique toggles (the equipped slots are technique_N)
        id += "." + (r.key ? std::string(r.key) : slug(r.label));

        FieldDef f = r.bit >= 0 ? make_flag(id, r.label, group, r.pc, r.bit)
                                : make_number(id, r.label, group, r.pc, r.width, r.min, r.max);
        f.kind = r.kind;
        switch (r.choices) {
            case 1: f.choices = kBlitzPrizes; f.choice_count = count(kBlitzPrizes); break;
            case 2: f.choices = kBlitzTechniques; f.choice_count = count(kBlitzTechniques); break;
            case 3: f.choices = kBlitzPlayers; f.choice_count = count(kBlitzPlayers); break;
            default: break;
        }
        out.push_back(std::move(f));
    }
    return out;
}

}  // namespace ffxsm::detail

// SPDX-License-Identifier: MIT
// FFX fields: Events / sidequests (the "Events" tab of the reference editor).
//
// Every row comes from RyudoSynbios/game-tools-collection, src/lib/templates/final-fantasy-x/saveEditor/
// (template.ts Events section, utils.ts, utils/fragment.ts chocoboCourseFragment, utils/resource.ts monster
// tables), MIT License, Copyright (c) RyudoSynbios. The rows are generated, not retyped:
// tools/gen_ffx_events.mjs evaluates the template section and writes game/generated/ffx_events.inc.
// Offsets there are PC HD offsets; pc() adds the 8-byte Switch prefix.
//
// Differences from the template (all made by the generator, see its comments):
// - Belgemine "Defeated Aeons" looks like 8 flags but is one count byte (utils.ts): a Choice 0..8 here.
// - "Jecht's Sphere Count" (hidden in the template) is rewritten by the template as the bit count of the sphere
//   flags after each toggle. It is `derived` (readable, hidden); apply_field_dependencies() rewrites it.
// - "Gil lend to O'aka" (a float32) is a Float row labelled "Gil lent to O'aka" (template range 0 .. 2147483647, which
//   float32 rounds to 2.147.483.648). Fixtures: 1101.0 on all four FFX saves.
// - Bits with a value table are Toggles labelled with the table's "1" name ("Rikku Outfit (Diving Suit)").
// - The two arena monsters both named "Gemini" are "Gemini (1)" / "Gemini (2)".
#include "fields_ffx_util.h"

namespace ffxsm::detail {
namespace {

struct EventRow {
    const char* id;
    const char* label;
    const char* group;
    size_t pc_offset;
    uint8_t width;
    uint32_t mask;
    FieldKind kind;
    uint32_t min, max;
    const ChoiceName* choices;
    size_t choice_count;
    bool derived;
};

#include "ffx_events.inc"

}  // namespace

std::vector<FieldDef> ffx_events_fields() {
    std::vector<FieldDef> out;
    out.reserve(sizeof(kEventRows) / sizeof(kEventRows[0]));
    for (const auto& r : kEventRows) {
        FieldDef f;
        f.id = r.id;
        f.label = r.label;
        f.group = r.group;
        f.game = GameKind::FFX;
        f.offset = pc(r.pc_offset);
        f.width = r.width;
        f.mask = r.mask;
        f.kind = r.kind;
        f.min = r.min;
        f.max = r.max;
        f.choices = r.choices;
        f.choice_count = r.choice_count;
        f.derived = r.derived;
        out.push_back(f);
    }
    return out;
}

}  // namespace ffxsm::detail

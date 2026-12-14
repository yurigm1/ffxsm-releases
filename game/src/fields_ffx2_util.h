// SPDX-License-Identifier: MIT
// Helpers shared by the FFX-2 field tables (game/src/fields_ffx2*.cpp). Same as fields_ffx_util.h, but every row is
// GameKind::FFX2 and every id starts with "ffx2.".
#pragma once
#include <string>
#include <vector>

#include "ffxsm/fields.h"

namespace ffxsm::detail {

std::vector<FieldDef> ffx2_core_fields();  // game/src/fields_ffx2.cpp: General, Characters, Sidequests

namespace ffx2 {

// The reference editors use PC HD offsets (no prefix); the Switch file has 8 more bytes in front.
constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

// One bit flag (a Toggle) at a PC byte offset and bit (0 = least significant). id without the "ffx2." prefix.
inline FieldDef make_flag(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte, int bit) {
    FieldDef f;
    f.id = "ffx2." + id; f.label = label; f.group = group; f.game = GameKind::FFX2;
    f.offset = pc(pc_byte); f.width = 1; f.mask = 1u << bit; f.kind = FieldKind::Toggle; f.min = 0; f.max = 1;
    return f;
}

// One number of 1, 2 or 4 bytes at a PC offset. id without the "ffx2." prefix.
inline FieldDef make_number(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte,
                            uint8_t width, uint32_t min, uint32_t max) {
    FieldDef f;
    f.id = "ffx2." + id; f.label = label; f.group = group; f.game = GameKind::FFX2;
    f.offset = pc(pc_byte); f.width = width; f.kind = FieldKind::Number; f.min = min; f.max = max;
    return f;
}

// A picker over a fixed name table (whole value at a PC offset). id without the "ffx2." prefix.
template <size_t N>
inline FieldDef make_choice(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte,
                            uint8_t width, const ChoiceName (&names)[N]) {
    FieldDef f = make_number(id, label, group, pc_byte, width, names[0].value, names[0].value);
    f.kind = FieldKind::Choice;
    for (const auto& n : names) {
        if (n.value < f.min) f.min = n.value;
        if (n.value > f.max) f.max = n.value;
    }
    f.choices = names; f.choice_count = N;
    return f;
}

}  // namespace ffx2
}  // namespace ffxsm::detail

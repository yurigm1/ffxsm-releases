// SPDX-License-Identifier: MIT
// Helpers shared by the FFX field tables (game/src/fields_ffx*.cpp).
#pragma once
#include <string>
#include "ffxsm/fields.h"

namespace ffxsm::detail {

// The game-tools template uses PC HD offsets (no prefix); the Switch file has 8 more bytes in front.
constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

inline std::string slug(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') o += static_cast<char>(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c;
        else if (!o.empty() && o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o;
}

// One bit flag (a Toggle) at a PC byte offset and bit (0 = least significant).
inline FieldDef make_flag(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte, int bit) {
    FieldDef f;
    f.id = id; f.label = label; f.group = group; f.game = GameKind::FFX;
    f.offset = pc(pc_byte); f.width = 1; f.mask = 1u << bit; f.kind = FieldKind::Toggle; f.min = 0; f.max = 1;
    return f;
}

// One number of 1, 2 or 4 bytes at a PC offset.
inline FieldDef make_number(const std::string& id, const std::string& label, const std::string& group, size_t pc_byte,
                            uint8_t width, uint32_t min, uint32_t max) {
    FieldDef f;
    f.id = id; f.label = label; f.group = group; f.game = GameKind::FFX;
    f.offset = pc(pc_byte); f.width = width; f.kind = FieldKind::Number; f.min = min; f.max = max;
    return f;
}

}  // namespace ffxsm::detail

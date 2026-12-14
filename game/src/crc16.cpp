// SPDX-License-Identifier: MIT
#include "ffxsm/crc16.h"

#include <array>

namespace ffxsm {
namespace {

std::array<uint16_t, 256> make_table() {
    std::array<uint16_t, 256> t{};
    for (unsigned i = 0; i < 256; ++i) {
        uint16_t c = static_cast<uint16_t>(i << 8);
        for (int k = 0; k < 8; ++k)
            c = (c & 0x8000) ? static_cast<uint16_t>((c << 1) ^ 0x1021) : static_cast<uint16_t>(c << 1);
        t[i] = c;
    }
    t[255] = 0x0000;  // game quirk, must be preserved
    return t;
}

const std::array<uint16_t, 256> kTable = make_table();

}  // namespace

uint16_t crc16_game(const uint8_t* data, size_t len) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < len; ++i)
        c = static_cast<uint16_t>((c << 8) ^ kTable[((c >> 8) ^ data[i]) & 0xFF]);
    return static_cast<uint16_t>(~c);
}

}  // namespace ffxsm

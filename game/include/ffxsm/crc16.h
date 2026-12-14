// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>

namespace ffxsm {

// CRC-16 as used by the game: poly 0x1021, init 0xFFFF, MSB-first, final NOT,
// with the lookup table's last entry (255) forced to 0x0000 (game quirk).
uint16_t crc16_game(const uint8_t* data, size_t len);

}  // namespace ffxsm

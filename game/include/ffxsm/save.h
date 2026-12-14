// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ffxsm {

// FFX2LM: the FFX-2 HD side mode Last Mission (file ffx2_lastmission_NNN): same container, size and checksum as a
// normal FFX-2 save, but its own data (one character, its own item table): no FFX-2 table ever applies to it.
enum class GameKind { Unknown, FFX, FFX2, FFX2LM };

// Layout of the Switch save file (PC layout shifted by +8, 8-byte prefix).
struct Layout {
    size_t file_size;
    size_t hdr_crc;    // header CRC copy
    size_t foot_crc;   // footer CRC
    size_t hash_begin; // hashed range [begin, end)
    size_t hash_end;
    size_t gil;        // uint32 LE
    size_t playtime;   // uint32 LE, seconds
    size_t gil_preview;   // uint32 LE copy of Gil in the header
    uint32_t gil_max;
    size_t item_ids;      // u16 LE per slot, 0x00FF = empty
    size_t item_counts;   // u8 per slot
    size_t item_slots;    // 0 = the game has no item list of this form (Last Mission: see lastmission.h)
};

const Layout& layout_for(GameKind g);
const char* game_name(GameKind g);  // "FFX", "FFX-2", "FFX-2 Last Mission", "unknown"
// File name prefix of a game's slot files ("ffx_", "ffx2_main_", "ffx2_lastmission_"); nullptr for Unknown. A slot file
// is the prefix plus exactly 3 digits.
const char* slot_prefix(GameKind g);
size_t slot_name_length(GameKind g);  // strlen(prefix) + 3, 0 for Unknown
bool is_save_file_name(const std::string& name);  // slot files and GameSettings: what a restore may write
// ffx_NNN, ffx2_main_NNN or ffx2_lastmission_NNN (the only files direct writes may touch)
bool is_slot_name(const std::string& name);

struct SaveInfo {
    GameKind game = GameKind::Unknown;
    std::string reason;      // why detection failed, if Unknown
    uint16_t hdr_crc = 0;
    uint16_t foot_crc = 0;
    uint16_t computed = 0;
    bool valid = false;      // both stored copies equal the computed CRC
    int slot = -1;           // number from the file name (ffx_003 -> 3)
    uint32_t gil = 0;
    uint32_t playtime_sec = 0;
};

// "H:MM:SS" (hours may exceed 99).
std::string format_playtime(uint32_t seconds);

// Detects the game from file name + size, then verifies the CRC at that
// game's offsets. Never throws; unknown files come back as GameKind::Unknown.
SaveInfo inspect(const std::string& filename, const std::vector<uint8_t>& data);

// Recomputes the CRC and stores it at both locations (prefix untouched).
bool fix_crc(GameKind g, std::vector<uint8_t>& data);

}  // namespace ffxsm

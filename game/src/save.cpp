// SPDX-License-Identifier: MIT
#include "ffxsm/save.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ffxsm/crc16.h"

namespace ffxsm {
namespace {

const Layout kFfx{26880, 0x22, 0x64FC, 0x48, 0x6500, 0x3D90, 0x104, 0x1C, 9999999, 0x3F14, 0x4114, 256};
const Layout kFfx2{91816, 0x22, 0x16270, 0x48, 0x16274, 0x7820, 0x18, 0x1C, 9999999, 0x7988, 0x7B88, 68};
// Last Mission: the FFX-2 container (size, CRC ranges, play time); Gil at PC 0x14800 (owner confirmed). The header
// u32 at PC 0x14 (the FFX-2 Gil preview) reads 300 with 263 Gil on the sample, so it is not a Gil copy here: the preview
// offset is the Gil itself (set_gil writes the same 4 bytes twice). No FFX-2-style item list (item_slots 0).
const Layout kFfx2Lm{91816, 0x22, 0x16270, 0x48, 0x16274, 0x14808, 0x18, 0x14808, 9999999, 0, 0, 0};
const Layout kNone{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

uint32_t rd32(const std::vector<uint8_t>& d, size_t o) {
    return static_cast<uint32_t>(d[o]) | (static_cast<uint32_t>(d[o + 1]) << 8) |
           (static_cast<uint32_t>(d[o + 2]) << 16) | (static_cast<uint32_t>(d[o + 3]) << 24);
}

uint16_t rd16(const std::vector<uint8_t>& d, size_t o) {
    return static_cast<uint16_t>(d[o] | (d[o + 1] << 8));
}
void wr16(std::vector<uint8_t>& d, size_t o, uint16_t v) {
    d[o] = v & 0xFF;
    d[o + 1] = v >> 8;
}

// CRC with the footer zeroed first.
uint16_t compute(const Layout& l, std::vector<uint8_t> d) {
    wr16(d, l.foot_crc, 0);
    return crc16_game(d.data() + l.hash_begin, l.hash_end - l.hash_begin);
}

// Matches "<prefix><3 digits>" exactly (no regex: exceptions are disabled on Switch).
bool match_slot(const std::string& n, const char* prefix) {
    size_t pl = std::strlen(prefix);
    if (n.size() != pl + 3 || n.compare(0, pl, prefix) != 0) return false;
    for (size_t i = pl; i < n.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(n[i]))) return false;
    return true;
}

}  // namespace

const Layout& layout_for(GameKind g) {
    return g == GameKind::FFX ? kFfx : g == GameKind::FFX2 ? kFfx2 : g == GameKind::FFX2LM ? kFfx2Lm : kNone;
}

const char* slot_prefix(GameKind g) {
    return g == GameKind::FFX ? "ffx_" : g == GameKind::FFX2 ? "ffx2_main_" : g == GameKind::FFX2LM ? "ffx2_lastmission_" : nullptr;
}

size_t slot_name_length(GameKind g) {
    const char* p = slot_prefix(g);
    return p ? std::strlen(p) + 3 : 0;
}

bool is_save_file_name(const std::string& name) { return is_slot_name(name) || name == "GameSettings"; }

bool is_slot_name(const std::string& name) {
    return match_slot(name, "ffx_") || match_slot(name, "ffx2_main_") || match_slot(name, "ffx2_lastmission_");
}

const char* game_name(GameKind g) {
    return g == GameKind::FFX ? "FFX" : g == GameKind::FFX2 ? "FFX-2" : g == GameKind::FFX2LM ? "FFX-2 Last Mission" : "unknown";
}

SaveInfo inspect(const std::string& filename, const std::vector<uint8_t>& data) {
    SaveInfo si;
    GameKind g = GameKind::Unknown;
    if (match_slot(filename, "ffx_")) g = GameKind::FFX;
    else if (match_slot(filename, "ffx2_main_")) g = GameKind::FFX2;
    else if (match_slot(filename, "ffx2_lastmission_")) g = GameKind::FFX2LM;
    if (g == GameKind::Unknown) { si.reason = "file name does not match a known save"; return si; }
    const Layout& l = layout_for(g);
    if (data.size() != l.file_size) { si.reason = "unexpected file size"; return si; }
    si.game = g;
    si.hdr_crc = rd16(data, l.hdr_crc);
    si.foot_crc = rd16(data, l.foot_crc);
    si.computed = compute(l, data);
    si.valid = si.hdr_crc == si.computed && si.foot_crc == si.computed;
    si.slot = std::atoi(filename.c_str() + filename.size() - 3);
    si.gil = rd32(data, l.gil);
    si.playtime_sec = rd32(data, l.playtime);
    return si;
}

std::string format_playtime(uint32_t t) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%u:%02u:%02u", t / 3600, (t / 60) % 60, t % 60);
    return buf;
}

bool fix_crc(GameKind g, std::vector<uint8_t>& data) {
    const Layout& l = layout_for(g);
    if (g == GameKind::Unknown || data.size() != l.file_size) return false;
    uint16_t c = compute(l, data);
    wr16(data, l.hdr_crc, c);
    wr16(data, l.foot_crc, c);
    return true;
}

}  // namespace ffxsm

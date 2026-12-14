// SPDX-License-Identifier: MIT
// GAME FILE. FFX / FFX-2 HD's implementation of the game contract (framework/core/include/ffsm/game.h) on top of the
// existing save code (ffxsm/save.h, edit.h, changes.h, fields.h).
//
// The series of a slot (ffx_NNN, ffx2_main_NNN, ffx2_lastmission_NNN) always comes from its file name, which the
// contract passes to next_slot_filename (source name), finalize and doc_open (template 1.3.0).
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ffsm/changes.h"
#include "ffsm/game.h"
#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/fields.h"
#include "ffxsm/save.h"

namespace ffsm::game {

using ffxsm::GameKind;

namespace {

constexpr size_t kSettingsMax = 64 * 1024;  // GameSettings is 995 bytes on the owner's export

GameKind kind_from_name(const std::string& name) {
    for (GameKind g : {GameKind::FFX, GameKind::FFX2, GameKind::FFX2LM}) {
        const char* p = ffxsm::slot_prefix(g);
        const size_t pl = std::strlen(p);
        if (name.size() == pl + 3 && name.compare(0, pl, p) == 0 && ffxsm::is_slot_name(name)) return g;
    }
    return GameKind::Unknown;
}

std::string slot_name(GameKind g, int n) {
    char b[40];
    std::snprintf(b, sizeof b, "%s%03d", ffxsm::slot_prefix(g), n);
    return b;
}

bool crc_valid(GameKind g, const std::vector<uint8_t>& d) {
    return g != GameKind::Unknown && ffxsm::inspect(slot_name(g, 1), d).valid;
}

const char* section_name(GameKind g) {
    return g == GameKind::FFX ? "Final Fantasy X" : g == GameKind::FFX2 ? "Final Fantasy X-2" : "Final Fantasy X-2: Last Mission";
}

}  // namespace

bool is_slot_name(const std::string& name) { return ffxsm::is_slot_name(name); }
bool is_save_file_name(const std::string& name) { return ffxsm::is_save_file_name(name); }

SaveInfo inspect(const std::string& filename, const std::vector<uint8_t>& data) {
    SaveInfo si;
    const GameKind g = kind_from_name(filename);
    if (g == GameKind::Unknown) { si.reason = "file name does not match a known save"; return si; }
    si.is_slot = true;
    si.group = g == GameKind::FFX ? 0 : g == GameKind::FFX2 ? 1 : 2;
    si.section = section_name(g);
    si.slot = std::atoi(filename.c_str() + filename.size() - 3);
    si.label = std::string(g == GameKind::FFX ? "FFX" : g == GameKind::FFX2 ? "FFX-2" : "Last Mission") + " Slot " + std::to_string(si.slot);  // names the kind in confirmations and history
    const ffxsm::SaveInfo x = ffxsm::inspect(filename, data);
    if (x.game == GameKind::Unknown) { si.reason = x.reason; return si; }
    if (!x.valid) {
        char crc[96];
        std::snprintf(crc, sizeof crc, "stored %04x/%04x, computed %04x", x.hdr_crc, x.foot_crc, x.computed);
        si.reason = crc;
        return si;
    }
    si.valid = true;
    const std::string gil = group_digits(x.gil), time = ffxsm::format_playtime(x.playtime_sec);
    si.summary = "Gil " + gil + "  |  " + time;
    si.brief = time + ", Gil " + gil;
    return si;
}

std::string next_slot_filename(const std::vector<std::string>& existing, const std::string& source_name) {
    const GameKind g = kind_from_name(source_name);
    if (g == GameKind::Unknown) return "";
    const std::string n = ffxsm::next_slot_filename(g, existing);  // highest number + 1 in the source's series, gaps never filled
    return n.size() == ffxsm::slot_name_length(g) ? n : "";          // above 999: no free number
}

std::string no_free_slot_text() { return "No free slot number left (999 is the maximum)."; }
std::string append_policy_text() { return "the next free slot (highest number + 1)"; }

bool restorable(const std::string& name, const std::vector<uint8_t>& data) {
    if (is_slot_name(name)) return inspect(name, data).valid;  // template rule (D1): a slot with a bad CRC is refused
    return name == "GameSettings" && data.size() <= kSettingsMax;
}

bool finalize(const std::string& name, std::vector<uint8_t>& file) {
    const GameKind g = kind_from_name(name);
    return g != GameKind::Unknown && ffxsm::fix_crc(g, file);
}

bool doc_open(const std::string& name, const std::vector<uint8_t>& file, Doc& out, std::string& err) {
    const GameKind g = kind_from_name(name);
    if (g == GameKind::Unknown) { err = "file name does not match a known save"; return false; }
    if (file.size() != ffxsm::layout_for(g).file_size) { err = "not an FFX / FFX-2 save (unexpected size)"; return false; }
    if (!crc_valid(g, file)) { err = "the checksum is invalid"; return false; }
    out.game = g;
    out.bytes = file;
    return true;
}

std::vector<uint8_t> doc_file(const Doc& d) {
    std::vector<uint8_t> f = d.bytes;
    ffxsm::fix_crc(d.game, f);
    return f;
}

bool doc_same(const Doc& a, const Doc& b) { return a.bytes == b.bytes; }

// Values the game keeps together with an edited one (Al Bhed primer counts, Jecht sphere count, preview play time, the
// FFX-2 dressphere copy, the Last Mission stat copy): docs/FIELD_ENGINE.md "Dependencies".
void doc_after_edit(Doc& d) { ffxsm::apply_field_dependencies(d.game, d.bytes); }

std::vector<std::pair<std::string, std::string>> doc_info(const Doc&) { return {}; }  // FFXSM shows no info rows

}  // namespace ffsm::game

namespace {

// One describer for everything: FFXSM's describe_changes already orders the rows (Gil, items, Last Mission items,
// equipment, fields, Sphere Grid or story) and aggregates long runs. Here each row only gets its summary kind and count,
// so the pending summary reads as before ("Gil, 3 items, 117 story events, 12 other changes").
void describe_all(const ffsm::game::Doc& a, const ffsm::game::Doc& b, std::vector<ffsm::Change>& out) {
    const ffxsm::GameKind g = a.game != ffxsm::GameKind::Unknown ? a.game : b.game;  // the baseline knows the kind
    for (auto c : ffxsm::describe_changes(g, a.bytes, b.bytes)) {
        if (c.label == "Gil") {
            c.kind = "Gil";
        } else if (c.label.compare(0, 4, "Item") == 0) {
            c.kind = "item|items";
            c.count = static_cast<int>(ffxsm::change_count(c));  // "Items added (x37)" = 37
        } else if (c.label == "Story completion") {
            c.kind = "story completion";  // follows the story rows; named once (FFXSM did not name it)
        } else if (c.label.compare(0, 6, "Story ") == 0 || c.label.compare(0, 6, "Story:") == 0) {
            c.kind = "story event|story events";
            c.count = static_cast<int>(ffxsm::change_count(c));
        } else {
            c.kind = "";  // "other change(s)": one per row, as before
        }
        out.push_back(std::move(c));
    }
}

ffsm::DescribeRegistrar describe_reg(10, describe_all);

}  // namespace

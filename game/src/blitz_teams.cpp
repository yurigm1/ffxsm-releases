// SPDX-License-Identifier: MIT
#include "ffxsm/blitz_teams.h"

namespace ffxsm {
namespace {

struct Team {
    std::string name;
    const FieldDef* slots = nullptr;
    const FieldDef* chars[kBlitzTeamSlots] = {};
};

// The six teams in table order, each with its "Slots" row and the eight "Character N" rows.
const std::vector<Team>& teams() {
    static const std::vector<Team> t = [] {
        std::vector<Team> out;
        for (const auto& name : field_groups(GameKind::FFX, "Blitzball/Teams")) {
            Team tm;
            tm.name = name;
            int n = 0;
            for (const FieldDef* f : fields_in_group(GameKind::FFX, "Blitzball/Teams/" + name)) {
                if (f->label == "Slots") tm.slots = f;
                else if (f->label.compare(0, 10, "Character ") == 0 && n < kBlitzTeamSlots) tm.chars[n++] = f;
            }
            if (tm.slots && n == kBlitzTeamSlots) out.push_back(std::move(tm));
        }
        return out;
    }();
    return t;
}

bool valid(const BlitzSlot& s) {
    return s.team >= 0 && s.team < static_cast<int>(teams().size()) && s.slot >= 0 && s.slot < kBlitzTeamSlots;
}

uint32_t read(const FieldDef* f, const std::vector<uint8_t>& d, uint32_t fallback) {
    uint32_t v = fallback;
    return get_field(*f, d, v) ? v : fallback;
}

bool write(const BlitzSlot& s, std::vector<uint8_t>& d, uint32_t player) {
    return set_field(*teams()[s.team].chars[s.slot], d, player) == SetResult::Ok;
}

uint32_t team_size(const std::vector<uint8_t>& d, int team) { return read(teams()[team].slots, d, 0); }

}  // namespace

uint32_t blitz_team_size(const std::vector<uint8_t>& d, int team) {
    return team >= 0 && team < static_cast<int>(teams().size()) ? team_size(d, team) : 0;
}

bool blitz_team_slot(const FieldDef& def, BlitzSlot& out) {
    const auto& t = teams();
    for (size_t i = 0; i < t.size(); ++i)
        for (int k = 0; k < kBlitzTeamSlots; ++k)
            if (t[i].chars[k] == &def || t[i].chars[k]->id == def.id) {
                out = {static_cast<int>(i), k};
                return true;
            }
    return false;
}

std::string blitz_team_name(int team) {
    return team >= 0 && team < static_cast<int>(teams().size()) ? teams()[team].name : std::string("?");
}

std::string blitz_slot_label(const BlitzSlot& s) {
    return blitz_team_name(s.team) + ", Character " + std::to_string(s.slot + 1);
}

uint32_t blitz_player_at(const std::vector<uint8_t>& d, const BlitzSlot& s) {
    if (!valid(s)) return kBlitzEmpty;
    return read(teams()[s.team].chars[s.slot], d, kBlitzEmpty);
}

std::string blitz_player_name(uint32_t player) {
    if (teams().empty()) return "?";
    return field_text(*teams()[0].chars[0], player);
}

std::vector<BlitzSlot> blitz_find_player(const std::vector<uint8_t>& d, uint32_t player, const BlitzSlot& except) {
    std::vector<BlitzSlot> out;
    if (player == kBlitzEmpty) return out;
    for (int t = 0; t < static_cast<int>(teams().size()); ++t)
        for (int k = 0; k < kBlitzTeamSlots; ++k) {
            const BlitzSlot s{t, k};
            if (!(s == except) && blitz_player_at(d, s) == player) out.push_back(s);
        }
    return out;
}

bool blitz_can_unassign(const std::vector<uint8_t>& d, const BlitzSlot& other) {
    if (!valid(other)) return false;
    const uint32_t n = team_size(d, other.team);
    if (static_cast<uint32_t>(other.slot) >= n) return true;  // not an active slot: it just becomes Empty
    return n > kBlitzMinTeam;
}

bool blitz_assign(std::vector<uint8_t>& d, const BlitzSlot& target, uint32_t player, BlitzAssign how, const BlitzSlot& other) {
    if (!valid(target)) return false;
    if (how == BlitzAssign::KeepDuplicate) return write(target, d, player);
    if (!valid(other) || other == target) return false;
    if (how == BlitzAssign::Swap) {
        const uint32_t previous = blitz_player_at(d, target);
        auto e = d;
        if (!write(target, e, player) || !write(other, e, previous)) return false;
        d = std::move(e);
        return true;
    }
    // Unassign
    if (!blitz_can_unassign(d, other)) return false;
    auto e = d;
    if (!write(target, e, player)) return false;
    const uint32_t n = team_size(e, other.team);
    if (static_cast<uint32_t>(other.slot) >= n) {
        if (!write(other, e, kBlitzEmpty)) return false;
    } else {
        for (uint32_t k = static_cast<uint32_t>(other.slot); k + 1 < n; ++k)
            if (!write({other.team, static_cast<int>(k)}, e, blitz_player_at(e, {other.team, static_cast<int>(k + 1)}))) return false;
        if (!write({other.team, static_cast<int>(n - 1)}, e, kBlitzEmpty)) return false;
        if (set_field(*teams()[other.team].slots, e, n - 1) != SetResult::Ok) return false;
    }
    d = std::move(e);
    return true;
}

}  // namespace ffxsm

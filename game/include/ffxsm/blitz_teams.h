// SPDX-License-Identifier: MIT
// FFX Blitzball team rosters: finding a player who is already in a team slot and the ways to resolve it (swap, take the
// player out of the other team, keep the duplicate). Built on the Blitzball field rows (game/src/fields_ffx_blitz.cpp):
// ffx.blitzball.teams.<team>.slots (players in the team, 0..8) and .character_1..8 (player id, 0x3C = Empty).
// In real saves the first `slots` character bytes hold players and the rest hold 0x3C (tests/test_fields_blitz.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/fields.h"

namespace ffxsm {

constexpr int kBlitzTeams = 6, kBlitzTeamSlots = 8;
constexpr uint32_t kBlitzEmpty = 0x3C;  // "Empty" in the player table
constexpr uint32_t kBlitzMinTeam = 6;   // a match needs 6 players: a team never drops below this when one is removed

struct BlitzSlot {
    int team = -1;  // 0..5: Luca Goers, Kilika Beasts, Al Bhed Psyches, Ronso Fangs, Guado Glories, Besaid Aurochs
    int slot = -1;  // 0..7: Character 1..8
    bool operator==(const BlitzSlot& o) const { return team == o.team && slot == o.slot; }
};

// The team slot a field is, or false (any other field).
bool blitz_team_slot(const FieldDef& def, BlitzSlot& out);
std::string blitz_team_name(int team);
std::string blitz_slot_label(const BlitzSlot& s);  // "Luca Goers, Character 3"
uint32_t blitz_player_at(const std::vector<uint8_t>& data, const BlitzSlot& s);  // kBlitzEmpty on a bad buffer
std::string blitz_player_name(uint32_t player);
uint32_t blitz_team_size(const std::vector<uint8_t>& data, int team);  // the team's "Slots" value (active slots)

// Every other team slot (any team, the same team included) holding `player`. Empty never conflicts.
std::vector<BlitzSlot> blitz_find_player(const std::vector<uint8_t>& data, uint32_t player, const BlitzSlot& except);

// Whether the other slot can be emptied: false when it is one of its team's active slots and the team would drop below
// kBlitzMinTeam players (then only Swap or Keep duplicate make sense).
bool blitz_can_unassign(const std::vector<uint8_t>& data, const BlitzSlot& other);

enum class BlitzAssign {
    KeepDuplicate,  // write the player, the other slot keeps them too
    Swap,           // the target gets the player, the other slot gets the target's previous player
    Unassign,       // the target gets the player, the player leaves the other team (see blitz_assign)
};
// Puts `player` into `target`. `other` is the conflicting slot (from blitz_find_player; ignored for KeepDuplicate).
// Unassign: when `other` is one of its team's active slots, the players after it move up one slot, the last active slot
// becomes Empty and the team's slot count drops by one (so the roster stays contiguous, as the game writes it); an
// inactive slot just becomes Empty. Refused (false, nothing written) when blitz_can_unassign is false or a slot is invalid.
bool blitz_assign(std::vector<uint8_t>& data, const BlitzSlot& target, uint32_t player, BlitzAssign how, const BlitzSlot& other);

}  // namespace ffxsm

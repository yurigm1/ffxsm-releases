// SPDX-License-Identifier: MIT
// Blitzball team rosters: duplicate detection, swap, unassign (game/src/blitz_teams.cpp). Usage: test_blitz_teams FIXTURE_DIR
#include "ffx_test_util.h"
#include "ffxsm/blitz_teams.h"

using namespace ffxsm;

static const char* const kTeamIds[] = {"luca_goers", "kilika_beasts", "al_bhed_psyches", "ronso_fangs", "guado_glories", "besaid_aurochs"};

static std::string slot_id(int team, int k) { return std::string("ffx.blitzball.teams.") + kTeamIds[team] + ".character_" + std::to_string(k + 1); }
static std::string slots_id(int team) { return std::string("ffx.blitzball.teams.") + kTeamIds[team] + ".slots"; }

static void test_mapping() {
    BlitzSlot s;
    for (int t = 0; t < kBlitzTeams; ++t)
        for (int k = 0; k < kBlitzTeamSlots; ++k) {
            CHECK(blitz_team_slot(F(slot_id(t, k).c_str()), s) && s.team == t && s.slot == k);
        }
    CHECK(!blitz_team_slot(F(slots_id(0).c_str()), s));
    CHECK(!blitz_team_slot(F("ffx.blitzball.players.tidus.technique_1"), s));
    CHECK(blitz_team_name(5) == "Besaid Aurochs" && blitz_slot_label({0, 2}) == "Luca Goers, Character 3");
    CHECK(blitz_player_name(0) == "Tidus" && blitz_player_name(kBlitzEmpty) == "Empty");
}

static void test_fixture(const std::string& dir) {
    const auto d = load(dir + "/ffx_003");
    const BlitzSlot besaid1{5, 0};
    CHECK(blitz_find_player(d, 0x3B, {-1, -1}).empty());  // Miyu is a free agent here (used below)
    CHECK(blitz_player_at(d, besaid1) == 0);  // Tidus
    // a real save has no player twice; Empty never counts as a conflict
    for (int t = 0; t < kBlitzTeams; ++t)
        for (int k = 0; k < kBlitzTeamSlots; ++k) {
            const BlitzSlot s{t, k};
            CHECK(blitz_find_player(d, blitz_player_at(d, s), s).empty());
        }
    CHECK(blitz_find_player(d, kBlitzEmpty, {-1, -1}).empty());

    // put Tidus into Luca Goers, Character 1: found in Besaid Aurochs, Character 1
    const BlitzSlot luca1{0, 0};
    const uint32_t luca_prev = blitz_player_at(d, luca1);
    CHECK(luca_prev != kBlitzEmpty && luca_prev != 0);
    auto hits = blitz_find_player(d, 0, luca1);
    CHECK(hits.size() == 1 && hits[0] == besaid1);

    {   // keep duplicate: only the target changes
        auto e = d;
        CHECK(blitz_assign(e, luca1, 0, BlitzAssign::KeepDuplicate, besaid1));
        CHECK(blitz_player_at(e, luca1) == 0 && blitz_player_at(e, besaid1) == 0);
        CHECK(blitz_find_player(e, 0, luca1).size() == 1);
        CHECK(describe_field_changes(GameKind::FFX, d, e).size() == 1);
    }
    {   // swap: the two players change places, nothing else moves
        auto e = d;
        CHECK(blitz_assign(e, luca1, 0, BlitzAssign::Swap, besaid1));
        CHECK(blitz_player_at(e, luca1) == 0 && blitz_player_at(e, besaid1) == luca_prev);
        CHECK(blitz_find_player(e, 0, luca1).empty() && blitz_find_player(e, luca_prev, besaid1).empty());
        CHECK(describe_field_changes(GameKind::FFX, d, e).size() == 2);
        CHECK(get(slots_id(0).c_str(), e) == get(slots_id(0).c_str(), d) && get(slots_id(5).c_str(), e) == get(slots_id(5).c_str(), d));
    }
    {   // swap inside one team (the owner's "whole team of the same player" case)
        auto e = d;
        const BlitzSlot luca2{0, 1};
        const uint32_t p2 = blitz_player_at(d, luca2);
        CHECK(blitz_assign(e, luca1, p2, BlitzAssign::Swap, luca2));
        CHECK(blitz_player_at(e, luca1) == p2 && blitz_player_at(e, luca2) == luca_prev);
    }
    {   // unassign from a team at the minimum size: refused, nothing written
        auto e = d;
        CHECK(get(slots_id(5).c_str(), d) == kBlitzMinTeam);
        CHECK(!blitz_can_unassign(d, besaid1));
        CHECK(!blitz_assign(e, luca1, 0, BlitzAssign::Unassign, besaid1) && e == d);
    }
    {   // unassign from a bigger team: the later players move up, the last active slot becomes Empty, slots - 1
        auto e = d;
        set_field(F(slots_id(5).c_str()), e, 7);
        set_field(F(slot_id(5, 6).c_str()), e, 0x3B);  // Miyu joins as Character 7 (assume she is in no other team)
        const auto before = e;
        std::vector<uint32_t> roster;
        for (int k = 0; k < 7; ++k) roster.push_back(blitz_player_at(before, {5, k}));
        CHECK(blitz_can_unassign(before, besaid1));
        CHECK(blitz_assign(e, luca1, 0, BlitzAssign::Unassign, besaid1));
        CHECK(blitz_player_at(e, luca1) == 0);
        CHECK(get(slots_id(5).c_str(), e) == 6 && blitz_team_size(e, 5) == 6);
        for (int k = 0; k < 6; ++k) CHECK(blitz_player_at(e, {5, k}) == roster[k + 1]);
        CHECK(blitz_player_at(e, {5, 6}) == kBlitzEmpty && blitz_player_at(e, {5, 7}) == kBlitzEmpty);
        CHECK(blitz_find_player(e, 0, luca1).empty());
    }
    {   // unassign from an inactive slot (past the team's slot count): it just becomes Empty
        auto e = d;
        set_field(F(slot_id(5, 7).c_str()), e, 0x3B);  // stray Miyu in Besaid's unused Character 8
        const BlitzSlot stray{5, 7};
        CHECK(blitz_can_unassign(e, stray));
        CHECK(blitz_assign(e, luca1, 0x3B, BlitzAssign::Unassign, stray));
        CHECK(blitz_player_at(e, luca1) == 0x3B && blitz_player_at(e, stray) == kBlitzEmpty);
        CHECK(get(slots_id(5).c_str(), e) == get(slots_id(5).c_str(), d));
    }
    {   // bad input is refused
        auto e = d;
        CHECK(!blitz_assign(e, {9, 0}, 0, BlitzAssign::KeepDuplicate, besaid1));
        CHECK(!blitz_assign(e, luca1, 0, BlitzAssign::Swap, luca1));
        CHECK(!blitz_assign(e, luca1, 0x3D, BlitzAssign::KeepDuplicate, besaid1));  // not a player id
        CHECK(e == d);
    }
}

int main(int argc, char** argv) {
    test_mapping();
    if (argc > 1) test_fixture(argv[1]);
    if (fails) { std::printf("%d failures\n", fails); return 1; }
    std::printf("all tests passed\n");
    return 0;
}

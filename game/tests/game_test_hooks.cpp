// SPDX-License-Identifier: MIT
// GAME FILE: the two hooks the shared engine tests need (tests/game_test_hooks.h), on the owner's JKSV export
// (tests/fixtures/saves/Yu - 2026-11-24_15-07-08.zip: four FFX slots, one FFX-2 slot, GameSettings).
#include "game_test_hooks.h"

#include <cstring>

#include "ffsm/game.h"
#include "ffxsm/edit.h"
#include "ffxsm/save.h"

namespace testhooks {

std::vector<std::string> fixture_file_names() {
    return {"ffx_001", "ffx_002", "ffx_003", "ffx_004", "ffx2_main_001", "GameSettings"};
}

bool make_edit(const std::string& name, std::vector<uint8_t>& f) {
    using ffxsm::GameKind;
    GameKind g = GameKind::Unknown;
    for (GameKind k : {GameKind::FFX, GameKind::FFX2, GameKind::FFX2LM})
        if (name.compare(0, std::strlen(ffxsm::slot_prefix(k)), ffxsm::slot_prefix(k)) == 0 && ffxsm::is_slot_name(name)) g = k;
    if (g == GameKind::Unknown || f.size() != ffxsm::layout_for(g).file_size) return false;
    const uint32_t gil = ffxsm::get_gil(g, f);
    if (!ffxsm::set_gil(g, f, gil == 777 ? 778 : 777)) return false;
    return ffsm::game::finalize(name, f);
}

}  // namespace testhooks

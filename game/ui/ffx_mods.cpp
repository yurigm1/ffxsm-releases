// SPDX-License-Identifier: MIT
// GAME FILE. The save detail's Mods grid for FFX, FFX-2 and Last Mission, registered with ModEntryRegistrar
// (framework/ui/screens.hpp). Same cells and order as FFXSM's own detail screen before the template migration:
//   Gil, Items, then Sphere Grid (FFX) / Story (FFX-2) / Dresspheres (Last Mission), then one cell per
//   top-level field group of the game (uilogic::mods_grid_groups). Each entry shows only for its game (`visible`).
#include <algorithm>
#include <map>

#include "ffsm/changes.h"
#include "ffx_screens.hpp"
#include "ffx_ui_logic.hpp"
#include "ffxsm/edit.h"
#include "ffxsm/lastmission.h"
#include "ffxsm/story.h"

using namespace ffxsm;
using ffsm::group_digits;

namespace {

GameKind game_of(const EditCtx& c) { return c.cur.game; }
bool is_ffx(const EditCtx& c) { return game_of(c) == GameKind::FFX; }
bool is_ffx2(const EditCtx& c) { return game_of(c) == GameKind::FFX2; }
bool is_lm(const EditCtx& c) { return game_of(c) == GameKind::FFX2LM; }
bool any_game(const EditCtx& c) { return game_of(c) != GameKind::Unknown; }

// ---------------------------------------------------------------- Gil
void ask_gil(App& app, Ctx ctx) {
    const GameKind g = ctx->cur.game;
    App::NumberRequest rq;
    rq.title = "Gil";
    rq.hint = "0 to " + group_digits(gil_max(g));
    rq.initial = get_gil(g, ctx->cur.bytes);
    rq.digits = uilogic::number_digits(gil_max(g));  // input length = digits of the maximum
    rq.done = [ctx](int64_t v) {
        const int64_t mx = gil_max(ctx->cur.game);
        set_gil(ctx->cur.game, ctx->cur.bytes, static_cast<uint32_t>(v < 0 ? 0 : v > mx ? mx : v));
        ctx->changed();
    };
    app.ask_number(std::move(rq));
}

// Last Mission: items and dresspheres share one table; the grid counts them apart.
void lm_counts(const EditCtx& c, size_t& items, size_t& spheres) {
    items = spheres = 0;
    for (const auto& e : lm_read(c.cur.bytes).entries) ++(e.kind() == LmKind::Dressphere ? spheres : items);
}

// The field-group cells all need mods_grid_groups(); compute it once per edit state, not once per cell.
const std::vector<uilogic::Link>& groups_of(const EditCtx& c) {
    static const EditCtx* last = nullptr;
    static int last_version = -1;
    static std::vector<uint8_t> last_bytes;
    static std::vector<uilogic::Link> cached;
    if (last != &c || last_version != c.version || last_bytes != c.cur.bytes) {
        cached = uilogic::mods_grid_groups(c.cur.game, c.cur.bytes);
        last = &c;
        last_version = c.version;
        last_bytes = c.cur.bytes;
    }
    return cached;
}

ModEntryRegistrar gil_reg({10, "Gil", [](const EditCtx& c) { return group_digits(get_gil(c.cur.game, c.cur.bytes)); },
                           [](App& a, Ctx c) { ask_gil(a, c); }, any_game});
ModEntryRegistrar items_reg({20, "Items",
                             [](const EditCtx& c) {
                                 if (is_lm(c)) { size_t i, s; lm_counts(c, i, s); return std::to_string(i); }
                                 return std::to_string(list_items(c.cur.game, c.cur.bytes).size());
                             },
                             [](App& a, Ctx c) {
                                 if (is_lm(*c)) push_lm_items(a, c);
                                 else push_items(a, c);
                             },
                             any_game});
ModEntryRegistrar grid_reg({30, "Sphere Grid", [](const EditCtx&) { return std::string("tools, nodes"); },
                            [](App& a, Ctx c) { push_grid_menu(a, c); }, is_ffx});
ModEntryRegistrar story_reg({30, "Story", [](const EditCtx& c) { return uilogic::story_grid_detail(story_progress(c.cur.bytes)); },
                             [](App& a, Ctx c) { push_story(a, c); }, is_ffx2});
ModEntryRegistrar spheres_reg({30, "Dresspheres", [](const EditCtx& c) { size_t i, s; lm_counts(c, i, s); return std::to_string(s); },
                               [](App& a, Ctx c) { push_lm_dresspheres(a, c); }, is_lm});

// One cell per top-level field group, in table order (Party, Aeons, ... for FFX; General, Characters, ... for FFX-2).
struct GroupCells {
    GroupCells() {
        for (GameKind g : {GameKind::FFX, GameKind::FFX2, GameKind::FFX2LM}) {
            const std::vector<std::string> names = uilogic::mods_grid_group_names(g);
            for (size_t i = 0; i < names.size(); ++i) {
                const std::string name = names[i];
                register_mod_entry({100 + static_cast<int>(i), name,
                                    [name](const EditCtx& c) {
                                        for (const auto& l : groups_of(c))
                                            if (l.label == name) return l.detail;
                                        return std::string();
                                    },
                                    [name](App& a, Ctx c) { push_group(a, c, name); },
                                    [g](const EditCtx& c) { return c.cur.game == g; }});
            }
        }
    }
} group_cells;

}  // namespace

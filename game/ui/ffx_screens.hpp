// SPDX-License-Identifier: MIT
// GAME FILE. FFXSM's Mods screens (opened from the save detail's Mods grid; the entries are registered in ffx_mods.cpp).
#pragma once
#include <string>

#include "screens.hpp"

void push_group(App& app, Ctx ctx, const std::string& path);  // a field group (screen_mods.cpp)
void push_items(App& app, Ctx ctx);                            // FFX / FFX-2 item list (screen_mods.cpp)
void push_grid_menu(App& app, Ctx ctx);                        // FFX Sphere Grid (screen_grid.cpp)
void push_story(App& app, Ctx ctx);                            // FFX-2 story flags and completion (screen_story.cpp)
void push_lm_items(App& app, Ctx ctx);                         // FFX-2 Last Mission item table (screen_lastmission.cpp)
void push_lm_dresspheres(App& app, Ctx ctx);                   // FFX-2 Last Mission dressphere entries

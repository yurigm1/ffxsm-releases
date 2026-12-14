// SPDX-License-Identifier: MIT
// FFX-2 tables against the owner-supplied 100% saves (tests/fixtures/extra, PC layout: an 8-byte prefix is prepended).
// Run from the repository root. Usage: test_fields_ffx2_full FIXTURE_DIR (unused)
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ffxsm/fields.h"
#include "ffxsm/save.h"
#include "ffxsm/story.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static std::vector<uint8_t> load_pc(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> d(8, 0);
    d.insert(d.end(), std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return d;
}
int main() {
    for (const char* name : {"ffx2_100pct_perfect_ending", "ffx2_100pct_shinra_ending"}) {
        auto d = load_pc(std::string("tests/fixtures/extra/") + name);
        CHECK(d.size() == 91808 + 8);
        for (const char* who : {"yuna", "rikku", "paine"}) {
            std::string p = std::string("ffx2.characters.") + who + ".";
            CHECK(get((p + "level").c_str(), d) == 99);
            CHECK(get((p + "experience").c_str(), d) == 999999999);  // the real cap
            CHECK(get((p + "max_hp").c_str(), d) == 99999);
            CHECK(get((p + "max_mp").c_str(), d) == 999);
            CHECK(get((p + "luck").c_str(), d) == 255);
        }
        // no row of a 100% save is above its limit (the limits are the game's)
        for (const auto& f : all_fields(GameKind::FFX2)) {
            uint32_t v = 0;
            if (!get_field(f, d, v) || f.kind != FieldKind::Number) continue;
            if (v > f.max) { std::printf("%s: %s = %u > max %u\n", name, f.id.c_str(), v, f.max); ++fails; }
        }
        // primers: all 26 bits and the count agree; the dependency pass leaves a consistent save untouched
        int bits = 0;
        for (const auto& f : fields_in_group(GameKind::FFX2, "Collections/Al Bhed primers"))
            if (f->kind == FieldKind::Toggle) bits += static_cast<int>(get(f->id.c_str(), d));
        CHECK(bits == 26 && get("ffx2.al_bhed_primers.count", d) == 26);
        auto e = d;
        apply_field_dependencies(GameKind::FFX2, e);
        CHECK(e == d);
        // all garment grids and all 128 accessory slots are in use
        int garments = 0;
        for (const auto& f : fields_in_group(GameKind::FFX2, "Collections/Garment grids")) garments += static_cast<int>(get(f->id.c_str(), d));
        CHECK(garments == 64);
        CHECK(get("ffx2.general.chapter", d) == 5);
        CHECK(get("ffx2.general.faction", d) >= 1);
    }
    // The owner's original chapter-1 save (Switch file, in-game completion exactly 3.0 %): 15 events done = 15 x 0.2 %.
    {
        auto d = load("tests/fixtures/extra/ffx2_main_001_3pct_switch");
        CHECK(d.size() == 91816);
        const StoryProgress p = story_progress(d);
        CHECK(p.ok && p.done == 15 && p.set_bits == 510 && p.tenths == 30 && p.game_percent == 3 && p.preview_percent == 3);
        CHECK(story_percent_text(p.tenths) == "3.0 %");
        CHECK(inspect("ffx2_main_001", d).valid);
    }
    std::printf("ffx2_full: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}

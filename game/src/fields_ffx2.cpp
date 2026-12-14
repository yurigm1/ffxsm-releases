// SPDX-License-Identifier: MIT
// FFX-2 fields: General, Characters (Yuna, Rikku, Paine), Sidequests (docs/FIELD_ENGINE.md).
//
// Sources (private for now, see docs/MODS_ROADMAP_FFX-2.md on licensing): Meth962/FFX2SaveEditor,
// Saves/Ffx2Save.cs ReadFile() (PC HD offsets; pc() adds the 8-byte Switch prefix), Enums.cs, Models/GameInfo.cs,
// CalmLands.xaml.cs / ThunderPlains.xaml.cs / MainWindow.xaml.cs (labels). jimmerson17/FFX2SaveEditor has the same
// offsets plus a SwitchSave class that adds 8 to each of them, which matches our Layout (Gil PC 0x7818, items PC 0x7980).
// Neither editor writes any of these values back; they only read them.
//
// Checked on tests/fixtures/saves ffx2_main_001 (early Chapter 1, 25:41 play time, 1.901 Gil):
// - Characters: record at PC 0x8204 + i * 0x80. Yuna Lv 2, Exp 14, HP 114/114, MP 42/42; Rikku and Paine Lv 3,
//   Exp 49, HP 241/241, MP 22/22. The current dressphere (+0x22: Yuna 8 Songstress, Rikku/Paine 4 Warrior, Enums.cs
//   numbering) matches the dressphere whose abilities have AP in each character's ability table, which confirms the
//   record layout. Rikku and Paine have identical stats on the fixture (same level, same dressphere).
// - Stats order (Str, Def, Mag, MDef, Agi, Acc, Eva, Luck at +0x19) is the reference's; the fixture values look
//   plausible (Acc 96-100, low Eva/Luck) but the order itself is not confirmed by the fixture.
// - Encounters (PC 0x7824) = 12. Faction (PC 0xC55) = 0, i.e. no side chosen yet (the choice is in Chapter 2).
// - Chapter (PC 0x118C) reads 0 on this Chapter 1 save and 5 on the two completed 100% saves. The story flags
//   (game/src/story.cpp) put the chapter 1 save at chapter 1 (9 chapter 1 events done, none later), so 0 here means
//   chapter 1 (at least early in it), not "no chapter". The save preview byte PC 0x0B reads 1 and 5 on the same saves
//   (probably the chapter shown in the load menu; not a row). Whether 0x118C counts 0..4 and the 5 is a post-ending
//   value, or something else, is NOT confirmed: the row is labelled "Chapter (raw value)" and shows the stored number.
// - Every Sidequests value reads 0 on the chapter-1 fixture. CONFIRMED on the owner-supplied 100% saves (issue #3,
//   tests/fixtures/extra/): all counters read plausible values (Open Air credits 999.999, digs 70/4, Gunner points
//   472.648.776, greens, Thunder Plains attempts 99, assembly parts 99...). Offsets and widths are the reference's. Hover Rides (PC 0x4C1, u32) is not 4-byte aligned, which is unusual; also unconfirmed.
// - Faction values: 1 = Youth League, 2 = New Yevon, from the faction tags of the story flags in GameInfo.cs.
//
// Limits: level 1-99, HP 99.999, MP 999, stats 255, experience 999.999.999 (all confirmed: a 100% save has Yuna, Rikku
// and Paine at exactly these values, issue #3 saves). Counters without a known game limit: u32 999.999.999 (the cap the reference UI uses), u16/u8 the
// full width.
//
// Written together with other values (apply_field_dependencies() in game/src/fields.cpp):
// - Play time (PC 0xFC, seconds, shown as h:mm:ss; 1541 = 0:25:41 on the fixture): the save preview copy the game shows
//   in the load menu (PC 0x10, the value both references read; equal on the fixture) follows it. Same pair as in FFX.
// - Current dressphere (record +0x22): the record has a second copy at +0x42 (equal on the fixture for all three,
//   meaning unknown; neither reference writes either). The copy follows +0x22 and is a `derived` row (hidden, but a
//   change of it is listed). Choices per character, numbering of Enums.cs / Globals.cs (fixture: Yuna 8 Songstress,
//   Rikku and Paine 4 Warrior; the owned-dressphere bytes, indexed by the same numbers - 1, confirm 1, 4, 8, 11):
//   * all three: the 12 common dresspheres (1-11, 13) and Psychic (28, one id in the references);
//   * Yuna: Trainer 12, Mascot 14, Festivalist 29. Rikku: Trainer 24, Mascot 26, Festivalist 30. Paine: Trainer 25,
//     Mascot 27, Festivalist 31. The Rikku/Paine ids are the references' per-character enum entries ("TrainerRikku"...,
//     Globals.cs comments "//Rikku", "//Paine") and match their separate ability areas, but no save confirms them: the
//     picker names them "(unconfirmed id)".
//   * left out: the special dresspheres (Floral Fallal 15, Machina Maw 18, Full Throttle 21: battle-only
//     transformations) and their parts (16, 17, 19, 20, 22, 23), Freelancer / Leblanc Goon / the second Warrior
//     (32..34, story-only entries without a known use as a current dressphere).
//   Owning the chosen dressphere is not checked.
//
// Left out on purpose (one FieldDef writes one value; these need more than that, or the data is not good enough):
// - Gil: handled by edit.h (set_gil); it also has a preview copy.
// - Next level experience (record +0x04): derived from the level by the game's experience table.
// - Record +0x18 (17 for all three on the fixture): unknown.
// - Tower flags (TowerFlag / TowerFlag2): declared by both references (Ffx2Save.cs), but never read or written, so there
//   is no offset to use; the fixture (no tower calibrated) cannot locate them either.
// - Al Bhed primers: Collections/Al Bhed primers, fields_ffx2_collect.cpp.
// - Abilities, items, accessories, dresspheres, garment grids: collections (fields_ffx2_collect.cpp).
// - Stats, HP/MP maxima: the game derives them from level, dressphere and garment grid, so it may recompute edited
//   values (e.g. on a dressphere change or level up). They are offered anyway, like the FFX aeon stats.
//
// O'aka's debt (PC 0x1194, General): a float32 (Ffx2Save.cs ReadSingle; 100000.0 on the fixture), a Float row 0 to
// 100.000 (the fixture's early chapter 1 value is taken as the starting debt; the debt only goes down).
#include "fields_ffx2_util.h"

namespace ffxsm::detail {
namespace {

using ffx2::make_choice;
using ffx2::make_flag;
using ffx2::make_number;

constexpr uint32_t kCounter32 = 999999999;

const ChoiceName kFactions[] = {{0, "None"}, {1, "Youth League"}, {2, "New Yevon"}};

// Current dressphere choices (see the top of the file). Common part, then each character's own Trainer / Mascot /
// Festivalist.
#define FFX2_COMMON_DRESSPHERES                                                                                        \
    {1, "Gunner"}, {2, "Gun Mage"}, {3, "Alchemist"}, {4, "Warrior"}, {5, "Samurai"}, {6, "Dark Knight"},             \
        {7, "Berserker"}, {8, "Songstress"}, {9, "Black Mage"}, {10, "White Mage"}, {11, "Thief"}, {13, "Lady Luck"}, \
        {28, "Psychic"}
const ChoiceName kDressYuna[] = {FFX2_COMMON_DRESSPHERES, {12, "Trainer"}, {14, "Mascot"}, {29, "Festivalist"}};
const ChoiceName kDressRikku[] = {FFX2_COMMON_DRESSPHERES, {24, "Trainer (unconfirmed id)"}, {26, "Mascot (unconfirmed id)"},
                                  {30, "Festivalist (unconfirmed id)"}};
const ChoiceName kDressPaine[] = {FFX2_COMMON_DRESSPHERES, {25, "Trainer (unconfirmed id)"}, {27, "Mascot (unconfirmed id)"},
                                  {31, "Festivalist (unconfirmed id)"}};
#undef FFX2_COMMON_DRESSPHERES

struct CharRow {
    const char* id;
    const char* label;
    size_t rel;  // offset in the character record
    uint8_t width;
    uint32_t min, max;
};

// Ffx2Save.cs ReadFile(): Experience, NextLevel, HP, MP, MaxHP, MaxMP (u32), 1 unknown byte, 8 stats, Level, Dressphere.
const CharRow kCharRows[] = {
    {"level", "Level", 0x21, 1, 1, 99},
    {"experience", "Experience", 0x00, 4, 0, 999999999},
    {"hp", "HP", 0x08, 4, 0, 99999},
    {"max_hp", "Max HP", 0x10, 4, 1, 99999},
    {"mp", "MP", 0x0C, 4, 0, 999},
    {"max_mp", "Max MP", 0x14, 4, 0, 999},
    {"strength", "Strength", 0x19, 1, 0, 255},
    {"defense", "Defense", 0x1A, 1, 0, 255},
    {"magic", "Magic", 0x1B, 1, 0, 255},
    {"magic_defense", "Magic Defense", 0x1C, 1, 0, 255},
    {"agility", "Agility", 0x1D, 1, 0, 255},
    {"accuracy", "Accuracy", 0x1E, 1, 0, 255},
    {"evasion", "Evasion", 0x1F, 1, 0, 255},
    {"luck", "Luck", 0x20, 1, 0, 255},
};

constexpr size_t kCharBase = 0x8204, kCharStride = 0x80;
struct Char { const char* name; const char* key; };
const Char kChars[] = {{"Yuna", "yuna"}, {"Rikku", "rikku"}, {"Paine", "paine"}};

struct NumRow {
    const char* id;  // after "ffx2."
    const char* label;
    const char* group;
    size_t pc_offset;
    uint8_t width;
    uint32_t max;
};

const NumRow kSidequestRows[] = {
    // Calm Lands (CalmLands.xaml.cs); "Credits (Chapter 5)" is SlCredits, "Credits 2 (Chapter 5)" is SlCredits5
    {"sidequests.calm_lands.open_air_credits", "Open Air Credits", "Sidequests/Calm Lands", 0x2EC, 4, kCounter32},
    {"sidequests.calm_lands.open_air_points", "Open Air Points", "Sidequests/Calm Lands", 0xDE4, 4, kCounter32},
    {"sidequests.calm_lands.argent_credits", "Argent Credits", "Sidequests/Calm Lands", 0x2F0, 4, kCounter32},
    {"sidequests.calm_lands.argent_points", "Argent Points", "Sidequests/Calm Lands", 0xDE8, 4, kCounter32},
    {"sidequests.calm_lands.marriage_points", "Marriage Points", "Sidequests/Calm Lands", 0xDEC, 4, kCounter32},
    {"sidequests.calm_lands.credits_ch5", "Credits (Chapter 5)", "Sidequests/Calm Lands", 0xDF0, 4, kCounter32},
    {"sidequests.calm_lands.credits_2_ch5", "Credits 2 (Chapter 5)", "Sidequests/Calm Lands", 0x4B4, 4, kCounter32},
    {"sidequests.calm_lands.hover_rides", "Hover Rides", "Sidequests/Calm Lands", 0x4C1, 4, kCounter32},
    // Mini-games
    {"sidequests.minigames.gunner_points", "Gunner's Gauntlet Points", "Sidequests/Mini-games", 0x3B0, 4, kCounter32},
    // Bikanel Desert
    {"sidequests.bikanel.successful_digs", "Successful Digs", "Sidequests/Bikanel Desert", 0x340, 4, kCounter32},
    {"sidequests.bikanel.failed_digs", "Failed Digs", "Sidequests/Bikanel Desert", 0x344, 4, kCounter32},
    // Chocobo Ranch: five success counters (u8, PC 0x4C7..0x4CB), then the greens (u32)
    {"sidequests.chocobo_ranch.successes_1", "Chocobo Successes 1", "Sidequests/Chocobo Ranch", 0x4C7, 1, 255},
    {"sidequests.chocobo_ranch.successes_2", "Chocobo Successes 2", "Sidequests/Chocobo Ranch", 0x4C8, 1, 255},
    {"sidequests.chocobo_ranch.successes_3", "Chocobo Successes 3", "Sidequests/Chocobo Ranch", 0x4C9, 1, 255},
    {"sidequests.chocobo_ranch.successes_4", "Chocobo Successes 4", "Sidequests/Chocobo Ranch", 0x4CA, 1, 255},
    {"sidequests.chocobo_ranch.successes_5", "Chocobo Successes 5", "Sidequests/Chocobo Ranch", 0x4CB, 1, 255},
    {"sidequests.chocobo_ranch.pahsana_greens", "Pahsana Greens", "Sidequests/Chocobo Ranch", 0xD0C, 4, kCounter32},
    {"sidequests.chocobo_ranch.mimett_greens", "Mimett Greens", "Sidequests/Chocobo Ranch", 0xD10, 4, kCounter32},
    {"sidequests.chocobo_ranch.sylkis_greens", "Sylkis Greens", "Sidequests/Chocobo Ranch", 0xD14, 4, kCounter32},
    {"sidequests.chocobo_ranch.gysahl_greens", "Gysahl Greens", "Sidequests/Chocobo Ranch", 0xD18, 4, kCounter32},
    // Mt. Gagazet
    {"sidequests.gagazet.kimahri_self_esteem_ch2", "Kimahri Self-Esteem (Chapter 2)", "Sidequests/Mt. Gagazet", 0xDB8, 4, kCounter32},
    {"sidequests.gagazet.kimahri_self_esteem", "Kimahri Self-Esteem", "Sidequests/Mt. Gagazet", 0xDBC, 4, kCounter32},
};

}  // namespace

std::vector<FieldDef> ffx2_core_fields() {
    std::vector<FieldDef> out;

    // General
    out.push_back(make_choice("general.faction", "Faction", "General", 0xC55, 1, kFactions));
    out.push_back(make_number("general.chapter", "Chapter (raw value)", "General", 0x118C, 1, 0, 5));  // 0 on a chapter 1 save
    out.push_back(make_number("general.encounters", "Encounters", "General", 0x7824, 4, 0, kCounter32));
    FieldDef play = make_number("general.play_time", "Play time", "General", 0xFC, 4, 0, 999 * 3600 + 59 * 60 + 59);
    play.unit = FieldUnit::Seconds;  // 999:59:59 like FFX
    out.push_back(play);
    FieldDef debt = make_number("general.oaka_debt", "O'aka's debt", "General", 0x1194, 4, 0, 0);
    debt.kind = FieldKind::Float;
    debt.min = float_bits(0.0f);
    debt.max = float_bits(100000.0f);
    out.push_back(debt);

    // Characters
    for (size_t c = 0; c < 3; ++c) {
        const std::string name = kChars[c].name, key = kChars[c].key;
        for (const auto& r : kCharRows)
            out.push_back(make_number("characters." + key + "." + r.id, r.label, "Characters/" + name,
                                      kCharBase + c * kCharStride + r.rel, r.width, r.min, r.max));
        const size_t rec = kCharBase + c * kCharStride;
        FieldDef dress = c == 0   ? make_choice("characters." + key + ".dressphere", "Dressphere", "Characters/" + name, rec + 0x22, 1, kDressYuna)
                         : c == 1 ? make_choice("characters." + key + ".dressphere", "Dressphere", "Characters/" + name, rec + 0x22, 1, kDressRikku)
                                  : make_choice("characters." + key + ".dressphere", "Dressphere", "Characters/" + name, rec + 0x22, 1, kDressPaine);
        out.push_back(dress);
        FieldDef copy = make_number("characters." + key + ".dressphere_copy", "Dressphere (copy)", "Characters/" + name, rec + 0x42, 1, 0, 255);
        copy.derived = true;  // apply_field_dependencies keeps it equal to the dressphere
        out.push_back(copy);
    }

    // Sidequests
    for (const auto& r : kSidequestRows) out.push_back(make_number(r.id, r.label, r.group, r.pc_offset, r.width, 0, r.max));
    // Thunder Plains towers (ThunderPlains.xaml.cs): calibrated (0/1, u8 each, PC 0x301..0x30A), attempts (u8 each,
    // PC 0x30B..0x314). Calibrated is bit 0 of its byte, the other bits stay as they are.
    for (int t = 1; t <= 10; ++t) {
        std::string n = std::to_string(t);
        out.push_back(make_flag("sidequests.thunder_plains.tower_" + n + "_calibrated", "Tower " + n + " Calibrated",
                                "Sidequests/Thunder Plains", 0x301 + (t - 1), 0));
    }
    for (int t = 1; t <= 10; ++t) {
        std::string n = std::to_string(t);
        out.push_back(make_number("sidequests.thunder_plains.tower_" + n + "_attempts", "Tower " + n + " Attempts",
                                  "Sidequests/Thunder Plains", 0x30B + (t - 1), 1, 0, 255));
    }
    // Assembly parts (PC 0xDC4, 3 x 3 u16). The reference only notes "A/S/Z -> A/D/S" for the rows and columns.
    const char* rows[] = {"A", "S", "Z"};
    const char* cols[] = {"A", "D", "S"};
    const char* row_keys[] = {"a", "s", "z"};
    const char* col_keys[] = {"a", "d", "s"};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            std::string r = rows[i], c = cols[j];
            out.push_back(make_number(std::string("sidequests.assembly_parts.") + row_keys[i] + "_" + col_keys[j], "Parts " + r + "-" + c,
                                      "Sidequests/Assembly Parts", 0xDC4 + (i * 3 + j) * 2, 2, 0, 65535));
        }
    return out;
}

}  // namespace ffxsm::detail

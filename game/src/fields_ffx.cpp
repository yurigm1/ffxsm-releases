// SPDX-License-Identifier: MIT
// FFX field table (docs/FIELD_ENGINE.md).
//
// Offsets of the character records, the overdrive flags and the overdrive mode names come from
// RyudoSynbios/game-tools-collection, src/lib/templates/final-fantasy-x/saveEditor/
// (template.ts, utils/fragment.ts, utils/resource.ts), MIT License, Copyright (c) RyudoSynbios.
// That template uses the PC HD layout (no prefix): pc() adds the 8-byte Switch prefix, so every
// number written below can be compared with the template as is.
//
// Stats (verified on the console 2026-11-27): the totals the game shows (record + 0x24 u32 Max HP, + 0x28 u32 Max MP,
// + 0x2F..0x36 u8 stats) are RECOMPUTED on load (base + Sphere Grid for characters, battles/Yuna/bonus for aeons), so
// editing them does not stick: they are "derived" (readable, hidden from the UI). What sticks are the template's "Base"
// values at +0x04 u32 HP, +0x08 u32 MP, +0x0C..+0x13 u8 stats; for aeons the same block holds the soul bonuses.
#include "ffxsm/fields.h"

namespace ffxsm::detail {
namespace {

constexpr size_t pc(size_t pc_offset) { return pc_offset + 8; }

constexpr size_t kPartyBase = pc(0x560C);  // 8 records (Tidus..Rikku, then Seymour, not exposed)
constexpr size_t kAeonBase = pc(0x5AAC);   // 10 records
constexpr size_t kRecordSize = 0x94;

const ChoiceName kOverdriveModes[] = {
    {0x00, "Warrior"}, {0x01, "Comrade"},   {0x02, "Stoic"},  {0x03, "Healer"}, {0x04, "Tactician"},
    {0x05, "Victim"},  {0x06, "Dancer"},    {0x07, "Avenger"}, {0x08, "Slayer"}, {0x09, "Hero"},
    {0x0A, "Rook"},    {0x0B, "Victor"},    {0x0C, "Coward"}, {0x0D, "Ally"},   {0x0E, "Sufferer"},
    {0x0F, "Daredevil"}, {0x10, "Loner"},
};

// One field of a repeated record (character, aeon...), relative to the record start.
struct RecordField {
    const char* id;
    const char* label;
    size_t rel;
    uint8_t width;
    FieldKind kind;
    uint32_t min, max;
    const ChoiceName* choices;
    size_t choice_count;
};

#define STAT(id, label, rel) {id, label, rel, 1, FieldKind::Number, 0, 255, nullptr, 0}
// the block the game builds the totals from (characters: starting stats; aeons: soul bonuses)
const RecordField kBaseStats[] = {
    {"base_hp", "Base HP", 0x04, 4, FieldKind::Number, 1, 99999, nullptr, 0},
    {"base_mp", "Base MP", 0x08, 4, FieldKind::Number, 0, 9999, nullptr, 0},
    STAT("base_strength", "Base Strength", 0x0C),
    STAT("base_defense", "Base Defense", 0x0D),
    STAT("base_magic", "Base Magic", 0x0E),
    STAT("base_magic_defense", "Base Magic Defense", 0x0F),
    STAT("base_agility", "Base Agility", 0x10),
    STAT("base_luck", "Base Luck", 0x11),
    STAT("base_evasion", "Base Evasion", 0x12),
    STAT("base_accuracy", "Base Accuracy", 0x13),
};
const RecordField kBonusStats[] = {
    {"bonus_hp", "Bonus HP", 0x04, 4, FieldKind::Number, 0, 99999, nullptr, 0},
    {"bonus_mp", "Bonus MP", 0x08, 4, FieldKind::Number, 0, 9999, nullptr, 0},
    STAT("bonus_strength", "Bonus Strength", 0x0C),
    STAT("bonus_defense", "Bonus Defense", 0x0D),
    STAT("bonus_magic", "Bonus Magic", 0x0E),
    STAT("bonus_magic_defense", "Bonus Magic Defense", 0x0F),
    STAT("bonus_agility", "Bonus Agility", 0x10),
    STAT("bonus_luck", "Bonus Luck", 0x11),
    STAT("bonus_evasion", "Bonus Evasion", 0x12),
    STAT("bonus_accuracy", "Bonus Accuracy", 0x13),
};
const RecordField kCurrent[] = {
    {"hp", "HP", 0x1C, 4, FieldKind::Number, 0, 99999, nullptr, 0},
    {"mp", "MP", 0x20, 4, FieldKind::Number, 0, 9999, nullptr, 0},
};
// the totals shown by the game (derived: recomputed when the save is loaded)
const RecordField kTotals[] = {
    {"max_hp", "Max HP", 0x24, 4, FieldKind::Number, 1, 99999, nullptr, 0},
    {"max_mp", "Max MP", 0x28, 4, FieldKind::Number, 0, 9999, nullptr, 0},
    STAT("strength", "Strength", 0x2F),
    STAT("defense", "Defense", 0x30),
    STAT("magic", "Magic", 0x31),
    STAT("magic_defense", "Magic Defense", 0x32),
    STAT("agility", "Agility", 0x33),
    STAT("luck", "Luck", 0x34),
    STAT("evasion", "Evasion", 0x35),
    STAT("accuracy", "Accuracy", 0x36),
};
#undef STAT

const RecordField kPartyExtra[] = {
    {"ap", "AP", 0x18, 4, FieldKind::Number, 0, 22000, nullptr, 0},
    {"sphere_level", "Sphere Level", 0x3B, 1, FieldKind::Number, 0, 99, nullptr, 0},
    {"overdrive", "Overdrive Gauge", 0x39, 1, FieldKind::Number, 0, 100, nullptr, 0},
    {"overdrive_mode", "Overdrive Mode", 0x38, 1, FieldKind::Choice, 0, 0x10, kOverdriveModes,
     sizeof(kOverdriveModes) / sizeof(kOverdriveModes[0])},
};

const RecordField kAeonExtra[] = {
    {"overdrive", "Overdrive Gauge", 0x39, 1, FieldKind::Number, 0, 20, nullptr, 0},
};

const char* const kParty[] = {"Tidus", "Yuna", "Auron", "Kimahri", "Wakka", "Lulu", "Rikku"};
const char* const kAeons[] = {"Valefor", "Ifrit", "Ixion", "Shiva", "Bahamut",
                              "Anima", "Yojimbo", "Cindy", "Sandy", "Mindy"};

// Learned overdrives: one bit each, consecutive from (byte, bit).
struct FlagRun {
    const char* character;
    size_t byte;  // PC offset
    int bit;
    const char* const* names;
    size_t count;
};
const char* const kSwordplay[] = {"Spiral Cut", "Slice & Dice", "Energy Rain", "Blitz Ace"};
const char* const kRonsoRage[] = {"Jump", "Fire Breath", "Seed Cannon", "Self-Destruct", "Thrust Kick", "Stone Breath",
                                  "Aqua Breath", "Doom", "White Wind", "Bad Breath", "Mighty Guard", "Nova"};
const char* const kSlots[] = {"Element Reels", "Attack Reels", "Status Reels", "Aurochs Reels"};
const char* const kFury[] = {"Blizzard Fury", "Fire Fury",    "Thunder Fury", "Water Fury",  "Fira Fury",
                             "Blizzara Fury", "Thundara Fury", "Watera Fury",  "Firaga Fury", "Blizzaga Fury",
                             "Thundaga Fury", "Waterga Fury", "Bio Fury",     "Demi Fury",   "Death Fury",
                             "Drain Fury",    "Osmose Fury",  "Flare Fury",   "Ultima Fury"};
#define RUN(c, byte, bit, names) {c, byte, bit, names, sizeof(names) / sizeof(names[0])}
const FlagRun kOverdrives[] = {
    RUN("Tidus", 0x3DAC, 0, kSwordplay),
    RUN("Kimahri", 0x3DAD, 0, kRonsoRage),
    RUN("Wakka", 0x3DAE, 4, kSlots),
    RUN("Lulu", 0x3DAF, 0, kFury),
};
#undef RUN

std::string slug(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') o += static_cast<char>(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) o += c;
        else if (!o.empty() && o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o;
}

template <size_t N>
void add_record(std::vector<FieldDef>& out, const char* group, const char* name, size_t base,
                const RecordField (&rows)[N], bool derived = false) {
    for (const auto& r : rows) {
        FieldDef f;
        f.id = "ffx." + slug(group) + "." + slug(name) + "." + r.id;
        f.label = r.label;
        f.group = std::string(group) + "/" + name;
        f.game = GameKind::FFX;
        f.offset = base + r.rel;
        f.width = r.width;
        f.kind = r.kind;
        f.min = r.min;
        f.max = r.max;
        f.choices = r.choices;
        f.choice_count = r.choice_count;
        f.derived = derived;
        out.push_back(f);
    }
}

}  // namespace

std::vector<FieldDef> ffx_field_table() {
    std::vector<FieldDef> out;
    for (size_t i = 0; i < sizeof(kParty) / sizeof(kParty[0]); ++i) {
        add_record(out, "Party", kParty[i], kPartyBase + i * kRecordSize, kBaseStats);
        add_record(out, "Party", kParty[i], kPartyBase + i * kRecordSize, kCurrent);
        add_record(out, "Party", kParty[i], kPartyBase + i * kRecordSize, kPartyExtra);
        add_record(out, "Party", kParty[i], kPartyBase + i * kRecordSize, kTotals, true);
    }
    for (size_t i = 0; i < sizeof(kAeons) / sizeof(kAeons[0]); ++i) {
        add_record(out, "Aeons", kAeons[i], kAeonBase + i * kRecordSize, kBonusStats);
        add_record(out, "Aeons", kAeons[i], kAeonBase + i * kRecordSize, kCurrent);
        add_record(out, "Aeons", kAeons[i], kAeonBase + i * kRecordSize, kAeonExtra);
        add_record(out, "Aeons", kAeons[i], kAeonBase + i * kRecordSize, kTotals, true);
    }
    for (const auto& run : kOverdrives) {
        for (size_t k = 0; k < run.count; ++k) {
            size_t bit = run.bit + k;
            FieldDef f;
            f.id = "ffx.overdrives." + slug(run.character) + "." + slug(run.names[k]);
            f.label = run.names[k];
            f.group = std::string("Overdrives/") + run.character;
            f.game = GameKind::FFX;
            f.offset = pc(run.byte + bit / 8);
            f.width = 1;
            f.mask = 1u << (bit % 8);
            f.kind = FieldKind::Toggle;
            f.min = 0;
            f.max = 1;
            out.push_back(f);
        }
    }
    for (auto* extra : {&ffx_events_fields, &ffx_misc_fields, &ffx_blitz_fields, &ffx_equip_fields, &ffx_abilities_fields}) {
        auto more = extra();
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

}  // namespace ffxsm::detail

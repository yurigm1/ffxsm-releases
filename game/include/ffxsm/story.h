// SPDX-License-Identifier: MIT
// FFX-2 story completion: the story flags (one bit per event), the completion percentage overall / per chapter / per
// location, single toggles and bulk complete/clear (docs/FIELD_ENGINE.md, "FFX-2 story"). Like edit.h nothing here
// touches the CRC: call fix_crc() once, after all edits (the write flow does).
//
// The flag area is 0x4000 bytes at PC 0x222C (Switch 0x2234, the 8-byte prefix). A bit SET means the event has NOT
// been seen yet; a new game starts with the 525 bits of the table set and the game clears one per event.
// Percentage (evidence in game/src/story.cpp): done = 525 - set bits in the area, exact value = done x 0.2 %
// (integer tenths: 2 x done, at most 100.0 %), in game = the exact value truncated (the save preview byte PC 0x0C).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ffxsm/changes.h"

namespace ffxsm {

constexpr size_t kStoryAreaPc = 0x222C;    // PC offset of the flag area (Switch: + 8)
constexpr size_t kStoryAreaSize = 0x4000;  // bytes
constexpr size_t kStoryPreviewPc = 0x0C;   // u8: story completion % shown in the load menu (header, outside the CRC)
constexpr size_t kStoryFactionPc = 0xC55;  // u8: 0 none yet, 1 Youth League, 2 New Yevon (ffx2.general.faction)
constexpr int kStoryNewGameBits = 525;     // set bits in a new game's flag area (= the table's flags)
constexpr int kStoryChapters = 5;
constexpr int kStoryTenthsPerFlag = 2;     // 0.2 % per event

struct StoryFlag {
    uint16_t byte;         // index in the flag area
    uint8_t mask;          // one bit
    uint8_t chapter;       // 1..5; 0 = alternative path (not part of a chapter's total, never touched by bulk actions)
    uint8_t faction;       // 0 = any, 1 = Youth League only, 2 = New Yevon only
    uint16_t segment;      // index in story_segments() (block of the reference walkthrough)
    const char* id;        // stable: "ffx2.story.1.luca.yuna_its_me"
    const char* location;  // "Luca"
    const char* name;      // "Yuna: It's me!"
};

// A block of the reference walkthrough (its comments): share and cumulative percentage in tenths, -1 = not given.
struct StorySegment {
    int8_t chapter;
    const char* label;
    int16_t share_tenths;
    int16_t cumulative_tenths;
};

const std::vector<StoryFlag>& story_flags();  // walkthrough order of the reference
const std::vector<StorySegment>& story_segments();
const StoryFlag* find_story_flag(const std::string& id);
// Locations of a chapter (0 = alternative paths) in first-appearance order; flags of one location in table order.
std::vector<std::string> story_locations(int chapter);
std::vector<const StoryFlag*> story_flags_at(int chapter, const std::string& location);  // "" = the whole chapter
const char* story_faction_name(int faction);  // "Youth League", "New Yevon", "" for 0
std::string story_scope_label(int chapter, const std::string& location);  // "Chapter 1/Luca", "Alternative paths"

// false when `data` is not an FFX-2 save (wrong size).
bool story_flag_done(const std::vector<uint8_t>& data, const StoryFlag& f, bool& done);
// Marks one event done (clears its bit) or not done (sets it) and updates the save preview percentage. Only that bit
// changes (plus the preview byte). false for a wrong buffer.
bool set_story_flag_done(std::vector<uint8_t>& data, const StoryFlag& f, bool done);

struct StoryCount {
    int done = 0, total = 0;
};
struct StoryProgress {
    bool ok = false;
    int set_bits = 0;      // bits set in the whole flag area (the game's count of events not seen)
    int stray_bits = 0;    // set bits the table does not know (0 on every save we have)
    int done = 0;          // kStoryNewGameBits - set_bits, at least 0
    int tenths = 0;        // exact percentage in tenths: min(1000, 2 * done)
    int game_percent = 0;  // what the game shows: tenths / 10 (truncated)
    int preview_percent = 0;  // the save's preview byte (PC 0x0C) as stored
    int faction = 0;          // PC 0xC55
    StoryCount chapter[kStoryChapters + 1];  // [0] alternative paths, [1..5] chapters (flags of the table)
    int furthest_chapter = 0;  // highest chapter with at least one event done (0: none)
};
StoryProgress story_progress(const std::vector<uint8_t>& data);
StoryCount story_count(const std::vector<uint8_t>& data, int chapter, const std::string& location);  // "" = chapter
// Tenths of a percent as text: 18 -> "1.8 %", 1000 -> "100.0 %".
std::string story_percent_text(int tenths);
// Share of a count: done / total in tenths of a percent (truncated), 0 for an empty count.
int story_share_tenths(const StoryCount& c);

// Bulk complete / clear of a chapter (location "") or one location. Complete marks the flags done except:
// alternative-path flags (chapter 0: bulk actions never touch them) and flags of a faction branch other than the save's
// (with no faction chosen yet, every faction flag is skipped): both branches are never completed together. Clear marks
// every flag of the scope not done (the new-game state). Bits outside the table are never touched. `dry_run`: count only.
struct StoryBulk {
    int changed = 0;           // flags that change
    int already = 0;           // flags already in the wanted state
    int skipped_faction = 0;   // complete: flags of the other (or an unchosen) faction branch left as they are
    int skipped_alternative = 0;
};
StoryBulk story_bulk(std::vector<uint8_t>& data, int chapter, const std::string& location, bool complete, bool dry_run = false);

// Rewrites the preview byte (PC 0x0C) from the flags; the story functions above do it themselves.
void update_story_preview(std::vector<uint8_t>& data);

// Rows for the changes list / history (describe_changes appends them for FFX-2). Up to kItemRowsPerKind changed flags:
// one row each, "Story: Yuna: It's me! (Chapter 1/Luca): Not done > Done". More: one row per location and direction,
// "Story events done (Chapter 1/Luca) (x8): Not done > Done" / "Story events undone (...) (x3): Done > Not done",
// and a chapter with more than kItemRowsPerKind such rows becomes one row "Story events done (Chapter 2) (x109)".
// Then "Story completion: 1.8 % > 24.2 %" when the percentage changed. Empty for wrong buffers or no change.
std::vector<Change> describe_story_changes(const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

}  // namespace ffxsm

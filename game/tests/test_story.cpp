// SPDX-License-Identifier: MIT
// FFX-2 story flags and completion percentage (game/include/ffxsm/story.h) on the chapter 1 fixture (Switch file) and the
// owner-supplied 100% saves (tests/fixtures/extra, PC layout: an 8-byte prefix is prepended).
// Run from the repository root. Usage: test_story FIXTURE_DIR
#include <set>
#include <string>
#include <vector>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/save.h"
#include "ffxsm/story.h"
#include "ffx_test_util.h"

using namespace ffxsm;

static std::vector<uint8_t> load_pc(const std::string& path) {
    std::vector<uint8_t> d(8, 0);
    const auto f = load(path);
    d.insert(d.end(), f.begin(), f.end());
    return d;
}

static size_t area(size_t byte) { return 8 + kStoryAreaPc + byte; }

static void check_table() {
    const auto& flags = story_flags();
    CHECK(flags.size() == static_cast<size_t>(kStoryNewGameBits));
    std::set<std::string> ids;
    std::set<std::pair<int, int>> bits;
    int per_chapter[kStoryChapters + 1] = {};
    for (const auto& f : flags) {
        CHECK(f.byte < kStoryAreaSize);
        CHECK(f.mask && !(f.mask & (f.mask - 1)));  // one bit
        CHECK(f.chapter <= kStoryChapters && f.faction <= 2);
        CHECK(f.segment < story_segments().size());
        CHECK(std::string(f.id).compare(0, 11, "ffx2.story.") == 0);
        CHECK(*f.location && *f.name);
        CHECK(ids.insert(f.id).second);
        CHECK(bits.insert({f.byte, f.mask}).second);
        CHECK(find_story_flag(f.id) == &f);
        ++per_chapter[f.chapter];
    }
    // the reference's ChapterTotals, plus 8 alternative-path flags
    CHECK(per_chapter[0] == 8 && per_chapter[1] == 126 && per_chapter[2] == 109 && per_chapter[3] == 77 && per_chapter[4] == 81 &&
          per_chapter[5] == 124);
    // the corrected rows (tools/gen_ffx2_story.py)
    CHECK(bits.count({0x8D6, 0x20}) && !bits.count({0xAD6, 0x20}));
    CHECK(bits.count({0x709, 0x04}));
    // faction rows: 11 Youth League, 17 New Yevon; one Youth League path = 489 common + 11 = 500 flags = 100.0 %
    int yl = 0, ny = 0, common = 0;
    for (const auto& f : flags) {
        if (!f.chapter) continue;
        yl += f.faction == 1;
        ny += f.faction == 2;
        common += f.faction == 0;
    }
    CHECK(yl == 11 && ny == 17 && common == 489);
    // the reference's blocks: the Youth League path ends at 100.0 %
    CHECK(story_segments().back().cumulative_tenths == 1000);
    // locations: every flag of a chapter is under one of its locations
    for (int c = 0; c <= kStoryChapters; ++c) {
        size_t n = 0;
        for (const auto& l : story_locations(c)) n += story_flags_at(c, l).size();
        CHECK(n == static_cast<size_t>(per_chapter[c]) && story_flags_at(c, "").size() == n);
    }
    CHECK(story_locations(1).front() == "Intro Mission");
    CHECK(story_percent_text(18) == "1.8 %" && story_percent_text(1000) == "100.0 %" && story_percent_text(0) == "0.0 %");
    CHECK(story_scope_label(1, "Luca") == "Chapter 1/Luca" && story_scope_label(0, "") == "Alternative paths");
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "build-host/fixtures";
    check_table();
    (void)&get;  // test_util.h helper, not needed here

    // ---- chapter 1 fixture (Switch file) ----
    const auto ch1 = load(dir + "/ffx2_main_001");
    CHECK(ch1.size() == layout_for(GameKind::FFX2).file_size);
    {
        const StoryProgress p = story_progress(ch1);
        CHECK(p.ok);
        CHECK(p.set_bits == 516 && p.stray_bits == 0);
        CHECK(p.done == 9 && p.tenths == 18 && p.game_percent == 1);
        CHECK(p.preview_percent == 1);  // the game's own value: 1.8 % truncated
        CHECK(p.faction == 0 && p.furthest_chapter == 1);
        CHECK(p.chapter[1].done == 9 && p.chapter[1].total == 126);
        for (int c = 2; c <= kStoryChapters; ++c) CHECK(p.chapter[c].done == 0);
        CHECK(p.chapter[0].done == 0 && p.chapter[0].total == 8);
        const StoryCount intro = story_count(ch1, 1, "Intro Mission");
        CHECK(intro.done == 8 && intro.total == 8 && story_share_tenths(intro) == 1000);
        const StoryCount air = story_count(ch1, 1, "Airship After Intro Mission");
        CHECK(air.done == 1 && air.total == 9);
        CHECK(story_share_tenths(story_count(ch1, 1, "")) == 71);  // 9 / 126 = 7.1 %
    }
    // single toggle: one bit and the preview byte change, round trip restores the file
    {
        auto e = ch1;
        const StoryFlag* luca = nullptr;
        for (const StoryFlag* f : story_flags_at(1, "Luca")) luca = luca ? luca : f;
        CHECK(luca != nullptr);
        bool done = true;
        CHECK(story_flag_done(e, *luca, done) && !done);
        CHECK(set_story_flag_done(e, *luca, true));
        CHECK(story_flag_done(e, *luca, done) && done);
        size_t diff = 0;
        for (size_t i = 0; i < e.size(); ++i) diff += e[i] != ch1[i];
        CHECK(diff == 2);  // the flag's byte and the preview (10 done = 2.0 %: preview 1 -> 2)
        CHECK(story_progress(e).tenths == 20 && e[8 + kStoryPreviewPc] == 2);
        CHECK(e[area(luca->byte)] == (ch1[area(luca->byte)] & ~luca->mask));
        auto ch = describe_changes(GameKind::FFX2, ch1, e);
        CHECK(ch.size() == 2);
        CHECK(ch.size() == 2 && ch[0].label == std::string("Story: ") + luca->name + " (Chapter 1/Luca)" && ch[0].before == "Not done" &&
              ch[0].after == "Done");
        CHECK(ch.size() == 2 && ch[1].label == "Story completion" && ch[1].before == "1.8 %" && ch[1].after == "2.0 %");
        CHECK(set_story_flag_done(e, *luca, false));
        CHECK(e == ch1);
        CHECK(describe_changes(GameKind::FFX2, ch1, e).empty());
    }
    // bulk: complete a location, then the chapter; the faction rule; clear restores; bits outside the table untouched
    {
        auto e = ch1;
        const StoryBulk dry = story_bulk(e, 1, "Luca", true, true);
        CHECK(dry.changed == 8 && dry.already == 0 && e == ch1);
        const StoryBulk r = story_bulk(e, 1, "Luca", true);
        CHECK(r.changed == 8 && story_count(e, 1, "Luca").done == 8);
        auto ch = describe_changes(GameKind::FFX2, ch1, e);  // 8 flags: still one row each, then the percentage
        CHECK(ch.size() == 9 && ch.back().after == "3.4 %");
        CHECK(story_bulk(e, 1, "", true).changed == 126 - 9 - 8);
        CHECK(story_count(e, 1, "").done == 126);
        CHECK(story_progress(e).tenths == 252 && e[8 + kStoryPreviewPc] == 25);  // the reference: end of chapter 1 = 25.2 %
        ch = describe_changes(GameKind::FFX2, ch1, e);
        // 117 flags in 19 locations of one chapter -> more than kItemRowsPerKind rows: one chapter row
        CHECK(ch.size() == 2 && ch[0].label == "Story events done (Chapter 1) (x117)" && change_count(ch[0]) == 117);
        CHECK(ch.size() == 2 && ch[1].label == "Story completion" && ch[1].after == "25.2 %");
        // only the bits of the table changed
        for (size_t i = 0; i < kStoryAreaSize; ++i) {
            const uint8_t changed = e[area(i)] ^ ch1[area(i)];
            for (int b = 0; b < 8; ++b)
                if (changed & (1 << b)) {
                    bool known = false;
                    for (const auto& f : story_flags()) known = known || (f.byte == i && f.mask == (1 << b));
                    CHECK(known);
                }
        }
        // chapter 2 without a faction: faction rows are skipped
        auto f0 = e;
        const StoryBulk c2 = story_bulk(f0, 2, "", true);
        CHECK(c2.skipped_faction > 0);
        int faction_rows = 0;
        for (const StoryFlag* f : story_flags_at(2, "")) faction_rows += f->faction != 0;
        CHECK(c2.skipped_faction == faction_rows && c2.changed == 109 - faction_rows);
        // with Youth League chosen: Youth League rows are completed, New Yevon rows never
        auto yl = e;
        yl[8 + kStoryFactionPc] = 1;
        const StoryBulk y = story_bulk(yl, 2, "", true);
        int ny_rows = 0;
        for (const StoryFlag* f : story_flags_at(2, "")) ny_rows += f->faction == 2;
        CHECK(y.skipped_faction == ny_rows && y.changed == 109 - ny_rows);
        for (const StoryFlag* f : story_flags_at(2, "")) {
            bool done = false;
            story_flag_done(yl, *f, done);
            CHECK(done == (f->faction != 2));
        }
        // a location of several directions: one row per location and direction
        auto mixed = yl;
        story_bulk(mixed, 1, "Luca", false);
        story_bulk(mixed, 1, "Kilika", false);
        ch = describe_changes(GameKind::FFX2, yl, mixed);
        CHECK(ch.size() == 3 && ch[0].label == "Story events undone (Chapter 1/Kilika) (x8)" && ch[0].before == "Done" &&
              ch[0].after == "Not done");
        CHECK(ch.size() == 3 && ch[1].label == "Story events undone (Chapter 1/Luca) (x8)");
        // clear every chapter: back to the new-game state except the alternative paths, which bulk never completes
        for (int c = 1; c <= kStoryChapters; ++c) story_bulk(yl, c, "", false);
        const StoryProgress p0 = story_progress(yl);
        CHECK(p0.set_bits == kStoryNewGameBits && p0.tenths == 0 && yl[8 + kStoryPreviewPc] == 0);
        // the alternative paths: bulk complete never touches them, clear does
        const StoryBulk alt = story_bulk(yl, 0, "", true, true);
        CHECK(alt.changed == 0 && alt.skipped_alternative == 8);
        // clear chapter 1 of the edited copy, then restore the original 9 events by hand: identical to the fixture
        story_bulk(e, 1, "", false);
        for (const auto& f : story_flags()) {
            bool was = false;
            story_flag_done(ch1, f, was);
            if (was) set_story_flag_done(e, f, true);
        }
        CHECK(e == ch1);
    }
    // the CRC still covers the area: an edited copy gets a new CRC when fixed
    {
        auto e = ch1;
        story_bulk(e, 1, "", true);
        CHECK(fix_crc(GameKind::FFX2, e));
        CHECK(inspect("ffx2_main_001", e).valid);
    }
    // wrong buffers
    {
        std::vector<uint8_t> small(100, 0);
        bool done = false;
        CHECK(!story_progress(small).ok);
        CHECK(!story_flag_done(small, story_flags()[0], done));
        CHECK(!set_story_flag_done(small, story_flags()[0], true));
        CHECK(story_bulk(small, 1, "", true).changed == 0);
        CHECK(describe_story_changes(small, small).empty());
    }

    // ---- the owner's 100% saves: Story 100% in game ----
    for (const char* name : {"ffx2_100pct_perfect_ending", "ffx2_100pct_shinra_ending"}) {
        const auto d = load_pc(std::string("tests/fixtures/extra/") + name);
        CHECK(d.size() == layout_for(GameKind::FFX2).file_size);
        const StoryProgress p = story_progress(d);
        CHECK(p.ok && p.set_bits == 0 && p.stray_bits == 0);
        CHECK(p.tenths == 1000 && p.game_percent == 100 && p.preview_percent == 100);
        for (int c = 0; c <= kStoryChapters; ++c) CHECK(p.chapter[c].done == p.chapter[c].total);
        CHECK(p.furthest_chapter == 5);
        auto e = d;
        update_story_preview(e);
        CHECK(e == d);  // the preview rule reproduces the game's byte
        // clearing a location and completing it again (faction rows of the save's branch only) is a round trip of
        // the common flags; the other branch's rows stay as cleared
        story_bulk(e, 5, "Farplane", false);
        CHECK(story_count(e, 5, "Farplane").done == 0);
        CHECK(story_progress(e).tenths == 1000);  // 501 done of 525 is still more than 100 %
        story_bulk(e, 5, "Farplane", true);
        CHECK(e == d);
    }
    std::printf("story: %s (%d failures)\n", fails ? "FAILED" : "OK", fails);
    return fails ? 1 : 0;
}

// SPDX-License-Identifier: MIT
// FFX-2 Story screens (UI_LOGIC 1.6): overview (exact %, in-game %, chapters), a chapter (locations, bulk), a location
// (one toggle row per event, bulk). Every screen reads the flags from the working copy when drawn.
#include "ffxsm/story.h"
#include "ffx_ui_logic.hpp"
#include "ffx_screens.hpp"
#include "widgets.hpp"

using namespace ffxsm;

namespace {

std::string chapter_name(int chapter) { return chapter ? "Chapter " + std::to_string(chapter) : "Alternative paths"; }

void warning() {
    ui::spacer(4);
    ui::text(uilogic::kStoryWarning, ui::col::kWarning, ui::kFontSmall);
}

// "Complete this ..." / "Clear this ...": confirmation with the counts, then story_bulk.
void bulk_row(App& app, const Ctx& ctx, int chapter, const std::string& location, bool complete) {
    const auto t = uilogic::story_bulk_text(ctx->cur.bytes, chapter, location, complete);
    ui::RowOpts o;
    if (!t.possible) o.detail_color = ui::col::kTextDim;
    if (!ui::row(complete ? "done" : "clear", t.label, t.detail, o)) return;
    if (!t.possible) { app.message(t.text); return; }
    Ctx c = ctx;
    app.confirm(t.text, t.button, [c, chapter, location, complete]() {
        if (story_bulk(c->cur.bytes, chapter, location, complete).changed) c->changed();
    });
}

class LocationScreen : public Screen {
  public:
    LocationScreen(Ctx ctx, int chapter, std::string location)
        : ctx_(std::move(ctx)), chapter_(chapter), location_(std::move(location)), flags_(story_flags_at(chapter_, location_)) {}
    std::string title() const override { return location_ + " (" + chapter_name(chapter_) + ")"; }

    void draw(App& app) override {
        const StoryCount c = story_count(ctx_->cur.bytes, chapter_, location_);
        ui::header(location_ + " (" + chapter_name(chapter_) + "): " + std::to_string(c.done) + " / " + std::to_string(c.total) + " done, " +
                   story_percent_text(story_share_tenths(c)));
        const std::string ref = uilogic::story_reference_text(chapter_, location_);
        ui::text("Story completion " + uilogic::story_overall_text(story_progress(ctx_->cur.bytes)) + "." +
                     (ref.empty() ? std::string() : " Reference walkthrough for this location: " + ref + "."),
                 ui::col::kTextDim, ui::kFontSmall);
        warning();
        if (chapter_) {
            ui::grid_fixed("##bulk", 2, 2, [&](int i) { bulk_row(app, ctx_, chapter_, location_, i == 0); });
        }
        ui::header("Events (A marks an event done / not done)");
        ui::grid("##ev", static_cast<int>(flags_.size()), 1, [&](int i) {
            const StoryFlag& f = *flags_[i];
            bool done = false;
            story_flag_done(ctx_->cur.bytes, f, done);
            ui::RowOpts o;
            o.detail_color = done ? ui::col::kAccent : ui::col::kTextDim;
            if (ui::row("f", uilogic::story_flag_label(f), done ? "Done" : "Not done", o)) {  // A flips it in place
                set_story_flag_done(ctx_->cur.bytes, f, !done);
                ctx_->changed();
            }
        });
    }

  private:
    Ctx ctx_;
    int chapter_;
    std::string location_;
    std::vector<const StoryFlag*> flags_;
};

class ChapterScreen : public Screen {
  public:
    ChapterScreen(Ctx ctx, int chapter) : ctx_(std::move(ctx)), chapter_(chapter), locations_(story_locations(chapter)) {}
    std::string title() const override { return chapter_name(chapter_) + " (Story)"; }

    void draw(App& app) override {
        const StoryCount c = story_count(ctx_->cur.bytes, chapter_, "");
        ui::header(chapter_name(chapter_) + ": " + uilogic::story_chapter_detail(chapter_, c));
        if (chapter_) {
            warning();
            ui::grid_fixed("##bulk", 2, 2, [&](int i) { bulk_row(app, ctx_, chapter_, "", i == 0); });
        } else {
            ui::text("Events of paths a full run does not take (for example \"don't help Tobli in Chapter 1\"). They are not part of "
                     "a chapter and bulk actions never touch them; the game counts them like any other event.",
                     ui::col::kTextDim, ui::kFontSmall);
        }
        ui::header("Locations (A opens one)");
        ui::grid("##loc", static_cast<int>(locations_.size()), 2, [&](int i) {
            if (ui::row("l", locations_[i], uilogic::story_count_text(story_count(ctx_->cur.bytes, chapter_, locations_[i]))))
                app.push(std::make_unique<LocationScreen>(ctx_, chapter_, locations_[i]));
        });
    }

  private:
    Ctx ctx_;
    int chapter_;
    std::vector<std::string> locations_;
};

class StoryScreen : public Screen {
  public:
    explicit StoryScreen(Ctx ctx) : ctx_(std::move(ctx)) {}
    std::string title() const override { return "Story"; }

    void draw(App& app) override {
        const StoryProgress p = story_progress(ctx_->cur.bytes);
        if (!p.ok) { ui::text("This save has no readable story flags."); return; }
        ui::header("Story completion " + uilogic::story_overall_text(p));
        ui::text(std::to_string(p.done) + " of " + std::to_string(kStoryNewGameBits) +
                     " story events done, 0.2 % each (100 % = 500 events; the game shows the value truncated). Furthest chapter "
                     "with events done: " + (p.furthest_chapter ? std::to_string(p.furthest_chapter) : std::string("none")) +
                     ". Faction: " + (p.faction == 1 || p.faction == 2 ? story_faction_name(p.faction) : "none chosen yet") + ".",
                 ui::col::kTextDim, ui::kFontSmall);
        if (p.preview_percent != p.game_percent)
            ui::text("The save's load-menu preview says " + std::to_string(p.preview_percent) + " %; it is updated when an event changes.",
                     ui::col::kTextDim, ui::kFontSmall);
        if (p.stray_bits)
            ui::text(std::to_string(p.stray_bits) + " set bit(s) in the flag area are not in the event list; they count as events not "
                     "done and are never changed here.", ui::col::kWarning, ui::kFontSmall);
        warning();
        ui::header("Chapters (A opens one)");
        ui::grid("##ch", kStoryChapters + 1, 1, [&](int i) {
            const int chapter = i < kStoryChapters ? i + 1 : 0;
            if (ui::row("c", chapter_name(chapter), uilogic::story_chapter_detail(chapter, p.chapter[chapter])))
                app.push(std::make_unique<ChapterScreen>(ctx_, chapter));
        });
    }

  private:
    Ctx ctx_;
};

}  // namespace

void push_story(App& app, Ctx ctx) {
    if (!story_progress(ctx->cur.bytes).ok) { app.message("This save has no readable story flags."); return; }
    app.push(std::make_unique<StoryScreen>(std::move(ctx)));
}

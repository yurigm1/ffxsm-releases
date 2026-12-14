// SPDX-License-Identifier: MIT
// FFX-2 Last Mission screens (UI_LOGIC 3.4b): Items (the 20 slots of the item menu, like the normal Items screen) and
// Dresspheres (the dressphere entries; level, HP and both bonus sets per entry; add one). Data: core lastmission.h.
#include <algorithm>

#include "ffxsm/changes.h"
#include "ffxsm/lastmission.h"
#include "ffx_ui_logic.hpp"
#include "ffx_screens.hpp"
#include "widgets.hpp"

using namespace ffxsm;

namespace {

constexpr uint32_t kRemove = 0xFFFF0000u;  // picker value: empty the slot

void ask_value(App& app, const std::string& title, uint32_t lo, uint32_t hi, uint32_t cur, std::function<void(uint32_t)> done) {
    App::NumberRequest rq;
    rq.title = title;
    rq.hint = std::to_string(lo) + " to " + group_digits(hi);
    rq.initial = cur;
    rq.digits = uilogic::number_digits(hi);
    rq.done = [lo, hi, done](int64_t n) { done(static_cast<uint32_t>(n < lo ? lo : n > hi ? hi : n)); };
    app.ask_number(std::move(rq));
}

void push_sphere(App& app, Ctx ctx, int slot);

// Adds a dressphere of `type` to `slot` after a confirmation that names its values, then opens its page.
void add_sphere_confirm(App& app, const Ctx& ctx, uint16_t type, int slot, bool replace = false) {
    const LmSphereStats s = lm_sphere_defaults(ctx->cur.bytes, type);
    app.confirm(uilogic::lm_new_dressphere_text(type, s, slot), "Add " + lm_type_name(type), [ctx, type, slot, s, replace, &app]() {
        if (replace && lm_remove(ctx->cur.bytes, slot) != LmResult::Ok) { app.message("The old item could not be removed."); return; }
        const LmResult r = lm_add_dressphere(ctx->cur.bytes, slot, type, s);
        if (r != LmResult::Ok) { app.message(lm_result_text(r)); return; }
        ctx->changed();
        push_sphere(app, ctx, slot);
    });
}

// ---- one dressphere entry ----
class SphereScreen : public Screen {
  public:
    SphereScreen(Ctx ctx, int slot) : ctx_(std::move(ctx)), slot_(slot) {}
    std::string title() const override { return title_; }

    void draw(App& app) override {
        const LmTable t = lm_read(ctx_->cur.bytes);
        const LmEntry* e = t.ok ? t.at_slot(slot_) : nullptr;
        if (!e || e->kind() != LmKind::Dressphere) {
            ui::text("This slot holds no dressphere any more.", ui::col::kTextDim);
            return;
        }
        const LmEntry cur = *e;
        title_ = lm_type_name(cur.type) + " Lv." + std::to_string(cur.level) + " (item slot " + std::to_string(slot_ + 1) + ")";
        ui::info_row("Position", cur.equipped() ? lm_equip_text(cur.qty) + (cur.qty == 0 ? " (main: its main bonus counts)" : " (its sub bonus counts)")
                                                : "in the bag (equip it in the game)");
        ui::header("Values");
        ui::grid("##sv", 3, 3, [&](int i) {
            static const char* const kL[3] = {"Level", "HP", "Max HP"};
            const LmSphereValue v[3] = {LmSphereValue::Level, LmSphereValue::Hp, LmSphereValue::MaxHp};
            const uint32_t val = lm_sphere_value(cur, v[i], 0);
            if (!ui::row("v", kL[i], group_digits(val))) return;
            const uint32_t lo = i == 1 ? 0 : 1, hi = i == 0 ? kLmSphereLevelMax : i == 1 ? cur.max_hp : kLmSphereHpMax;
            Ctx ctx = ctx_;
            const int slot = slot_;
            const LmSphereValue which = v[i];
            ask_value(app, kL[i], lo, hi, val, [ctx, slot, which](uint32_t n) {
                if (lm_set_sphere(ctx->cur.bytes, slot, which, 0, n) == LmResult::Ok) ctx->changed();
            });
        });
        ui::text("Level, HP and bonuses are written as typed: the game adds 3 bonus points per level only when it levels the "
                 "dressphere itself.", ui::col::kTextDim, ui::kFontSmall);
        bonus_grid(app, cur, true);
        if (ui::toggle_row("follow", "Sub bonus follows the main bonus (half, rounded up)", follow_)) follow_ = !follow_;
        bonus_grid(app, cur, false);
        ui::header("Remove");
        if (ui::row("remove", "Remove this " + lm_type_name(cur.type), cur.equipped() ? "also takes it off (untested)" : "slot " + std::to_string(slot_ + 1) + " becomes Empty")) {
            Ctx ctx = ctx_;
            const int slot = slot_;
            const bool eq = cur.equipped();
            app.confirm("Remove " + lm_entry_text(cur) + " from slot " + std::to_string(slot_ + 1) + "?" +
                            (eq ? "\n\nIt is equipped: it is taken off first (UNTESTED in the game; the game recalculates HP and the bonuses itself)." : "") +
                            "\n\nIt stays pending until you write the save.",
                        "Remove", [ctx, slot, eq, &app]() {
                            const LmResult r = lm_remove(ctx->cur.bytes, slot, eq);
                            if (r != LmResult::Ok) { app.message(lm_result_text(r)); return; }
                            ctx->changed();
                            app.pop();
                        });
        }
    }

  private:
    void bonus_grid(App& app, const LmEntry& cur, bool main) {
        ui::header(main ? "Main bonus (counts when it is the 1st dressphere)" : "Sub bonus (counts as 2nd to 5th dressphere)");
        ui::grid(main ? "##bm" : "##bs", 6, 3, [&](int i) {
            const uint32_t val = main ? cur.main[i] : cur.sub[i];
            if (!ui::row("b", kLmStatLabels[i], std::to_string(val))) return;
            Ctx ctx = ctx_;
            const int slot = slot_;
            const bool follow = follow_ && main;
            ask_value(app, std::string(main ? "Main bonus " : "Sub bonus ") + kLmStatLabels[i], 0, kLmBonusMax, val,
                      [ctx, slot, main, i, follow](uint32_t n) {
                          if (lm_set_sphere(ctx->cur.bytes, slot, main ? LmSphereValue::Main : LmSphereValue::Sub, i, n, follow) == LmResult::Ok)
                              ctx->changed();
                      });
        });
    }
    Ctx ctx_;
    int slot_;
    bool follow_ = true;
    std::string title_ = "Dressphere";
};

void push_sphere(App& app, Ctx ctx, int slot) { app.push(std::make_unique<SphereScreen>(std::move(ctx), slot)); }

// ---- the dressphere list ----
class DresspheresScreen : public Screen {
  public:
    explicit DresspheresScreen(Ctx ctx) : ctx_(std::move(ctx)) {}
    std::string title() const override { return "Dresspheres"; }

    void draw(App& app) override {
        const LmTable t = lm_read(ctx_->cur.bytes);
        if (!t.ok) {
            ui::text("The item table of this save does not look as expected (" + t.error + "): nothing can be changed here.", ui::col::kWarning);
            return;
        }
        ui::info_row("Overall (status screen)", uilogic::lm_stats_text(lm_overall_stats(ctx_->cur.bytes)));
        std::vector<LmEntry> spheres;
        for (const auto& e : t.entries)
            if (e.kind() == LmKind::Dressphere) spheres.push_back(e);
        std::sort(spheres.begin(), spheres.end(), [](const LmEntry& a, const LmEntry& b) {
            const uint32_t pa = a.equipped() ? a.qty : 99, pb = b.equipped() ? b.qty : 99;  // sort key only
            return pa != pb ? pa < pb : a.slot < b.slot;
        });
        ui::header(std::to_string(spheres.size()) + " dresspheres (equipped first): A edits level, HP and bonuses");
        if (spheres.empty()) ui::text("No dressphere in the items.", ui::col::kTextDim);
        ui::grid("##spheres", static_cast<int>(spheres.size()), 2, [&](int i) {
            const auto& e = spheres[i];
            const std::string detail = lm_equip_text(e.qty) + ", HP " + std::to_string(e.hp) + "/" + std::to_string(e.max_hp) + ", slot " +
                                       std::to_string(e.slot + 1);
            if (ui::row("s", lm_type_name(e.type) + " Lv." + std::to_string(e.level), detail)) push_sphere(app, ctx_, e.slot);
        });
        ui::header("Add");
        const int free_slot = lm_first_empty_slot(ctx_->cur.bytes);
        if (ui::row("add", "Add a dressphere...", free_slot < 0 ? "no empty slot" : "into slot " + std::to_string(free_slot + 1))) {
            if (free_slot < 0) { app.message(lm_result_text(LmResult::TableFull)); return; }
            std::vector<PickOption> opts;
            for (const auto& ty : lm_types(LmKind::Dressphere)) {
                const LmSphereStats s = lm_sphere_defaults(ctx_->cur.bytes, ty.id);
                opts.push_back({ty.name, ty.id, s.from_save ? "like yours, Lv." + std::to_string(s.level) : s.known ? "level-1 values known" : "values guessed"});
            }
            Ctx ctx = ctx_;
            push_picker(app, "New dressphere (slot " + std::to_string(free_slot + 1) + ")", std::move(opts), 0xFFFFFFFFu,
                        [ctx, free_slot, &app](uint32_t type) {
                            app.defer([ctx, free_slot, type, &app]() { add_sphere_confirm(app, ctx, static_cast<uint16_t>(type), free_slot); });
                            return true;
                        });
        }
    }

  private:
    Ctx ctx_;
};

// ---- Items: like the normal Items screen (UI_LOGIC 3.4): actions, then the 20 slots, 2 per line ----
class LmItemsScreen : public Screen {
  public:
    explicit LmItemsScreen(Ctx ctx) : ctx_(std::move(ctx)) { reload(); }
    std::string title() const override { return "Items"; }
    bool page_keys() const override { return false; }
    bool uses_minus() const override { return true; }
    void hints(std::vector<Hint>& h) const override {
        h.push_back({BTN_MINUS, "Info"});
        h.push_back({BTN_L, ""});
        h.push_back({BTN_R, "+-1"});
        h.push_back({BTN_ZL, ""});
        h.push_back({BTN_ZR, "+-10"});
    }
    void on_resume(App&) override { reload(); }

    void draw(App& app) override {
        if (version_ != ctx_->version) reload();
        if (all_.empty()) {
            ui::text("The item table of this save does not look as expected (" + lm_read(ctx_->cur.bytes).error + "): nothing can be changed here.",
                     ui::col::kWarning);
            return;
        }
        size_t used = 0;
        for (const auto& s : all_) used += !s.empty;
        ui::header("Last Mission items: " + std::to_string(used) + " of " + std::to_string(kLmMenuSlots) + " slots used, quantities 1-" +
                   std::to_string(kLmQtyMax));
        draw_actions(app);
        ui::header(std::string("Slots (") + item_filter_name(filter_) + ", " + std::to_string(shown_.size()) +
                   "): A changes the item / opens a dressphere, L/R +-1, ZL/ZR +-10");
        if (shown_.empty()) ui::text(filter_ == ItemFilter::Empty ? "No empty slot." : "No items.", ui::col::kTextDim);
        int focus = -1;
        if (focus_slot_ >= 0 && !app.dialog_open()) {
            for (size_t i = 0; i < shown_.size(); ++i)
                if (shown_[i].slot == focus_slot_) focus = static_cast<int>(i);
            focus_slot_ = -1;
        }
        bool changed = false;
        ui::grid("##lmitems", static_cast<int>(shown_.size()), 2, [&](int i) {
            const auto& s = shown_[i];
            ui::RowOpts o;
            if (s.empty) o.detail_color = ui::col::kDisabled;
            const bool act = ui::row("i", uilogic::lm_slot_label(s), uilogic::lm_slot_detail(s), o);
            if (ImGui::IsItemFocused()) last_slot_ = s.slot;
            if (ImGui::IsItemFocused() && !s.empty && app.pressed(BTN_MINUS)) {
                const std::string d = lm_type_desc(s.e.type);
                app.message(lm_type_name(s.e.type) + "\n\n" + (d.empty() ? "No description known." : d));
            }
            if (ImGui::IsItemFocused() && !s.empty && s.e.kind() == LmKind::Item) {
                int delta = 0;
                if (app.repeated(BTN_L)) delta = -1;
                else if (app.repeated(BTN_R)) delta = +1;
                else if (app.pressed(BTN_ZL)) delta = -10;
                else if (app.pressed(BTN_ZR)) delta = +10;
                if (delta && lm_adjust_qty(ctx_->cur.bytes, s.slot, delta)) {
                    ctx_->changed();
                    changed = true;
                }
            }
            if (act) open_slot(app, s);
        }, focus, focus >= 0);
        if (changed) reload();
    }

  private:
    void draw_actions(App& app) {
        ui::grid_fixed("##lmact", 6, 3, [&](int i) {
            switch (i) {
                case 0:
                    if (ui::row("filter", "Show", item_filter_name(filter_)))
                        set_filter(filter_ == ItemFilter::All ? ItemFilter::Owned : filter_ == ItemFilter::Owned ? ItemFilter::Empty : ItemFilter::All);
                    break;
                case 1:
                    if (ui::row("jump", "Jump to slot...", "1-" + std::to_string(kLmMenuSlots))) {
                        ask_value(app, "Jump to slot", 1, kLmMenuSlots, static_cast<uint32_t>(last_slot_ + 1), [this](uint32_t n) { focus_on(static_cast<int>(n) - 1); });
                    }
                    break;
                case 2:
                    if (ui::row("find", "Find item...", std::to_string(lm_types(LmKind::Item).size()) + " names")) open_find(app);
                    break;
                default: bulk_row(app, i == 3 ? uilogic::ItemBulk::SetAllMax : i == 4 ? uilogic::ItemBulk::AddMissing : uilogic::ItemBulk::ClearAll);
            }
        });
    }
    void bulk_row(App& app, uilogic::ItemBulk b) {
        const auto t = uilogic::lm_item_bulk_text(b, counts_);
        ui::RowOpts o;
        if (!t.possible) o.detail_color = ui::col::kTextDim;
        if (!ui::row("bulk", t.label, t.detail, o)) return;
        if (!t.possible) { app.message(t.text); return; }
        app.confirm(t.text, t.button, [this, b]() {
            if (uilogic::run_lm_item_bulk(b, ctx_->cur.bytes)) ctx_->changed();
            reload();
        });
    }
    void set_filter(ItemFilter f) {
        filter_ = f;
        shown_.clear();
        for (const auto& s : all_)
            if (f == ItemFilter::All || s.empty == (f == ItemFilter::Empty)) shown_.push_back(s);
    }
    void focus_on(int slot) {
        bool listed = false;
        for (const auto& s : shown_) listed = listed || s.slot == slot;
        if (!listed) set_filter(ItemFilter::All);
        focus_slot_ = slot;
    }
    void open_find(App& app) {
        std::vector<PickOption> opts;
        for (const auto& ty : lm_types(LmKind::Item)) {
            std::string detail = "not owned";
            for (const auto& s : all_)
                if (!s.empty && s.e.type == ty.id) { detail = "slot " + std::to_string(s.slot + 1) + ", " + std::to_string(s.e.qty); break; }
            opts.push_back({ty.name, ty.id, detail});
        }
        Ctx ctx = ctx_;
        push_picker(app, "Find item", std::move(opts), 0xFFFFFFFFu, [this, ctx, &app](uint32_t id) {
            for (const auto& s : all_)
                if (!s.empty && s.e.type == id) { focus_on(s.slot); return true; }
            const int free_slot = lm_first_empty_slot(ctx->cur.bytes);
            const std::string name = lm_type_name(static_cast<uint16_t>(id));
            if (free_slot < 0) { app.message(name + " is not in your items and all 20 slots are in use: remove something first."); return false; }
            app.confirm(name + " is not in your items. Add it to slot " + std::to_string(free_slot + 1) + ", the first empty slot, with quantity 1?",
                        "Add to slot " + std::to_string(free_slot + 1), [this, ctx, id, free_slot]() {
                            if (lm_add_item(ctx->cur.bytes, free_slot, static_cast<uint16_t>(id), 1) != LmResult::Ok) return;
                            ctx->changed();
                            reload();
                            focus_on(free_slot);
                        });
            return true;
        });
    }
    void open_slot(App& app, const LmSlot& s) {
        Ctx ctx = ctx_;
        const int slot = s.slot;
        if (!s.empty && s.e.kind() == LmKind::Dressphere) { push_sphere(app, ctx, slot); return; }
        if (!s.empty && s.e.kind() != LmKind::Item) {  // accessory or unknown entry: it can only be removed
            app.confirm("Remove " + lm_entry_text(s.e) + " from slot " + std::to_string(slot + 1) + "?\n\nIt stays pending until you write the save.",
                        "Remove", [ctx, slot, &app]() {
                            const LmResult r = lm_remove(ctx->cur.bytes, slot);
                            if (r != LmResult::Ok) app.message(lm_result_text(r));
                            else ctx->changed();
                        });
            return;
        }
        std::vector<PickOption> opts;
        if (!s.empty) opts.push_back({"Remove (the slot becomes Empty)", kRemove});
        for (const auto& ty : lm_types(LmKind::Item)) opts.push_back({ty.name, ty.id});
        const std::string spare = s.empty ? "new, in the bag" : "replaces the item, new in the bag";
        for (const auto& ty : lm_types(LmKind::Dressphere)) opts.push_back({std::string(ty.name) + " (dressphere)", ty.id, spare});
        for (const auto& ty : lm_types(LmKind::Accessory)) opts.push_back({std::string(ty.name) + " (accessory)", ty.id, "untested"});
        const std::string title = (s.empty ? "Item for empty slot " : "Item for slot ") + std::to_string(slot + 1);
        push_picker(app, title, std::move(opts), s.empty ? 0xFFFFFFFFu : s.e.type, [ctx, slot, empty = s.empty, &app](uint32_t v) {
            LmResult r = LmResult::Ok;
            if (v == kRemove) r = lm_remove(ctx->cur.bytes, slot);
            else if (!empty && lm_kind(static_cast<uint16_t>(v)) == LmKind::Item) r = lm_set_item_type(ctx->cur.bytes, slot, static_cast<uint16_t>(v));
            else if (lm_kind(static_cast<uint16_t>(v)) == LmKind::Dressphere) {
                app.defer([ctx, slot, v, empty, &app]() { add_sphere_confirm(app, ctx, static_cast<uint16_t>(v), slot, !empty); });
                return true;
            } else if (lm_kind(static_cast<uint16_t>(v)) == LmKind::Accessory) {
                app.defer([ctx, slot, v, empty, &app]() {
                    app.confirm("Accessories are UNTESTED: no sample save has one, the entry is built like a dressphere in the bag. Add " +
                                    lm_type_name(static_cast<uint16_t>(v)) + " to slot " + std::to_string(slot + 1) + " anyway?",
                                "Add", [ctx, slot, v, empty, &app]() {
                                    if (!empty && lm_remove(ctx->cur.bytes, slot) != LmResult::Ok) { app.message("The old item could not be removed."); return; }
                                    const LmResult r2 = lm_add_item(ctx->cur.bytes, slot, static_cast<uint16_t>(v), 1);
                                    if (r2 != LmResult::Ok) app.message(lm_result_text(r2));
                                    else ctx->changed();
                                });
                });
                return true;
            } else r = lm_add_item(ctx->cur.bytes, slot, static_cast<uint16_t>(v), 1);
            if (r != LmResult::Ok) { app.message(lm_result_text(r)); return false; }
            ctx->changed();
            return true;
        });
    }
    void reload() {
        all_ = lm_slots(ctx_->cur.bytes);
        counts_ = lm_item_counts(ctx_->cur.bytes);
        set_filter(filter_);
        version_ = ctx_->version;
    }
    Ctx ctx_;
    std::vector<LmSlot> all_, shown_;
    ItemBulkCounts counts_;
    ItemFilter filter_ = ItemFilter::All;
    int last_slot_ = 0;
    int focus_slot_ = -1;
    int version_ = -1;
};

}  // namespace

void push_lm_items(App& app, Ctx ctx) { app.push(std::make_unique<LmItemsScreen>(std::move(ctx))); }
void push_lm_dresspheres(App& app, Ctx ctx) { app.push(std::make_unique<DresspheresScreen>(std::move(ctx))); }

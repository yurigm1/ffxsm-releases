// SPDX-License-Identifier: MIT
// Mods screens: generic field-group pages (UI_LOGIC 2.1), the Equipment list (all 200 slots, Create), Items.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "ffxsm/blitz_teams.h"
#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffxsm/equipment.h"
#include "ffxsm/fields.h"
#include "ffx_ui_logic.hpp"
#include "ffx_screens.hpp"
#include "widgets.hpp"

using namespace ffxsm;

namespace {

// Blitzball team slot: the chosen player is already in another slot (any team) -> ask what to do. Returns false (the
// picker stays open) when the dialog was shown; its buttons close the picker themselves.
bool blitz_team_choice(App& app, const Ctx& ctx, const BlitzSlot& target, uint32_t player) {
    const auto hits = blitz_find_player(ctx->cur.bytes, player, target);
    if (hits.empty()) {
        blitz_assign(ctx->cur.bytes, target, player, BlitzAssign::KeepDuplicate, {});
        ctx->touched();
        return true;
    }
    const BlitzSlot other = hits[0];
    const std::string who = blitz_player_name(player), prev = blitz_player_name(blitz_player_at(ctx->cur.bytes, target));
    const bool same_team = other.team == target.team;
    std::string text = who + " is already in " + (same_team ? "this team" : blitz_team_name(other.team)) + " (Character " +
                       std::to_string(other.slot + 1) + ").";
    if (hits.size() > 1) text += " " + who + " is in " + std::to_string(hits.size()) + " other slots.";
    text += "\n\nSwap: " + blitz_slot_label(other) + " gets " + prev + ".";
    const bool can_unassign = blitz_can_unassign(ctx->cur.bytes, other);
    const bool active = static_cast<uint32_t>(other.slot) < blitz_team_size(ctx->cur.bytes, other.team);
    if (can_unassign)
        text += "\nUnassign: " + who + " leaves " + blitz_team_name(other.team) +
                (active ? " (the players after move up, the team gets one slot less)." : " (that unused slot becomes Empty).");
    else text += "\nUnassign is not possible: " + blitz_team_name(other.team) + " would have fewer than " + std::to_string(kBlitzMinTeam) + " players.";
    auto run = [ctx, target, player, other, &app](BlitzAssign how) {
        return [ctx, target, player, other, how, &app]() {
            if (!blitz_assign(ctx->cur.bytes, target, player, how, other)) { app.message("Could not change this slot."); return; }
            ctx->touched();
            app.pop();  // the picker
        };
    };
    std::vector<DialogButton> buttons{{"Swap", run(BlitzAssign::Swap)}};
    if (can_unassign) buttons.push_back({same_team ? "Unassign from the other slot" : "Unassign from the other team", run(BlitzAssign::Unassign)});
    buttons.push_back({"Keep duplicate", run(BlitzAssign::KeepDuplicate)});
    buttons.push_back({"Cancel", {}});
    app.dialog(text, std::move(buttons), true);
    return false;
}

// One field -> one control (UI_CONVENTIONS.md). The value is read from the working copy every frame.
void field_cell(App& app, const Ctx& ctx, const FieldDef* def) {
    uint32_t v = 0;
    get_field(*def, ctx->cur.bytes, v);
    if (def->kind == FieldKind::Toggle) {  // A flips it in place
        if (ui::toggle_row("f", def->label, v != 0)) {
            set_field(*def, ctx->cur.bytes, v ? 0 : 1);
            ctx->touched();
        }
        return;
    }
    if (def->kind == FieldKind::Choice) {  // A opens the picker
        if (!ui::row("f", def->label, field_text(*def, v))) return;
        std::vector<PickOption> opts;
        for (size_t i = 0; i < def->choice_count; ++i) opts.push_back({def->choices[i].name, def->choices[i].value});
        BlitzSlot team_slot;
        if (blitz_team_slot(*def, team_slot)) {
            push_picker(app, def->label, std::move(opts), v,
                        [ctx, team_slot, &app](uint32_t nv) { return blitz_team_choice(app, ctx, team_slot, nv); });
            return;
        }
        push_picker(app, def->label, std::move(opts), v,
                    [ctx, def](uint32_t nv) {
                        set_field(*def, ctx->cur.bytes, nv);
                        ctx->touched();
                        return true;
                    },
                    [ctx, def](uint32_t nv) { return uilogic::choice_note(ctx->cur.game, *def, nv, ctx->cur.bytes); });
        return;
    }
    if (def->kind == FieldKind::Float) {  // shown with up to 2 decimals; the numpad enters whole numbers
        if (!ui::row("f", def->label, field_text(*def, v))) return;
        double cur = 0;
        get_field_float(*def, ctx->cur.bytes, cur);
        const double hi = bits_float(def->max);
        App::NumberRequest rq;
        rq.title = def->label;
        rq.hint = field_text(*def, def->min) + " to " + field_text(*def, def->max) + ", whole numbers";
        rq.initial = static_cast<int64_t>(std::llround(cur));
        rq.digits = uilogic::number_digits(static_cast<uint32_t>(std::min(hi, 4294967295.0)));
        rq.done = [ctx, def](int64_t n) {
            set_field_float(*def, ctx->cur.bytes, static_cast<double>(n));
            ctx->touched();
        };
        app.ask_number(std::move(rq));
        return;
    }
    // number: A opens the numpad; the value is clamped to the field's range by set_field
    const bool seconds = def->unit == FieldUnit::Seconds;  // shown as h:mm:ss, entered in seconds
    if (!ui::row("f", def->label, seconds ? field_text(*def, v) : std::to_string(v))) return;
    App::NumberRequest rq;
    rq.title = seconds ? def->label + " in seconds" : def->label;
    rq.hint = std::to_string(def->min) + " to " + group_digits(def->max) + (seconds ? " seconds (" + field_text(*def, def->max) + ")" : "");
    rq.initial = v;
    rq.digits = uilogic::number_digits(def->max);
    rq.done = [ctx, def](int64_t n) {
        set_field(*def, ctx->cur.bytes, n);
        ctx->touched();
    };
    app.ask_number(std::move(rq));
}

// ---- Create an equipment piece in the first empty record (create_equipment, GitHub issue #1) ----
// Rows: Character, Type, Name, Appearance, Slots, then Create. A new character or type picks that group's first name
// and its default appearance; a new name its default appearance. After Create the slot page opens (abilities etc.).
class EquipmentCreateScreen : public Screen {
  public:
    EquipmentCreateScreen(Ctx ctx, int slot) : ctx_(std::move(ctx)), slot_(slot) { reset_name(); }
    std::string title() const override { return "New equipment (slot " + std::to_string(slot_) + ")"; }

    void draw(App& app) override {
        ui::header("New piece in empty slot " + std::to_string(slot_));
        if (ui::row("owner", "Character", equipment_character_name(spec_.owner))) {
            std::vector<PickOption> opts;
            for (uint8_t c = 0; c < 7; ++c) opts.push_back({equipment_character_name(c), c});
            push_picker(app, "Character", std::move(opts), spec_.owner, [this](uint32_t v) {
                spec_.owner = static_cast<uint8_t>(v);
                reset_name();
                return true;
            });
        }
        if (ui::row("type", "Type", spec_.type ? "Armor" : "Weapon")) {
            push_picker(app, "Type", {{"Weapon", 0}, {"Armor", 1}}, spec_.type, [this](uint32_t v) {
                spec_.type = static_cast<uint8_t>(v);
                reset_name();
                return true;
            });
        }
        if (ui::row("name", "Name", label_of(equipment_name_choices(spec_.owner, spec_.type), spec_.name))) {
            push_picker(app, "Name", options(equipment_name_choices(spec_.owner, spec_.type)), spec_.name, [this](uint32_t v) {
                spec_.name = static_cast<uint8_t>(v);
                spec_.appearance = default_equipment_appearance(spec_.owner, spec_.type, spec_.name);
                return true;
            });
        }
        if (ui::row("app", "Appearance", label_of(equipment_appearance_choices(spec_.owner, spec_.type), spec_.appearance))) {
            push_picker(app, "Appearance", options(equipment_appearance_choices(spec_.owner, spec_.type)), spec_.appearance, [this](uint32_t v) {
                spec_.appearance = static_cast<uint8_t>(v);
                return true;
            });
        }
        if (ui::row("slots", "Ability slots", std::to_string(spec_.slots) + ", all empty")) {
            push_picker(app, "Ability slots", {{"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}}, spec_.slots, [this](uint32_t v) {
                spec_.slots = static_cast<uint8_t>(v);
                return true;
            });
        }
        ui::header("Create");
        ui::text("Attack 16 and critical hit 3% as on the game's own pieces; abilities are set on the next page. Nobody wears the new piece.",
                 ui::col::kTextDim, ui::kFontSmall);
        if (ui::row("create", "Create " + label_of(equipment_name_choices(spec_.owner, spec_.type), spec_.name), "slot " + std::to_string(slot_))) {
            const CreateEquipmentResult r = create_equipment(ctx_->cur.bytes, slot_, spec_);
            if (r != CreateEquipmentResult::Ok) { app.message(create_equipment_error(r)); return; }
            ctx_->changed();
            app.pop();
            push_group(app, ctx_, "Equipment/Slot " + std::to_string(slot_));
        }
    }

  private:
    static std::vector<PickOption> options(const std::vector<EquipmentChoice>& cs) {
        std::vector<PickOption> out;
        for (const auto& c : cs) out.push_back({c.name, c.value});
        return out;
    }
    static std::string label_of(const std::vector<EquipmentChoice>& cs, uint8_t v) {
        for (const auto& c : cs)
            if (c.value == v) return c.name;
        return "-";
    }
    void reset_name() {
        const auto names = equipment_name_choices(spec_.owner, spec_.type);
        // first non-celestial name (the celestial weapon is unique and usually owned already)
        spec_.name = names.size() > 1 && spec_.type == 0 ? names[1].value : names.empty() ? 0 : names[0].value;
        spec_.appearance = default_equipment_appearance(spec_.owner, spec_.type, spec_.name);
    }
    Ctx ctx_;
    int slot_;
    NewEquipment spec_;
};

void push_equipment_create(App& app, Ctx ctx, int slot) { app.push(std::make_unique<EquipmentCreateScreen>(std::move(ctx), slot)); }

class GroupScreen : public Screen {
  public:
    GroupScreen(Ctx ctx, std::string path) : ctx_(std::move(ctx)), path_(std::move(path)) {
        plan_ = uilogic::plan_group(ctx_->cur.game, path_, ctx_->cur.bytes);
    }
    std::string title() const override { return plan_.title; }
    void on_resume(App&) override { uilogic::refresh_plan(plan_, ctx_->cur.game, ctx_->cur.bytes); }

    void draw(App& app) override {
        const auto& p = plan_;
        if (p.progression_warning) {
            ui::spacer(6);
            ui::text(uilogic::kProgressionWarning, ui::col::kWarning, ui::kFontSmall + 1);
            ui::spacer(6);
            if (ui::row("milestones", "Known story milestones", "unverified list")) {
                std::vector<SummaryRow> rows;
                for (const auto& m : uilogic::story_milestones()) rows.push_back({m.label, m.value});
                push_summary(app, "Story milestones (room / spawn / progress)", std::move(rows));
            }
        }
        links("##aeon", p.aeon_links, 3, app);
        if (p.equipment_list) {
            draw_equipment_slots(app);
            return;
        }
        draw_undo_create(app);
        links("##sub", p.subgroups, 3, app);
        actions(p.subgroup_actions, app);
        if (!p.numbers.empty()) {
            ui::header(p.numbers_header);
            ui::grid("##num", static_cast<int>(p.numbers.size()), 3, [&](int i) { field_cell(app, ctx_, p.numbers[i]); });
        }
        if (!p.options.empty()) {
            ui::header("Options");
            ui::grid("##opt", static_cast<int>(p.options.size()), 3, [&](int i) { field_cell(app, ctx_, p.options[i]); });
        }
        actions(p.actions, app);
    }

  private:
    // ---- Equipment (FFX): all 200 records; a piece opens its slot page, an empty one the Create screen ----
    void draw_equipment_slots(App& app) {
        if (slots_version_ != ctx_->version) {
            slots_.clear();
            EquipmentPiece piece, before;
            for (int i = 0; i < kEquipmentRecords; ++i)
                if (read_equipment(ctx_->cur.bytes, i, piece)) {
                    const bool is_new = piece.present && read_equipment(ctx_->base.bytes, i, before) && !before.present;
                    slots_.push_back({piece, is_new});
                }
            first_free_ = first_free_equipment_slot(ctx_->cur.bytes);
            slots_version_ = ctx_->version;
        }
        int used = 0;
        for (const auto& s : slots_) used += s.piece.present;
        ui::header(std::to_string(kEquipmentRecords) + " equipment slots: " + std::to_string(used) + " used, " +
                   std::to_string(kEquipmentRecords - used) + " empty. A on an empty slot creates a piece");
        ui::grid("##equip", static_cast<int>(slots_.size()), 2, [&](int i) {
            const auto& s = slots_[i];
            const auto& p = s.piece;
            if (p.present) {
                const char* who = equipment_character_name(p.owner);
                const std::string detail = std::string(who ? who : "?") + (p.type ? ", armor" : ", weapon") + (s.is_new ? " (new)" : "");
                if (ui::row("e", p.name, detail)) push_group(app, ctx_, "Equipment/Slot " + std::to_string(p.slot));
                return;
            }
            ui::RowOpts o;
            o.detail_color = p.slot == first_free_ ? ui::col::kValue : ui::col::kTextDim;
            if (ui::row("e", "Empty slot " + std::to_string(p.slot), p.slot == first_free_ ? "create" : "empty", o)) open_create(app, p.slot);
        });
    }
    void open_create(App& app, int slot) {
        if (first_free_ < 0) { app.message(create_equipment_error(CreateEquipmentResult::NoFreeSlot)); return; }
        Ctx ctx = ctx_;
        const int target = first_free_;
        if (slot == target) { push_equipment_create(app, ctx, target); return; }
        app.confirm("Slot " + std::to_string(slot) + " is empty, but the game keeps the pieces packed from slot 0: a new piece goes into slot " +
                        std::to_string(target) + ", the first empty one.",
                    "Create in slot " + std::to_string(target), [ctx, target, &app]() { push_equipment_create(app, ctx, target); });
    }
    // On the page of a piece created in this session (empty in the save as loaded): undo it.
    void draw_undo_create(App& app) {
        if (path_.compare(0, 15, "Equipment/Slot ") != 0) return;
        const int slot = std::atoi(path_.c_str() + 15);
        EquipmentPiece now, before;
        if (!read_equipment(ctx_->cur.bytes, slot, now) || !read_equipment(ctx_->base.bytes, slot, before) || !now.present || before.present) return;
        ui::header("New piece (not written yet)");
        if (!ui::row("undo_create", "Undo: make slot " + std::to_string(slot) + " empty again", "removes " + now.name)) return;
        Ctx ctx = ctx_;
        app.confirm("Remove the new " + now.name + " from slot " + std::to_string(slot) + "? The slot goes back to what the save had.", "Remove",
                    [ctx, slot, &app]() {
                        if (!revert_created_equipment(ctx->cur.bytes, ctx->base.bytes, slot)) {
                            app.message("Only the last new piece can be removed: remove the ones after it first.");
                            return;
                        }
                        ctx->changed();
                        app.pop();
                    });
    }
    struct SlotRow {
        EquipmentPiece piece;
        bool is_new = false;
    };
    std::vector<SlotRow> slots_;
    int slots_version_ = -1;
    int first_free_ = -1;

    void links(const char* id, const std::vector<uilogic::Link>& ls, int per_line, App& app) {
        ui::grid(id, static_cast<int>(ls.size()), per_line, [&](int i) {
            if (ui::row("l", ls[i].label, ls[i].detail)) push_group(app, ctx_, ls[i].path);
        });
    }
    void actions(const std::vector<uilogic::ActionRow>& as, App& app) {
        if (as.empty()) return;
        ui::header("Actions");
        for (size_t i = 0; i < as.size(); ++i) {
            ImGui::PushID(static_cast<int>(i) + 1000);
            if (ui::row("a", as[i].label, as[i].detail)) {
                const auto c = uilogic::action_confirm(plan_, as[i].action);
                const uilogic::Action a = as[i].action;
                Ctx ctx = ctx_;
                const uilogic::GroupPlan* plan = &plan_;  // the screen outlives the dialog: dialogs block the stack
                app.confirm(c.text, c.button, [ctx, plan, a]() {
                    uilogic::run_action(ctx->cur.game, *plan, a, ctx->cur.bytes);
                    ctx->changed();
                });
            }
            ImGui::PopID();
        }
    }
    Ctx ctx_;
    std::string path_;
    uilogic::GroupPlan plan_;
};

// ---- Items: an action area (filter, jump, find, bulk rows), then the slots, 2 per line, "<slot> - <name>   <qty>"
// ("Empty" for a free slot); A = choose the item (an empty slot gets it with quantity kItemQtyNewSlot), L/R = -1/+1,
// ZL/ZR = -10/+10. L/R belong to the item cells, so the screen does not page: Jump to slot / Find item are the long-list
// aids (UI_LOGIC 3.4). ----
class ItemsScreen : public Screen {
  public:
    explicit ItemsScreen(Ctx ctx) : ctx_(std::move(ctx)) { reload(); }
    std::string title() const override { return "Items"; }
    bool page_keys() const override { return false; }  // the item cells own L/R and ZL/ZR
    void hints(std::vector<Hint>& h) const override {
        h.push_back({BTN_L, ""});
        h.push_back({BTN_R, "+-1"});
        h.push_back({BTN_ZL, ""});
        h.push_back({BTN_ZR, "+-10"});
    }
    void on_resume(App&) override { reload(); }

    void draw(App& app) override {
        ui::header(std::string(game_name(ctx_->cur.game)) + " items: " + std::to_string(counts_.owned) + " owned of " +
                   std::to_string(all_.size()) + " slots, quantities 0-" + std::to_string(kItemMax));
        draw_actions(app);
        ui::header(std::string("Slots (") + item_filter_name(filter_) + ", " + std::to_string(shown_.size()) +
                   "): A changes the item, L/R +-1, ZL/ZR +-10");
        if (shown_.empty())
            ui::text(all_.empty() ? "No item slots in this save." : filter_ == ItemFilter::Empty ? "No empty slot." : "No items.",
                     ui::col::kTextDim);
        // a requested cursor move (jump, find) is applied once no dialog covers the screen
        int focus = -1;
        if (focus_slot_ >= 0 && !app.dialog_open()) {
            focus = item_list_index(shown_, focus_slot_);
            focus_slot_ = -1;
        }
        focus_index_ = -1;  // set again below while a slot cell has the cursor
        bool changed = false;
        ui::grid("##items", static_cast<int>(shown_.size()), 2, [&](int i) {
            const auto& it = shown_[i];
            ui::RowOpts o;
            if (it.empty) o.detail_color = ui::col::kDisabled;
            const bool act = ui::row("i", std::to_string(it.slot + 1) + " - " + it.name, it.empty ? "" : std::to_string(it.qty), o);
            if (ImGui::IsItemFocused()) {
                focus_index_ = i;
                last_slot_ = it.slot;
            }
            if (ImGui::IsItemFocused() && !it.empty) {
                int delta = 0;
                if (app.repeated(BTN_L)) delta = -1;
                else if (app.repeated(BTN_R)) delta = +1;
                else if (app.pressed(BTN_ZL)) delta = -10;
                else if (app.pressed(BTN_ZR)) delta = +10;
                if (delta && uilogic::adjust_item(ctx_->cur.game, ctx_->cur.bytes, it.slot, delta)) {
                    ctx_->touched();
                    changed = true;
                }
            }
            if (act) open_picker(app, it);
        }, focus, focus >= 0);
        if (changed) reload();
    }

  private:
    // Show | Jump to slot | Find item, then the three bulk rows (3 per line, so the slots start high on the screen)
    void draw_actions(App& app) {
        ui::grid_fixed("##itact", 6, 3, [&](int i) {
            switch (i) {
                case 0:
                    if (ui::row("filter", "Show", std::string(item_filter_name(filter_)))) {  // A cycles in place
                        set_filter(filter_ == ItemFilter::All ? ItemFilter::Owned : filter_ == ItemFilter::Owned ? ItemFilter::Empty : ItemFilter::All);
                    }
                    if (focus_filter_ && !app.dialog_open()) {
                        ui::focus_last_item();
                        focus_filter_ = false;
                    }
                    break;
                case 1:
                    if (ui::row("jump", "Jump to slot...", all_.empty() ? "" : "1-" + std::to_string(all_.back().slot + 1))) ask_jump(app);
                    break;
                case 2:
                    if (ui::row("find", "Find item...", std::to_string(item_types(ctx_->cur.game).size()) + " names")) open_find(app);
                    break;
                default: bulk_row(app, i == 3 ? uilogic::ItemBulk::SetAllMax : i == 4 ? uilogic::ItemBulk::AddMissing : uilogic::ItemBulk::ClearAll);
            }
        });
    }
    void bulk_row(App& app, uilogic::ItemBulk b) {
        const auto t = uilogic::item_bulk_text(b, counts_);
        ui::RowOpts o;
        if (!t.possible) o.detail_color = ui::col::kTextDim;
        if (!ui::row("bulk", t.label, t.detail, o)) return;
        if (!t.possible) { app.message(t.text); return; }
        app.confirm(t.text, t.button, [this, b]() {
            if (uilogic::run_item_bulk(ctx_->cur.game, b, ctx_->cur.bytes)) ctx_->touched();
            reload();
        });
    }
    void set_filter(ItemFilter f) {
        filter_ = f;
        shown_ = filter_item_slots(all_, filter_);
    }
    // Cursor to a file slot; a filter that hides it is switched to All.
    void focus_on(int slot) {
        if (item_list_index(shown_, slot) < 0) set_filter(ItemFilter::All);
        focus_slot_ = slot;
    }
    void ask_jump(App& app) {
        if (all_.empty()) return;
        const int last = all_.back().slot + 1;
        App::NumberRequest rq;
        rq.title = "Jump to slot";
        rq.hint = "1 to " + std::to_string(last);
        rq.initial = last_slot_ + 1;
        rq.digits = uilogic::number_digits(static_cast<uint32_t>(last));
        rq.done = [this, last](int64_t n) {
            const int want = static_cast<int>(n < 1 ? 1 : n > last ? last : n) - 1;
            int slot = all_.front().slot;  // the listed slot at or before the number typed
            for (const auto& s : all_)
                if (s.slot <= want) slot = s.slot;
            focus_on(slot);
        };
        app.ask_number(std::move(rq));
    }
    // Every item name; an owned one moves the cursor to its slot, a missing one offers the first empty slot.
    void open_find(App& app) {
        std::vector<PickOption> opts;
        for (const auto& t : item_types(ctx_->cur.game)) {
            std::string detail = "not owned";
            for (const auto& s : all_)
                if (!s.empty && s.id == t.id) detail = "slot " + std::to_string(s.slot + 1) + ", " + std::to_string(s.qty);
            opts.push_back({t.name, t.id, detail});
        }
        push_picker(app, "Find item", std::move(opts), 0xFFFFFFFFu, [this, &app](uint32_t id) {
            const int slot = find_item_slot(ctx_->cur.game, ctx_->cur.bytes, static_cast<uint16_t>(id));
            if (slot >= 0) { focus_on(slot); return true; }
            std::string name;
            for (const auto& t : item_types(ctx_->cur.game))
                if (t.id == id) name = t.name;
            const int free_slot = first_empty_item_slot(ctx_->cur.game, ctx_->cur.bytes);
            if (free_slot < 0) {
                app.message(name + " is not in your items and the list has no empty slot: clear a slot first.");
                return false;
            }
            app.confirm(name + " is not in your items. Add it to slot " + std::to_string(free_slot + 1) + ", the first empty slot, with quantity " +
                            std::to_string(kItemQtyNewSlot) + "?",
                        "Add to slot " + std::to_string(free_slot + 1), [this, id, free_slot]() {
                            if (set_item_type(ctx_->cur.game, ctx_->cur.bytes, free_slot, static_cast<uint16_t>(id)) != ItemTypeResult::Ok) return;
                            ctx_->touched();
                            reload();
                            focus_on(free_slot);
                        });
            return true;
        });
    }
    void reload() {
        all_ = list_item_slots(ctx_->cur.game, ctx_->cur.bytes);
        counts_ = item_bulk_counts(ctx_->cur.game, ctx_->cur.bytes);
        const int before = focus_index_;
        set_filter(filter_);
        // a filtered list can get shorter (an empty slot was filled under "Empty only"): keep the cursor in the list
        if (filter_ != ItemFilter::All && before >= static_cast<int>(shown_.size()) && focus_slot_ < 0) {
            if (shown_.empty()) focus_filter_ = true;
            else focus_slot_ = shown_.back().slot;
        }
    }
    void open_picker(App& app, const ItemSlot& it) {
        std::vector<PickOption> opts;
        for (const auto& t : item_types(ctx_->cur.game)) opts.push_back({t.name, t.id});
        Ctx ctx = ctx_;
        const int slot = it.slot;
        const bool was_empty = it.empty;
        const std::string title = (was_empty ? "Item for empty slot " : "Item for slot ") + std::to_string(slot + 1);
        push_picker(app, title, std::move(opts), was_empty ? 0xFFFFFFFFu : it.id, [ctx, slot, &app](uint32_t id) {
            ItemTypeResult r = set_item_type(ctx->cur.game, ctx->cur.bytes, slot, static_cast<uint16_t>(id));
            if (r == ItemTypeResult::Duplicate) {
                int other = 0;
                for (const auto& cur : list_items(ctx->cur.game, ctx->cur.bytes))
                    if (cur.id == id) other = cur.slot + 1;
                app.message("That item is already in slot " + std::to_string(other) +
                            ". Change its quantity there instead (two slots never hold the same item).");
                return false;
            }
            if (r != ItemTypeResult::Ok) { app.message("Cannot change this slot."); return false; }
            ctx->touched();
            return true;
        });
    }
    Ctx ctx_;
    std::vector<ItemSlot> all_, shown_;  // every slot / the slots the filter lets through
    ItemBulkCounts counts_;
    ItemFilter filter_ = ItemFilter::All;
    int focus_index_ = -1;   // index in shown_ of the slot cell with the cursor (last drawn frame), -1 = not on a slot
    int last_slot_ = 0;      // file slot of the cell that had the cursor last (Jump to slot starts there)
    int focus_slot_ = -1;    // file slot to give the cursor to (jump, find), -1 = none
    bool focus_filter_ = false;  // give the cursor to the Show row (the filtered list became empty)
};

}  // namespace

void push_group(App& app, Ctx ctx, const std::string& path) { app.push(std::make_unique<GroupScreen>(std::move(ctx), path)); }
void push_items(App& app, Ctx ctx) { app.push(std::make_unique<ItemsScreen>(std::move(ctx))); }

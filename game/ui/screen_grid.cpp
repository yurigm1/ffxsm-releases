// SPDX-License-Identifier: MIT
// Sphere Grid screens (FFX only, UI_LOGIC 1.5): menu, presets, activate/clear, randomizer, positions, node pages, node.
// Every screen reads the grid from the working copy when drawn, so nothing goes stale after an edit.
#include <cstdio>
#include <type_traits>

#include "ffxsm/grid.h"
#include "ffx_ui_logic.hpp"
#include "ffx_screens.hpp"
#include "widgets.hpp"

using namespace ffxsm;

namespace {

constexpr int kPerPage = 32;
const char* const kTail = "\n\nIt stays pending until you write the save.";

// Reads the grid, lets `edit` change a copy, writes it back (with the record sync) and reports what changed.
// `edit` may return bool (false = refused: it showed its own message) or nothing.
template <class Edit>
void apply_tool(App& app, const Ctx& ctx, const std::string& what, Edit edit) {
    Grid before, after;
    if (!read_grid(ctx->cur.bytes, before)) { app.message("This save has no readable Sphere Grid."); return; }
    after = before;
    if constexpr (std::is_void_v<decltype(edit(after))>) edit(after);
    else if (!edit(after)) return;
    if (!grid_valid(after) || !write_grid(ctx->cur.bytes, after)) { app.message("The grid change was refused (nothing changed)."); return; }
    ctx->changed();
    app.message(what + "\n\n" + grid_diff_summary(diff_grids(before, after)) + "\n\nIt stays pending until you write the save.");
}

void confirm(App& app, const std::string& q, const std::string& button, std::function<void()> go) { app.confirm(q + kTail, button, std::move(go)); }

std::string seed_text(uint64_t s) {
    char b[24];
    std::snprintf(b, sizeof(b), "%llu", (unsigned long long)s);
    return b;
}

std::string active_text(const Node& n) {
    static const char letters[] = "TYAKWLR";
    std::string s;
    for (int c = 0; c < kGridCharacters; ++c) s += n.is_active(c) ? letters[c] : '.';
    return s;
}

// ---- randomizer ----
class RandomizerScreen : public Screen {
  public:
    explicit RandomizerScreen(Ctx c) : ctx_(std::move(c)) {}
    std::string title() const override { return "Randomizer"; }
    void draw(App& app) override {
        ui::header("Randomizer (the same seed always gives the same grid)");
        if (ui::row("seed", "Seed", seed_text(seed_))) {
            App::NumberRequest rq;
            rq.title = "Seed";
            rq.hint = "any number";
            rq.initial = static_cast<int64_t>(seed_);
            rq.digits = 9;
            rq.done = [this](int64_t v) { seed_ = v < 0 ? 0 : static_cast<uint64_t>(v); };
            app.ask_number(std::move(rq));
        }
        struct Opt { const char* label; bool* v; };
        Opt opts[] = {{"Shuffle stat nodes", &opt_.stats}, {"Shuffle ability nodes", &opt_.abilities}, {"Shuffle empty nodes", &opt_.empty},
                      {"Shuffle lock levels", &opt_.keys}, {"Keep node counts", &opt_.keep_counts}, {"Keep locks in place", &opt_.keep_lock_positions},
                      {"Mix categories", &opt_.mix_categories}, {"Re-roll stat values (+1..+4)", &opt_.values}, {"Keep activated nodes", &opt_.keep_active}};
        ui::header("Options");
        ui::grid("##ropt", 9, 2, [&](int i) {
            if (ui::toggle_row("t", opts[i].label, *opts[i].v)) *opts[i].v = !*opts[i].v;
        });
        ui::header("Run");
        if (ui::row("run", "Randomize the Sphere Grid", "uses the seed above")) {
            const uint64_t seed = seed_;
            const RandomizeOptions opt = opt_;
            Ctx ctx = ctx_;
            confirm(app, "Randomize the Sphere Grid with seed " + seed_text(seed) +
                             "?\n\nAfter changing node types, activations of nodes that became locks or empty nodes are cleared.",
                    "Randomize", [&app, ctx, seed, opt]() {
                        apply_tool(app, ctx, "Randomized with seed " + seed_text(seed) + ".", [seed, opt](Grid& g) { grid_randomize(g, seed, opt); });
                    });
        }
    }

  private:
    Ctx ctx_;
    RandomizeOptions opt_;
    uint64_t seed_ = 1;
};

// ---- one node ----
class NodeScreen : public Screen {
  public:
    NodeScreen(Ctx c, int index) : ctx_(std::move(c)), index_(index) {}
    std::string title() const override { return "Node " + std::to_string(index_ + 1); }
    void draw(App& app) override {
        Grid g;
        if (!read_grid(ctx_->cur.bytes, g)) return;
        const Node& n = g.nodes[index_];
        ui::header("Node " + std::to_string(index_ + 1));
        if (ui::row("type", "Type", node_type_name(n.type))) {
            std::vector<PickOption> opts;
            for (const auto& t : node_types()) opts.push_back({t.name, t.id});
            Ctx ctx = ctx_;
            const int index = index_;
            push_picker(app, "Node " + std::to_string(index + 1) + " type", std::move(opts), n.type, [&app, ctx, index](uint32_t id) {
                Grid x;
                read_grid(ctx->cur.bytes, x);
                if (!set_node_type(x, index, static_cast<uint8_t>(id)) || !write_grid(ctx->cur.bytes, x)) { app.message("Cannot change this node."); return false; }
                ctx->changed();
                return true;
            });
        }
        ui::header(node_activatable(n.type) ? "Activated by (A flips it)" : "Activated by (only stat and ability nodes can be activated)");
        ui::grid("##who", kGridCharacters, 3, [&](int c) {
            if (!ui::toggle_row("c", grid_character_name(c), n.is_active(c))) return;
            Grid x;
            read_grid(ctx_->cur.bytes, x);
            if (!set_node_active(x, index_, c, !n.is_active(c)) || !write_grid(ctx_->cur.bytes, x)) {
                app.message("This node cannot be activated (it is a lock or an empty node).");
                return;
            }
            ctx_->changed();
        });
    }

  private:
    Ctx ctx_;
    int index_;
};

class NodesPageScreen : public Screen {
  public:
    NodesPageScreen(Ctx c, int page) : ctx_(std::move(c)), page_(page) {
        Grid g;
        if (read_grid(ctx_->cur.bytes, g)) count_ = g.node_count;
    }
    std::string title() const override {
        const int first = page_ * kPerPage, last = std::min(first + kPerPage, count_);
        return "Nodes " + std::to_string(first + 1) + "-" + std::to_string(last);
    }
    void draw(App& app) override {
        Grid g;
        if (!read_grid(ctx_->cur.bytes, g)) return;
        ui::header("Nodes (A opens a node; T Y A K W L R = who activated it)");
        const int first = page_ * kPerPage, last = std::min<int>(first + kPerPage, g.node_count);
        ui::grid("##nodes", last - first, 2, [&](int k) {
            const int i = first + k;
            if (ui::row("n", std::to_string(i + 1) + " " + node_type_name(g.nodes[i].type), active_text(g.nodes[i])))
                app.push(std::make_unique<NodeScreen>(ctx_, i));
        });
    }

  private:
    Ctx ctx_;
    int page_;
    int count_ = kStandardGridNodes;
};

class PositionsScreen : public Screen {
  public:
    explicit PositionsScreen(Ctx c) : ctx_(std::move(c)) {}
    std::string title() const override { return "Positions"; }
    void draw(App& app) override {
        Grid g;
        if (!read_grid(ctx_->cur.bytes, g)) return;
        ui::header("Where each character stands (node number 1-" + std::to_string(g.node_count) + ")");
        ui::grid("##pos", kGridCharacters, 3, [&](int c) {
            if (!ui::row("p", grid_character_name(c), std::to_string(g.positions[c] + 1))) return;
            App::NumberRequest rq;
            rq.title = grid_character_name(c);
            rq.hint = "1 to " + std::to_string(g.node_count);
            rq.initial = g.positions[c] + 1;
            rq.digits = 4;
            Ctx ctx = ctx_;
            rq.done = [ctx, c](int64_t v) {
                Grid x;
                read_grid(ctx->cur.bytes, x);
                const int64_t node = v < 1 ? 1 : v > x.node_count ? x.node_count : v;
                if (set_position(x, c, static_cast<int>(node) - 1) && write_grid(ctx->cur.bytes, x)) ctx->changed();
            };
            app.ask_number(std::move(rq));
        });
    }

  private:
    Ctx ctx_;
};

// ---- presets ----
class PresetScreen : public Screen {
  public:
    PresetScreen(Ctx c, GridPreset p, std::shared_ptr<bool> keep) : ctx_(std::move(c)), preset_(p), keep_(std::move(keep)) {
        Grid g;
        StatBlock base{};
        ok_ = read_grid(ctx_->cur.bytes, g) && weakest_base_stats(ctx_->cur.bytes, base);
        if (ok_) plan_ = plan_preset(g, preset_, base);
        fill_ = !plan_.fits && plan_.stat_nodes_available + plan_.fillable_nodes >= plan_.stat_nodes_needed;
    }
    std::string title() const override { return preset_name(preset_); }
    void draw(App& app) override {
        if (!ok_) { ui::text("This save has no readable Sphere Grid."); return; }
        ui::header(preset_name(preset_));
        ui::text(preset_description(preset_), ui::col::kTextDim, ui::kFontSmall + 1);
        ui::header("What it needs (best nodes per stat, weakest character as the base)");
        std::string need;
        for (int st = 0; st < kStatCount; ++st)
            need += std::string(stat_name(static_cast<Stat>(st))) + " " + std::to_string(plan_.nodes_needed[st]) + (st + 1 < kStatCount ? ", " : "");
        ui::text(need, ui::col::kText, ui::kFontSmall + 1);
        ui::text("Stat nodes in this save: " + std::to_string(plan_.stat_nodes_available) + ", needed: " + std::to_string(plan_.stat_nodes_needed) +
                     (plan_.fits ? " (fits)" : ", empty or lock nodes that could be filled first: " + std::to_string(plan_.fillable_nodes)),
                 ui::col::kText, ui::kFontSmall + 1);
        ui::header("Options");
        if (ui::toggle_row("keep", "Keep activated nodes", *keep_)) *keep_ = !*keep_;
        if (ui::toggle_row("fill", "Fill empty and lock nodes first (as needed)", fill_)) fill_ = !fill_;
        if (ui::toggle_row("act", "Then activate all stat nodes for everyone", act_)) act_ = !act_;
        ui::header("Run");
        if (ui::row("apply", "Apply this preset", "")) {
            Ctx ctx = ctx_;
            const GridPreset preset = preset_;
            const bool keep = *keep_, fill = fill_, act = act_;
            confirm(app, std::string("Rewrite the stat nodes of the grid with \"") + preset_name(preset) + "\"?\n\nAbility nodes stay as they are." +
                             (fill ? " Empty and lock nodes become stat nodes first." : "") +
                             (act ? " Every stat node is activated for all characters afterwards." : ""),
                    "Apply", [&app, ctx, preset, keep, fill, act]() {
                        apply_tool(app, ctx, std::string("Preset: ") + preset_name(preset), [&](Grid& g) {
                            StatBlock base{};
                            weakest_base_stats(ctx->cur.bytes, base);
                            if (fill) grid_fill_empty(g, true);
                            if (!grid_apply_preset(g, preset, base, keep)) {
                                app.message("The preset does not fit this grid: not enough stat nodes. Turn on \"Fill empty and lock nodes first\". Nothing changed.");
                                return false;
                            }
                            if (act) grid_activate(g, -1, ActivationFilter{false, true, 0x3FF});
                            return true;
                        });
                    });
        }
    }

  private:
    Ctx ctx_;
    GridPreset preset_;
    std::shared_ptr<bool> keep_;
    bool ok_ = false, fill_ = false, act_ = false;
    PresetPlan plan_;
};

// ---- activate / clear with filters ----
ActivationFilter filter_of(int f) {
    ActivationFilter a;
    if (f == 0) return a;
    if (f == 1) { a.abilities = false; return a; }
    if (f == 2) { a.stats = false; a.stat_mask = 0; return a; }
    a.abilities = false;
    a.stat_mask = static_cast<uint16_t>(1u << (f - 3));
    return a;
}
std::string filter_name(int f) {
    if (f == 0) return "All nodes";
    if (f == 1) return "All stat nodes";
    if (f == 2) return "All ability nodes";
    return std::string("Only ") + stat_name(static_cast<Stat>(f - 3)) + " nodes";
}

class ActivationScreen : public Screen {
  public:
    explicit ActivationScreen(Ctx c) : ctx_(std::move(c)) {}
    std::string title() const override { return "Activate / clear nodes"; }
    void draw(App& app) override {
        ui::header("Pick who and which nodes, then activate or clear them");
        if (ui::row("who", "Character", character_ < 0 ? "Everyone" : grid_character_name(character_))) {
            std::vector<PickOption> opts = {{"Everyone", 0}};
            for (int c = 0; c < kGridCharacters; ++c) opts.push_back({grid_character_name(c), static_cast<uint32_t>(c + 1)});
            push_picker(app, "Character", std::move(opts), static_cast<uint32_t>(character_ + 1), [this](uint32_t v) {
                character_ = static_cast<int>(v) - 1;
                return true;
            });
        }
        if (ui::row("which", "Nodes", filter_name(filter_))) {
            std::vector<PickOption> opts;
            for (int f = 0; f < 3 + kStatCount; ++f) opts.push_back({filter_name(f), static_cast<uint32_t>(f)});
            push_picker(app, "Which nodes", std::move(opts), static_cast<uint32_t>(filter_), [this](uint32_t v) {
                filter_ = static_cast<int>(v);
                return true;
            });
        }
        ui::header("Run (stats follow the grid)");
        const std::string what = filter_name(filter_) + " for " + (character_ < 0 ? std::string("everyone") : std::string(grid_character_name(character_)));
        const int c = character_;
        const ActivationFilter f = filter_of(filter_);
        Ctx ctx = ctx_;
        if (ui::row("act", "Activate", ""))
            confirm(app, "Activate: " + what + "?", "Activate", [&app, ctx, what, c, f]() {
                apply_tool(app, ctx, "Activated: " + what, [c, f](Grid& g) { grid_activate(g, c, f); });
            });
        if (ui::row("clr", "Clear", ""))
            confirm(app, "Clear: " + what + "? Stats lose those grid bonuses.", "Clear", [&app, ctx, what, c, f]() {
                apply_tool(app, ctx, "Cleared: " + what, [c, f](Grid& g) { grid_clear(g, c, f); });
            });
    }

  private:
    Ctx ctx_;
    int character_ = -1;  // -1 = everyone
    int filter_ = 0;
};

// ---- menu ----
class GridMenuScreen : public Screen {
  public:
    explicit GridMenuScreen(Ctx c) : ctx_(std::move(c)), keep_(std::make_shared<bool>(true)) {
        Grid g;
        if (read_grid(ctx_->cur.bytes, g)) count_ = g.node_count;
    }
    std::string title() const override { return "Sphere Grid"; }
    void draw(App& app) override {
        ui::header("Settings");
        if (ui::toggle_row("keep", "Keep activated nodes when a node changes type", *keep_)) *keep_ = !*keep_;
        ui::header("Pre-defined grids (stat maxing guide)");
        ui::grid("##presets", kGridPresetCount, 1, [&](int p) {
            if (ui::row("p", preset_name(static_cast<GridPreset>(p)), "")) app.push(std::make_unique<PresetScreen>(ctx_, static_cast<GridPreset>(p), keep_));
        });
        ui::header("Tools");
        Ctx ctx = ctx_;
        auto keep = keep_;
        struct Tool { const char* label; const char* detail; std::function<void()> go; };
        Tool tools[] = {
            {"Max stats", "with Luck", [&app, ctx, keep]() {
                 confirm(app, "Turn every stat node into its best (+4, HP +300, MP +40), Luck nodes included?", "Max stats", [&app, ctx, keep]() {
                     apply_tool(app, ctx, "All stat nodes maxed (with Luck).", [keep](Grid& g) { grid_max_stats(g, true, *keep); });
                 });
             }},
            {"Max stats", "without Luck", [&app, ctx, keep]() {
                 confirm(app, "Turn every stat node into its best, and the Luck nodes into other +4 stats?", "Max stats", [&app, ctx, keep]() {
                     apply_tool(app, ctx, "All stat nodes maxed (Luck nodes became other stats).", [keep](Grid& g) { grid_max_stats(g, false, *keep); });
                 });
             }},
            {"Fill empty nodes", "with stat nodes", [&app, ctx]() {
                 std::vector<PickOption> opts;
                 for (const auto& t : node_types())
                     if (t.category == NodeCategory::Stat) opts.push_back({t.name, t.id});
                 // the picker closes, then the result message is shown (no confirm: picking is the confirmation)
                 push_picker(app, "Fill empty and lock nodes with", std::move(opts), 0x23, [&app, ctx](uint32_t id) {
                     apply_tool(app, ctx, "Empty and lock nodes filled with " + node_type_name(static_cast<uint8_t>(id)) + ".",
                                [id](Grid& g) { grid_fill_empty(g, true, static_cast<uint8_t>(id)); });
                     return true;
                 });
             }},
            {"Unlock all locks", "empty nodes", [&app, ctx]() {
                 confirm(app, "Turn every lock node into an empty node (what a Key Sphere does)?", "Unlock",
                         [&app, ctx]() { apply_tool(app, ctx, "All locks removed.", [](Grid& g) { grid_unlock_all(g); }); });
             }},
            {"Restore standard grid", "fresh layout", [&app, ctx, keep]() {
                 confirm(app, "Put every node back to its type in a fresh Standard Sphere Grid (undoes max stats, fills, unlocks, the randomizer and node edits)? Positions stay.", "Restore",
                         [&app, ctx, keep]() {
                             apply_tool(app, ctx, "Standard Sphere Grid restored.", [&app, keep](Grid& g) {
                                 if (grid_restore_standard(g, *keep)) return true;
                                 app.message("This grid is not the 860-node Standard grid, so there is no standard layout to restore. Nothing changed.");
                                 return false;
                             });
                         });
             }},
            {"Activate / clear nodes", "by character and kind", [&app, ctx]() { app.push(std::make_unique<ActivationScreen>(ctx)); }},
            {"Randomizer", "seeded", [&app, ctx]() { app.push(std::make_unique<RandomizerScreen>(ctx)); }},
        };
        ui::grid("##tools", 7, 2, [&](int i) {
            if (ui::row("t", tools[i].label, tools[i].detail)) tools[i].go();
        });
        ui::header("Edit by hand");
        if (ui::row("pos", "Positions", "where each character stands")) app.push(std::make_unique<PositionsScreen>(ctx_));
        const int pages = (count_ + kPerPage - 1) / kPerPage;
        ui::grid("##pages", pages, 3, [&](int p) {
            const std::string label = "Nodes " + std::to_string(p * kPerPage + 1) + "-" + std::to_string(std::min((p + 1) * kPerPage, count_));
            if (ui::row("pg", label, std::to_string(p + 1))) app.push(std::make_unique<NodesPageScreen>(ctx_, p));
        });
    }

  private:
    Ctx ctx_;
    std::shared_ptr<bool> keep_;
    int count_ = kStandardGridNodes;
};

}  // namespace

void push_grid_menu(App& app, Ctx ctx) {
    Grid g;
    if (!read_grid(ctx->cur.bytes, g)) { app.message("This save has no readable Sphere Grid."); return; }
    app.push(std::make_unique<GridMenuScreen>(std::move(ctx)));
}

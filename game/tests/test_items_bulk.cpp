// SPDX-License-Identifier: MIT
// Items screen long-list aids and bulk actions, aggregated item rows (changes.h).
// Usage: test_items_bulk FIXTURE_DIR
#include <algorithm>
#include <set>

#include "ffxsm/changes.h"
#include "ffxsm/edit.h"
#include "ffsm/history.h"
#include "ffx_test_util.h"

using namespace ffsm;
using namespace ffxsm;

static bool has_duplicates(GameKind g, const std::vector<uint8_t>& d) {
    std::set<uint16_t> ids;
    for (const auto& s : list_items(g, d))
        if (!ids.insert(s.id).second) return true;
    return false;
}

static void history_round_trip(const std::vector<Change>& ch) {
    HistoryRecord hr, back;
    for (const auto& c : ch) hr.changes.push_back(format_change(c));
    CHECK(parse_history(format_history(hr), back) && back.changes == hr.changes);
}

static void test_gil(GameKind g, const std::vector<uint8_t>& orig) {
    auto d = orig;
    const uint32_t mx = gil_max(g);
    CHECK(get_gil(g, d) == static_cast<uint32_t>(d[layout_for(g).gil] | (d[layout_for(g).gil + 1] << 8) |
                                                 (d[layout_for(g).gil + 2] << 16) | (d[layout_for(g).gil + 3] << 24)));
    CHECK(set_gil(g, d, mx) && get_gil(g, d) == mx && !set_gil(g, d, mx + 1) && set_gil(g, d, 0) && get_gil(g, d) == 0);
    CHECK(get_gil(g, std::vector<uint8_t>(10)) == 0);
}

static void test_filter_find(GameKind g, const std::vector<uint8_t>& d) {
    const auto all = list_item_slots(g, d);
    const auto owned = filter_item_slots(all, ItemFilter::Owned), empty = filter_item_slots(all, ItemFilter::Empty);
    CHECK(filter_item_slots(all, ItemFilter::All).size() == all.size());
    CHECK(owned.size() + empty.size() == all.size());
    CHECK(owned.size() == list_items(g, d).size() && !owned.empty() && !empty.empty());
    for (const auto& s : owned) CHECK(!s.empty);
    for (const auto& s : empty) CHECK(s.empty);
    CHECK(std::string(item_filter_name(ItemFilter::Owned)) == "Owned only");
    CHECK(item_list_index(owned, owned.back().slot) == static_cast<int>(owned.size()) - 1);
    CHECK(item_list_index(owned, empty[0].slot) == -1);
    CHECK(item_list_index(all, empty[0].slot) == empty[0].slot);  // All lists slot n at index n

    CHECK(find_item_slot(g, d, owned.back().id) == owned.back().slot);
    uint16_t missing = 0;
    for (const auto& t : item_types(g))
        if (find_item_slot(g, d, t.id) < 0) { missing = t.id; break; }
    CHECK(missing != 0);
    CHECK(first_empty_item_slot(g, d) == empty[0].slot);
    // an empty slot of a real save is id 0x00FF, quantity 0: clear_item_slot writes the same
    const Layout& l = layout_for(g);
    const int es = empty[0].slot;
    CHECK(d[l.item_ids + es * 2] == 0xFF && d[l.item_ids + es * 2 + 1] == 0x00 && d[l.item_counts + es] == 0);
    auto e = d;
    CHECK(clear_item_slot(g, e, owned[0].slot));
    CHECK(e[l.item_ids + owned[0].slot * 2] == 0xFF && e[l.item_ids + owned[0].slot * 2 + 1] == 0 && e[l.item_counts + owned[0].slot] == 0);
    CHECK(list_item_slots(g, e)[static_cast<size_t>(owned[0].slot)].empty);
    CHECK(!clear_item_slot(g, e, -1) && !clear_item_slot(g, e, 100000));
}

static void test_bulk(GameKind g, const std::vector<uint8_t>& orig) {
    const ItemBulkCounts c0 = item_bulk_counts(g, orig);
    CHECK(c0.owned == list_items(g, orig).size());
    CHECK(c0.owned + c0.empty == list_item_slots(g, orig).size());
    CHECK(c0.addable == std::min(c0.missing, c0.empty) && c0.missing > 0 && c0.below_max > 0);

    // Set all owned to 99
    {
        auto d = orig;
        CHECK(set_all_items_qty(g, d, kItemMax + 1) == 0 && d == orig);
        CHECK(set_all_items_qty(g, d, kItemMax) == c0.below_max);
        for (const auto& s : list_items(g, d)) CHECK(s.qty == kItemMax);
        auto again = d;
        CHECK(set_all_items_qty(g, again, kItemMax) == 0 && again == d);
        CHECK(item_bulk_counts(g, d).below_max == 0);
        auto ch = describe_changes(g, orig, d);
        if (c0.below_max > kItemRowsPerKind) {  // one aggregated row instead of one per slot
            CHECK(ch.size() == 1);
            CHECK(ch[0].label == "Item quantities (x" + std::to_string(c0.below_max) + ")" && ch[0].after == "99");
            CHECK(change_count(ch[0]) == c0.below_max);
        } else {  // few owned items (the FFX-2 fixture has 3): one row each
            CHECK(ch.size() == c0.below_max && ch[0].label.compare(0, 6, "Item (") == 0 && ch[0].after == "99");
        }
        history_round_trip(ch);
    }

    // Add every item x99: missing types into the first empty slots, in item_types order, no duplicates
    {
        auto d = orig;
        CHECK(add_missing_items(g, d, 0) == 0 && add_missing_items(g, d, kItemMax + 1) == 0 && d == orig);
        CHECK(add_missing_items(g, d, kItemMax) == c0.addable);
        CHECK(!has_duplicates(g, d));
        const ItemBulkCounts c1 = item_bulk_counts(g, d);
        CHECK(c1.owned == c0.owned + c0.addable && c1.missing == c0.missing - c0.addable);
        CHECK(c1.addable == 0);
        const auto before = list_item_slots(g, orig), after = list_item_slots(g, d);
        size_t filled = 0;
        int last_type = -1;
        for (size_t i = 0; i < before.size(); ++i) {
            if (!before[i].empty) { CHECK(after[i].id == before[i].id && after[i].qty == before[i].qty); continue; }  // owned untouched
            if (after[i].empty) continue;
            ++filled;
            CHECK(after[i].qty == kItemMax);
            int type_index = -1;  // the filled slots follow the item table order
            for (size_t t = 0; t < item_types(g).size(); ++t)
                if (item_types(g)[t].id == after[i].id) type_index = static_cast<int>(t);
            CHECK(type_index > last_type);
            last_type = type_index;
        }
        CHECK(filled == c0.addable);
        auto again = d;
        CHECK(add_missing_items(g, again, kItemMax) == 0 && again == d);
        auto ch = describe_changes(g, orig, d);
        CHECK(ch.size() == 1 && format_change(ch[0]) == "Items added (x" + std::to_string(c0.addable) + "): Empty > x99");
        history_round_trip(ch);

        // then Clear all items: every slot empty, one row
        const size_t owned = c1.owned;
        CHECK(clear_all_items(g, d) == owned);
        CHECK(list_items(g, d).empty() && item_bulk_counts(g, d).owned == 0);
        CHECK(clear_all_items(g, d) == 0);
        ch = describe_changes(g, orig, d);
        if (c0.owned > kItemRowsPerKind)
            CHECK(ch.size() == 1 && ch[0].label == "Items removed (x" + std::to_string(c0.owned) + ")" && ch[0].after == "Empty");
        else
            CHECK(ch.size() == c0.owned && ch[0].after == "Empty");
        // after a clear, every item fits again: the list holds one slot per item type
        CHECK(add_missing_items(g, d, kItemMax) == item_capacity(g));
        CHECK(item_bulk_counts(g, d).missing == item_types(g).size() - item_capacity(g) && !has_duplicates(g, d));
    }

    // a few slots changed by hand keep one row each
    {
        auto base = orig;  // at least kItemRowsPerKind + 1 owned items, quantities not all equal
        if (list_items(g, base).size() <= kItemRowsPerKind) add_missing_items(g, base, 5);
        auto d = base;
        const auto items = list_items(g, d);
        CHECK(items.size() > kItemRowsPerKind);
        for (size_t i = 0; i < kItemRowsPerKind; ++i) set_item_qty(g, d, items[i].slot, items[i].qty == 1 ? 2 : 1);
        auto ch = describe_changes(g, base, d);
        CHECK(ch.size() == kItemRowsPerKind && ch[0].label == "Item (" + items[0].name + ")");
        set_item_qty(g, d, items[kItemRowsPerKind].slot, items[kItemRowsPerKind].qty == 1 ? 2 : 1);
        ch = describe_changes(g, base, d);
        CHECK(ch.size() == 1 && change_count(ch[0]) == kItemRowsPerKind + 1);
        // mixed: a quantity, an emptied slot and Gil stay separate, Gil first
        auto e = base;
        set_gil(g, e, 1234);
        set_item_qty(g, e, items[1].slot, 50);
        clear_item_slot(g, e, items[2].slot);
        ch = describe_changes(g, base, e);
        CHECK(ch.size() == 3 && ch[0].label == "Gil" && ch[2].after == "Empty");
    }
}

static void test_change_count() {
    CHECK(change_count({"Gil", "1", "2"}) == 1);
    CHECK(change_count({"Item (Potion)", "1", "2"}) == 1);
    CHECK(change_count({"Items added (x37)", "Empty", "x99"}) == 37);
    CHECK(change_count({"Sphere Grid node type (x5, 3 more kinds)", "various", "various"}) == 5);
    CHECK(change_count({"Odd (x)", "", ""}) == 1);
}

int main(int argc, char** argv) {
    (void)get;  // test_util.h helper, not needed here
    test_change_count();
    if (argc < 2) {
        std::printf("note: no fixture dir given, real-save tests skipped\n");
    } else {
        const std::string dir = argv[1];
        struct G { const char* file; GameKind g; } games[] = {{"ffx_001", GameKind::FFX}, {"ffx2_main_001", GameKind::FFX2}};
        for (const auto& k : games) {
            const auto d = load(dir + "/" + k.file);
            CHECK(d.size() == layout_for(k.g).file_size);
            if (d.size() != layout_for(k.g).file_size) continue;
            test_gil(k.g, d);
            test_filter_find(k.g, d);
            test_bulk(k.g, d);
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}

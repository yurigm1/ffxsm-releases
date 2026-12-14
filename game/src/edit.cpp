// SPDX-License-Identifier: MIT
#include "ffxsm/edit.h"

#include "item_names_ffx.inc"
#if __has_include("item_names_ffx2.inc")
#include "item_names_ffx2.inc"
#else
// Public source: the FFX-2 names come from an unlicensed reference and are not shipped. An empty table shows
// "Item 0x...." for every FFX-2 item (see docs/ROADMAP.md).
#define FFXSM_FFX2_ITEMS
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ffxsm {
namespace {

struct Name { uint16_t id; const char* name; };
const Name kFfxItems[] = {FFXSM_FFX_ITEMS};
const Name kFfx2Items[] = {FFXSM_FFX2_ITEMS};

std::string lookup_name(GameKind g, uint16_t id) {
    const Name* b = g == GameKind::FFX ? kFfxItems : kFfx2Items;
    size_t n = g == GameKind::FFX ? sizeof(kFfxItems) / sizeof(Name) : sizeof(kFfx2Items) / sizeof(Name);
    for (size_t i = 0; i < n; ++i)
        if (b[i].id == id) return b[i].name;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "Item 0x%04x", id);
    return buf;
}

bool ok(GameKind g, const std::vector<uint8_t>& d) {
    return g != GameKind::Unknown && d.size() == layout_for(g).file_size;  // (Last Mission: item_slots 0, no item rows)
}

void wr32(std::vector<uint8_t>& d, size_t o, uint32_t v) {
    for (int i = 0; i < 4; ++i) d[o + i] = static_cast<uint8_t>(v >> (8 * i));
}

}  // namespace

uint32_t gil_max(GameKind g) { return layout_for(g).gil_max; }

bool set_gil(GameKind g, std::vector<uint8_t>& d, uint32_t gil) {
    if (!ok(g, d) || gil > gil_max(g)) return false;
    const Layout& l = layout_for(g);
    wr32(d, l.gil, gil);
    wr32(d, l.gil_preview, gil);
    return true;
}

uint32_t get_gil(GameKind g, const std::vector<uint8_t>& d) {
    if (!ok(g, d)) return 0;
    const size_t o = layout_for(g).gil;
    return static_cast<uint32_t>(d[o]) | (static_cast<uint32_t>(d[o + 1]) << 8) | (static_cast<uint32_t>(d[o + 2]) << 16) |
           (static_cast<uint32_t>(d[o + 3]) << 24);
}

namespace {
bool occupied(uint16_t id) { return id != 0x00FF && (id >> 8) == 0x20; }

std::vector<ItemSlot> slots(GameKind g, const std::vector<uint8_t>& d, bool with_empty) {
    std::vector<ItemSlot> out;
    if (!ok(g, d)) return out;
    const Layout& l = layout_for(g);
    for (size_t i = 0; i < l.item_slots; ++i) {
        uint16_t id = static_cast<uint16_t>(d[l.item_ids + i * 2] | (d[l.item_ids + i * 2 + 1] << 8));
        if (occupied(id)) out.push_back({static_cast<int>(i), id, d[l.item_counts + i], lookup_name(g, id), false});
        else if (with_empty) out.push_back({static_cast<int>(i), id, d[l.item_counts + i], "Empty", true});
    }
    if (with_empty) {  // drop the trailing empty slots past the game's list size
        const size_t cap = item_capacity(g);
        while (out.size() > cap && out.back().empty) out.pop_back();
    }
    return out;
}
}  // namespace

std::vector<ItemSlot> list_items(GameKind g, const std::vector<uint8_t>& d) { return slots(g, d, false); }
std::vector<ItemSlot> list_item_slots(GameKind g, const std::vector<uint8_t>& d) { return slots(g, d, true); }

bool set_item_qty(GameKind g, std::vector<uint8_t>& d, int slot, uint8_t qty) {
    if (!ok(g, d) || qty > kItemMax) return false;
    const Layout& l = layout_for(g);
    if (slot < 0 || static_cast<size_t>(slot) >= l.item_slots) return false;
    uint16_t id = static_cast<uint16_t>(d[l.item_ids + slot * 2] | (d[l.item_ids + slot * 2 + 1] << 8));
    if (id == 0x00FF || (id >> 8) != 0x20) return false;
    d[l.item_counts + slot] = qty;
    return true;
}

const std::vector<ItemType>& item_types(GameKind g) {
    static const std::vector<ItemType> ffx = [] { std::vector<ItemType> v; for (const auto& n : kFfxItems) v.push_back({n.id, n.name}); return v; }();
    static const std::vector<ItemType> ffx2 = [] { std::vector<ItemType> v; for (const auto& n : kFfx2Items) v.push_back({n.id, n.name}); return v; }();
    static const std::vector<ItemType> none;
    return g == GameKind::FFX ? ffx : g == GameKind::FFX2 ? ffx2 : none;  // Last Mission: lastmission.h has its own names
}

size_t item_capacity(GameKind g) { return std::min(item_types(g).size(), layout_for(g).item_slots); }

ItemTypeResult set_item_type(GameKind g, std::vector<uint8_t>& d, int slot, uint16_t id) {
    if (!ok(g, d)) return ItemTypeResult::BadSlot;
    const Layout& l = layout_for(g);
    if (slot < 0 || static_cast<size_t>(slot) >= l.item_slots) return ItemTypeResult::BadSlot;
    auto id_at = [&](size_t i) { return static_cast<uint16_t>(d[l.item_ids + i * 2] | (d[l.item_ids + i * 2 + 1] << 8)); };
    const bool was_empty = !occupied(id_at(static_cast<size_t>(slot)));
    bool known = false;
    for (const auto& t : item_types(g)) known = known || t.id == id;
    if (!known) return ItemTypeResult::UnknownItem;
    for (size_t i = 0; i < l.item_slots; ++i)
        if (static_cast<int>(i) != slot && id_at(i) == id) return ItemTypeResult::Duplicate;
    d[l.item_ids + slot * 2] = static_cast<uint8_t>(id);
    d[l.item_ids + slot * 2 + 1] = static_cast<uint8_t>(id >> 8);
    if (was_empty) d[l.item_counts + slot] = kItemQtyNewSlot;
    return ItemTypeResult::Ok;
}

// ---- long-list aids and bulk actions ----

const char* item_filter_name(ItemFilter f) {
    return f == ItemFilter::Owned ? "Owned only" : f == ItemFilter::Empty ? "Empty only" : "All";
}

std::vector<ItemSlot> filter_item_slots(const std::vector<ItemSlot>& slots, ItemFilter f) {
    if (f == ItemFilter::All) return slots;
    std::vector<ItemSlot> out;
    for (const auto& s : slots)
        if (s.empty == (f == ItemFilter::Empty)) out.push_back(s);
    return out;
}

int item_list_index(const std::vector<ItemSlot>& slots, int slot) {
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].slot == slot) return static_cast<int>(i);
    return -1;
}

int find_item_slot(GameKind g, const std::vector<uint8_t>& d, uint16_t id) {
    for (const auto& s : list_items(g, d))
        if (s.id == id) return s.slot;
    return -1;
}

int first_empty_item_slot(GameKind g, const std::vector<uint8_t>& d) {
    for (const auto& s : list_item_slots(g, d))
        if (s.empty) return s.slot;
    return -1;
}

bool clear_item_slot(GameKind g, std::vector<uint8_t>& d, int slot) {
    if (!ok(g, d)) return false;
    const Layout& l = layout_for(g);
    if (slot < 0 || static_cast<size_t>(slot) >= l.item_slots) return false;
    d[l.item_ids + slot * 2] = 0xFF;
    d[l.item_ids + slot * 2 + 1] = 0x00;
    d[l.item_counts + slot] = 0;
    return true;
}

ItemBulkCounts item_bulk_counts(GameKind g, const std::vector<uint8_t>& d) {
    ItemBulkCounts c;
    const auto all = list_item_slots(g, d);
    for (const auto& s : all) {
        if (s.empty) { ++c.empty; continue; }
        ++c.owned;
        if (s.qty < kItemMax) ++c.below_max;
    }
    for (const auto& t : item_types(g)) {
        bool held = false;
        for (const auto& s : all) held = held || (!s.empty && s.id == t.id);
        if (!held) ++c.missing;
    }
    c.addable = std::min(c.missing, c.empty);
    return c;
}

size_t set_all_items_qty(GameKind g, std::vector<uint8_t>& d, uint8_t qty) {
    size_t n = 0;
    if (qty > kItemMax) return 0;
    for (const auto& s : list_items(g, d))
        if (s.qty != qty && set_item_qty(g, d, s.slot, qty)) ++n;
    return n;
}

size_t add_missing_items(GameKind g, std::vector<uint8_t>& d, uint8_t qty) {
    if (!ok(g, d) || qty == 0 || qty > kItemMax) return 0;
    const auto all = list_item_slots(g, d);
    std::vector<int> free_slots;
    std::vector<uint16_t> held;
    for (const auto& s : all)
        if (s.empty) free_slots.push_back(s.slot);
        else held.push_back(s.id);
    size_t n = 0;
    for (const auto& t : item_types(g)) {
        if (n == free_slots.size()) break;
        if (std::find(held.begin(), held.end(), t.id) != held.end()) continue;
        if (set_item_type(g, d, free_slots[n], t.id) != ItemTypeResult::Ok) continue;
        set_item_qty(g, d, free_slots[n], qty);
        ++n;
    }
    return n;
}

size_t clear_all_items(GameKind g, std::vector<uint8_t>& d) {
    size_t n = 0;
    for (const auto& s : list_items(g, d)) n += clear_item_slot(g, d, s.slot);
    return n;
}

std::string next_slot_filename(GameKind g, const std::vector<std::string>& existing) {
    const char* prefix = slot_prefix(g);
    if (!prefix) return "";
    size_t pl = std::strlen(prefix);
    int max = 0;
    for (const auto& n : existing) {
        if (n.size() != pl + 3 || n.compare(0, pl, prefix) != 0) continue;
        char* end = nullptr;
        long v = std::strtol(n.c_str() + pl, &end, 10);
        if (end == n.c_str() + n.size() && v > max) max = static_cast<int>(v);
    }
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%s%03d", prefix, max + 1);
    return buf;
}

}  // namespace ffxsm

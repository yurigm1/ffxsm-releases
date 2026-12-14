// SPDX-License-Identifier: MIT
#include "ffxsm/fields.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "fields_ffx2_util.h"

namespace ffxsm {
namespace {

const std::vector<FieldDef>& table(GameKind g) {
    static const std::vector<FieldDef> ffx = detail::ffx_field_table();
    static const std::vector<FieldDef> ffx2 = [] {
        std::vector<FieldDef> v = detail::ffx2_core_fields();
        const auto c = detail::ffx2_collect_fields();
        v.insert(v.end(), c.begin(), c.end());
        return v;
    }();
    static const std::vector<FieldDef> ffx2lm = detail::ffx2lm_fields();
    static const std::vector<FieldDef> none;
    return g == GameKind::FFX ? ffx : g == GameKind::FFX2 ? ffx2 : g == GameKind::FFX2LM ? ffx2lm : none;
}

int lowest_bit(uint32_t m) {
    int s = 0;
    while (m && !(m & 1u)) { m >>= 1; ++s; }
    return s;
}

uint32_t full_mask(uint8_t width) { return width >= 4 ? 0xFFFFFFFFu : (1u << (8 * width)) - 1; }

// Usable def and buffer: right game size, sane width/mask, range inside what the bits can hold.
bool usable(const FieldDef& f, const std::vector<uint8_t>& d) {
    if (f.game == GameKind::Unknown || d.size() != layout_for(f.game).file_size) return false;
    if (f.width != 1 && f.width != 2 && f.width != 4) return false;
    if (f.offset + f.width > d.size()) return false;
    if (f.kind == FieldKind::Float)  // whole float32; min/max: bits of finite non-negative floats
        return f.width == 4 && !f.mask && f.min <= f.max && f.max <= 0x7F7FFFFFu;
    uint32_t m = f.mask ? f.mask : full_mask(f.width);
    if (m & ~full_mask(f.width)) return false;
    return f.min <= f.max && f.max <= (m >> lowest_bit(m));
}

uint32_t read_raw(const FieldDef& f, const std::vector<uint8_t>& d) {
    uint32_t v = 0;
    for (int i = 0; i < f.width; ++i) v |= static_cast<uint32_t>(d[f.offset + i]) << (8 * i);
    return v;
}

const char* choice_name(const FieldDef& f, uint32_t v) {
    for (size_t i = 0; i < f.choice_count; ++i)
        if (f.choices[i].value == v) return f.choices[i].name;
    return nullptr;
}

// "1.101", "1.234,5", "0,25": thousands grouped like Gil, ',' and up to 2 decimals (rounded).
std::string float_text(float f) {
    if (std::isnan(f)) return "NaN";
    if (std::isinf(f)) return f < 0 ? "-Infinity" : "Infinity";
    double v = std::fabs(static_cast<double>(f));
    const double hundredths = std::round(v * 100.0);
    char buf[48];
    if (hundredths >= 1.8e19) {  // beyond 64 bits: no grouping
        std::snprintf(buf, sizeof(buf), "%s%.3g", f < 0 ? "-" : "", v);
        return buf;
    }
    const unsigned long long h = static_cast<unsigned long long>(hundredths);
    std::string s = (f < 0 && h ? "-" : "") + group_digits(h / 100);
    if (unsigned frac = static_cast<unsigned>(h % 100)) {
        std::snprintf(buf, sizeof(buf), frac % 10 ? ",%02u" : ",%u", frac % 10 ? frac : frac / 10);
        s += buf;
    }
    return s;
}

}  // namespace

uint32_t float_bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

float bits_float(uint32_t b) {
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

const std::vector<FieldDef>& all_fields(GameKind g) { return table(g); }

const FieldDef* find_field(const std::string& id) {
    for (GameKind g : {GameKind::FFX, GameKind::FFX2, GameKind::FFX2LM})
        for (const auto& f : table(g))
            if (f.id == id) return &f;
    return nullptr;
}

std::vector<std::string> field_groups(GameKind g, const std::string& parent) {
    std::vector<std::string> out;
    std::string prefix = parent.empty() ? "" : parent + "/";
    for (const auto& f : table(g)) {
        if (f.group.compare(0, prefix.size(), prefix) != 0 || f.group.size() == prefix.size()) continue;
        std::string child = f.group.substr(prefix.size());
        child = child.substr(0, child.find('/'));
        bool seen = false;
        for (const auto& o : out) seen = seen || o == child;
        if (!seen) out.push_back(child);
    }
    return out;
}

std::vector<const FieldDef*> fields_in_group(GameKind g, const std::string& group) {
    std::vector<const FieldDef*> out;
    for (const auto& f : table(g))
        if (f.group == group) out.push_back(&f);
    return out;
}

bool get_field(const FieldDef& f, const std::vector<uint8_t>& d, uint32_t& out) {
    if (!usable(f, d)) return false;
    uint32_t raw = read_raw(f, d);
    out = f.mask ? (raw & f.mask) >> lowest_bit(f.mask) : raw;
    return true;
}

SetResult set_field(const FieldDef& f, std::vector<uint8_t>& d, int64_t value, uint32_t* written) {
    if (!usable(f, d)) return SetResult::Rejected;
    SetResult res = SetResult::Ok;
    if (f.kind == FieldKind::Choice) {
        if (value < f.min || value > f.max || !choice_name(f, static_cast<uint32_t>(value))) return SetResult::Rejected;
    } else if (f.kind == FieldKind::Float && value >= 0 && value <= 0xFFFFFFFFLL) {
        const float x = bits_float(static_cast<uint32_t>(value));
        if (std::isnan(x)) return SetResult::Rejected;
        if (std::signbit(x) || value < f.min) {  // negative floats (and -0.0) are below any min
            value = f.min;
            res = SetResult::Clamped;
        } else if (value > f.max) {
            value = f.max;
            res = SetResult::Clamped;
        }
    } else if (value < f.min) {
        value = f.min;
        res = SetResult::Clamped;
    } else if (value > f.max) {
        value = f.max;
        res = SetResult::Clamped;
    }
    uint32_t v = static_cast<uint32_t>(value);
    uint32_t raw = read_raw(f, d);
    if (f.mask) raw = (raw & ~f.mask) | ((v << lowest_bit(f.mask)) & f.mask);
    else raw = v;
    for (int i = 0; i < f.width; ++i) d[f.offset + i] = static_cast<uint8_t>(raw >> (8 * i));
    if (written) *written = v;
    return res;
}

bool get_field_float(const FieldDef& f, const std::vector<uint8_t>& d, double& out) {
    uint32_t bits = 0;
    if (f.kind != FieldKind::Float || !get_field(f, d, bits)) return false;
    out = bits_float(bits);
    return true;
}

SetResult set_field_float(const FieldDef& f, std::vector<uint8_t>& d, double value, double* written) {
    if (f.kind != FieldKind::Float || std::isnan(value) || !usable(f, d)) return SetResult::Rejected;
    const double lo = bits_float(f.min), hi = bits_float(f.max);
    SetResult res = SetResult::Ok;
    if (value < lo) { value = lo; res = SetResult::Clamped; }
    else if (value > hi) { value = hi; res = SetResult::Clamped; }
    float x = static_cast<float>(value);
    if (x == 0.0f) x = 0.0f;  // never write -0.0
    uint32_t bits = float_bits(x);
    if (bits < f.min) bits = f.min;  // rounding to float32 must not leave the range
    if (bits > f.max) bits = f.max;
    set_field(f, d, bits);
    if (written) *written = bits_float(bits);
    return res;
}

std::string field_text(const FieldDef& f, uint32_t v) {
    if (f.kind == FieldKind::Toggle) return v ? "On" : "Off";
    if (f.kind == FieldKind::Float) return float_text(bits_float(v));
    if (f.unit == FieldUnit::Seconds) return format_playtime(v);
    if (f.kind == FieldKind::Choice) {
        if (const char* n = choice_name(f, v)) return n;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "Unknown (0x%02x)", v);
        return buf;
    }
    return group_digits(v);
}

std::string field_change_label(const FieldDef& f) { return f.label + " (" + f.group + ")"; }

std::vector<Change> describe_field_changes(GameKind g, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
    std::vector<Change> out;
    if (g == GameKind::Unknown) return out;
    size_t n = layout_for(g).file_size;
    if (before.size() != n || after.size() != n) return out;
    for (const auto& f : table(g)) {
        uint32_t a = 0, b = 0;
        if (!get_field(f, before, a) || !get_field(f, after, b)) continue;  // broken row (the tests reject those)
        if (a != b) out.push_back({field_change_label(f), field_text(f, a), field_text(f, b)});
    }
    return out;
}

void apply_field_dependencies(GameKind g, std::vector<uint8_t>& d) {
    if (g == GameKind::Unknown || d.size() != layout_for(g).file_size) return;
    constexpr size_t kPrefix = 8;  // PC offsets + the Switch prefix
    auto rd16 = [&](size_t o) { o += kPrefix; return static_cast<uint32_t>(d[o]) | (static_cast<uint32_t>(d[o + 1]) << 8); };
    auto rd32 = [&](size_t o) { return rd16(o) | (rd16(o + 2) << 16); };
    auto wr16 = [&](size_t o, uint32_t v) { for (int i = 0; i < 2; ++i) d[o + kPrefix + i] = static_cast<uint8_t>(v >> (8 * i)); };
    auto wr32 = [&](size_t o, uint32_t v) { for (int i = 0; i < 4; ++i) d[o + kPrefix + i] = static_cast<uint8_t>(v >> (8 * i)); };
    auto bits = [](uint32_t v) { int n = 0; for (; v; v &= v - 1) ++n; return n; };

    // Both games: the save preview play time (PC 0x10, shown in the load menu) is a copy of the play time (PC 0xFC);
    // game-tools' afterSetInt for FFX copies it like this.
    wr32(0x10, rd32(0xFC));

    if (g == GameKind::FFX2LM) {
        // Last Mission: the six base stats (u16, PC 0x14798) and their second copy right after them (PC 0x147A4); equal in
        // both samples, meaning of the copy unknown (docs/FFX2_LAST_MISSION_NOTES.md)
        for (size_t i = 0; i < 12; ++i) d[0x147A4 + i + kPrefix] = d[0x14798 + i + kPrefix];
        return;
    }
    if (g == GameKind::FFX2) {
        // Current dressphere (record +0x22) and its second copy (+0x42) of Yuna, Rikku, Paine (record PC 0x8204 + i * 0x80)
        for (size_t c = 0; c < 3; ++c) d[0x8204 + c * 0x80 + 0x42 + kPrefix] = d[0x8204 + c * 0x80 + 0x22 + kPrefix];
        // Al Bhed primers (layout confirmed by the 100% saves of issue #3, fields_ffx2_collect.cpp): count (PC 0x11A6, u8)
        // = primer bits 2..27 of the bytes from PC 0x8161; the byte after it (PC 0x11A7) is 1 with all 26 found and 0
        // with none (two data points: "all found" flag, inferred) and follows the count here.
        const uint32_t primers = (rd32(0x8161) >> 2) & 0x3FFFFFF;
        d[0x11A6 + kPrefix] = static_cast<uint8_t>(bits(primers));
        d[0x11A7 + kPrefix] = bits(primers) == 26 ? 1 : 0;
        return;
    }

    // Al Bhed primers (key item bits 4..29): count (u32) and obtained flags (u32), as the reference editor rewrites them
    uint32_t primers = (rd32(0x44CC) >> 4) & 0x3FFFFFF;
    wr32(0xC8C, static_cast<uint32_t>(bits(primers)));
    wr32(0x3D50, primers);
    // Jecht's spheres: count = number of flags set in the u16 at 0xCBC
    d[0xCBF + kPrefix] = static_cast<uint8_t>(bits(rd16(0xCBC)));
    // Location (PC 0xFA): game-tools writes the location's spawn point (PC 0xF8, u8) and save preview location (PC 0x18)
    // whenever the location is set. A preview that does not match the location means the location was just changed.
    // (Locations sharing a preview also share their spawn point in the template, so nothing is missed.)
    if (const detail::FfxLocation* loc = detail::ffx_location(rd16(0xFA))) {
        if (rd16(0x18) != loc->preview) {
            d[0xF8 + kPrefix] = loc->spawn;
            wr16(0x18, loc->preview);
        }
    }
}

}  // namespace ffxsm

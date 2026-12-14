// SPDX-License-Identifier: MIT
// apply_field_dependencies: no-op on consistent saves, keeps primer count/flags and Jecht's count in step.
#include "ffxsm/save.h"
#include "ffx_test_util.h"
using namespace ffxsm;

int main(int, char** argv) {
    std::string dir = argv[1];
    for (const char* n : {"ffx_001", "ffx_002", "ffx_003", "ffx_004"}) {
        auto d = load(dir + "/" + n);
        auto e = d;
        apply_field_dependencies(GameKind::FFX, e);
        CHECK(e == d);  // fixtures are consistent
        // toggle one primer that is off, or one that is on
        const FieldDef& p = F("ffx.key_items.al_bhed_primer_xxvi");
        uint32_t was = get("ffx.key_items.al_bhed_primer_xxvi", d);
        auto t = d;
        CHECK(set_field(p, t, was ? 0 : 1) == SetResult::Ok);
        apply_field_dependencies(GameKind::FFX, t);
        auto cnt = [&](const std::vector<uint8_t>& x) { return x[0xC8C + 8]; };
        CHECK(cnt(t) == cnt(d) + (was ? -1 : 1));
        size_t differing = 0;
        for (size_t i = 0; i < d.size(); ++i) differing += d[i] != t[i];
        CHECK(differing <= 1 + 1 + 4);  // the key item bit, the count byte(s), the flags dword
        // Jecht
        const FieldDef& j = F("ffx.events.jecht_spheres.besaid_village");
        uint32_t jw = get("ffx.events.jecht_spheres.besaid_village", d);
        auto u = d;
        CHECK(set_field(j, u, jw ? 0 : 1) == SetResult::Ok);
        apply_field_dependencies(GameKind::FFX, u);
        CHECK(u[0xCBF + 8] == d[0xCBF + 8] + (jw ? -1 : 1));
        CHECK(fix_crc(GameKind::FFX, u) && inspect(n, u).valid);
    }
    std::vector<uint8_t> small(10), ffx2 = load(dir + "/ffx2_main_001"), copy = ffx2;
    apply_field_dependencies(GameKind::FFX, small);
    apply_field_dependencies(GameKind::FFX2, ffx2);
    apply_field_dependencies(GameKind::FFX, ffx2);  // wrong size for FFX: untouched
    CHECK(ffx2 == copy && small == std::vector<uint8_t>(10));
    if (fails) { std::printf("fields_deps: %d FAILED\n", fails); return 1; }
    std::printf("fields_deps: all tests passed\n");
}

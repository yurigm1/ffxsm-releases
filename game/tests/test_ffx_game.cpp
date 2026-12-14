// SPDX-License-Identifier: MIT
// The game contract (game/src/ffx_game.cpp) on the owner's saves: Saves list texts, the slot series of append / safe mode,
// FFX-2 vs Last Mission from the file name, the restore rule, the describer's summary kinds.
// Usage: test_ffx_game FIXTURE_DIR
#include "ffsm/apply.h"
#include "ffsm/changes.h"
#include "ffsm/game.h"
#include "ffsm/modded.h"
#include "ffxsm/edit.h"
#include "ffxsm/save.h"
#include "ffxsm/story.h"
#include "test_util.h"

using namespace ffsm;
using ffxsm::GameKind;

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: test_ffx_game FIXTURE_DIR\n"); return 2; }
    const std::string dir = argv[1];
    const auto ffx = load(dir + "/ffx_001"), ffx2 = load(dir + "/ffx2_main_001");
    const auto lm = load("tests/fixtures/extra/ffx2_lastmission_001_switch");
    CHECK(ffx.size() == 26880 && ffx2.size() == 91816 && lm.size() == 91816);

    // Saves list texts
    SaveInfo si = game::inspect("ffx_001", ffx);
    CHECK(si.is_slot && si.valid && si.slot == 1 && si.group == 0 && si.label == "FFX Slot 1" && si.section == "Final Fantasy X");
    CHECK(si.summary == "Gil 7.010.710  |  89:17:25" && si.brief == "89:17:25, Gil 7.010.710");
    si = game::inspect("ffx2_main_001", ffx2);
    CHECK(si.valid && si.group == 1 && si.section == "Final Fantasy X-2" && si.summary == "Gil 1.901  |  0:25:41");
    si = game::inspect("ffx2_lastmission_001", lm);
    CHECK(si.valid && si.group == 2 && si.section == "Final Fantasy X-2: Last Mission" && si.summary == "Gil 263  |  1:07:38");
    si = game::inspect("GameSettings", load(dir + "/GameSettings"));
    CHECK(!si.is_slot && !si.valid);
    si = game::inspect("ffx_001", std::vector<uint8_t>(10));
    CHECK(si.is_slot && !si.valid && !si.reason.empty());
    auto bad = ffx;
    bad[0x100] ^= 1;
    si = game::inspect("ffx_009", bad);
    CHECK(si.is_slot && !si.valid && si.reason.find("computed") != std::string::npos);
    CHECK(game::is_slot_name("ffx2_lastmission_001") && !game::is_slot_name("GameSettings") && game::is_save_file_name("GameSettings"));

    // Docs: the kind comes from the file name, not from the size alone (FFX-2 and Last Mission files have the same size)
    game::Doc d;
    std::string err;
    CHECK(game::doc_open("ffx2_lastmission_001", lm, d, err) && d.game == GameKind::FFX2LM);
    CHECK(game::doc_open("ffx2_main_001", lm, d, err) && d.game == GameKind::FFX2);   // same bytes, other name, other kind
    CHECK(game::doc_open("ffx2_main_001", ffx2, d, err) && d.game == GameKind::FFX2);
    CHECK(game::doc_open("ffx_001", ffx, d, err) && d.game == GameKind::FFX && game::doc_file(d) == ffx);
    CHECK(!game::doc_open("ffx_001", ffx2, d, err) && !err.empty() && !game::doc_open("GameSettings", ffx, d, err));   // wrong size / not a slot
    CHECK(!game::doc_open("ffx_001", bad, d, err) && !err.empty());   // a bad checksum does not open (the template's contract)
    CHECK(game::doc_info(d).empty());

    // the slot series follows the source slot's file name (append, safe mode, restore as new slot); no state is remembered
    const std::vector<std::string> names = {"ffx_001", "ffx_002", "ffx_003", "ffx_004", "ffx2_main_001", "ffx2_lastmission_001", "GameSettings"};
    CHECK(game::next_slot_filename(names, "ffx2_main_001") == "ffx2_main_002");
    CHECK(game::next_slot_filename(names, "ffx2_lastmission_001") == "ffx2_lastmission_002");
    CHECK(game::next_slot_filename(names, "ffx_003") == "ffx_005");
    CHECK(game::next_slot_filename(names, "ffx2_main_001") == "ffx2_main_002");   // order of calls does not matter
    CHECK(game::next_slot_filename({"ffx_999"}, "ffx_999").empty());  // no number above 999
    CHECK(game::next_slot_filename({"ffx2_main_999", "ffx_001"}, "ffx_001") == "ffx_002");   // a full series does not block another
    CHECK(game::next_slot_filename(names, "GameSettings").empty());   // not a slot: no series
    { // safe mode of an FFX-2 slot: the zip gets ffx2_main_002 whatever was inspected last (Saves list order)
        std::vector<SaveEntry> entries = make_entries({{"ffx2_main_001", ffx2}, {"ffx_001", ffx}});
        const SaveEntry* src = nullptr;
        for (const auto& e : entries) if (e.name == "ffx2_main_001") src = &e;
        CHECK(src != nullptr);
        if (src) {
            game::Doc a;
            CHECK(game::doc_open(src->name, src->data, a, err));  // the detail screen
            game::Doc b = a;
            CHECK(ffxsm::set_gil(b.game, b.bytes, 5000));
            CHECK(!describe_file_changes(src->name, src->data, game::doc_file(b)).empty());  // the history record (base_record)
            const ModdedResult r = build_modded_zip(entries, *src, game::doc_file(b), 0, 0);
            CHECK(r.ok && r.slot == "ffx2_main_002");
        }
    }

    // restore rule (template decision D1): a slot with a bad checksum is refused; GameSettings only with a sane size
    CHECK(game::restorable("ffx_001", ffx) && !game::restorable("ffx_001", bad));
    CHECK(game::restorable("GameSettings", load(dir + "/GameSettings")) && !game::restorable("GameSettings", std::vector<uint8_t>(70000)));

    // finalize is idempotent and fixes the CRC
    auto f = bad;
    CHECK(game::finalize("ffx_009", f) && game::inspect("ffx_009", f).valid);
    auto g = f;
    CHECK(game::finalize("ffx_009", g) && g == f);
    auto h = lm;
    h[0x200] ^= 1;
    CHECK(game::finalize("ffx2_lastmission_001", h) && game::inspect("ffx2_lastmission_001", h).valid && !game::finalize("GameSettings", h));

    // describer: kinds and counts give FFXSM's summary
    {
        game::Doc a, b;
        CHECK(game::doc_open("ffx_001", ffx, a, err));
        b = a;
        CHECK(describe_changes(a, b).empty());
        CHECK(ffxsm::set_gil(GameKind::FFX, b.bytes, 9999999));
        CHECK(ffxsm::set_all_items_qty(GameKind::FFX, b.bytes, 99) > 8);
        auto ch = describe_changes(a, b);
        CHECK(!ch.empty() && ch[0].label == "Gil" && ch[0].kind == "Gil");
        const std::string s = pending_summary(ch);
        CHECK(s.compare(0, 5, "Gil, ") == 0 && s.find(" items") != std::string::npos && s.find("other") == std::string::npos);
    }
    {
        game::Doc a, b;
        CHECK(game::doc_open("ffx2_main_001", ffx2, a, err));
        b = a;
        CHECK(ffxsm::story_bulk(b.bytes, 1, "", true).changed);
        auto ch = describe_changes(a, b);
        bool events = false, completion = false;
        for (const auto& c : ch) {
            events = events || c.kind == "story event|story events";
            completion = completion || (c.label == "Story completion" && c.kind == "story completion");
        }
        CHECK(events && completion);
        std::printf("story summary: %s\n", pending_summary(ch).c_str());
    }

    std::printf(fails ? "test_ffx_game: %d FAILED\n" : "test_ffx_game: OK\n", fails);
    return fails ? 1 : 0;
}

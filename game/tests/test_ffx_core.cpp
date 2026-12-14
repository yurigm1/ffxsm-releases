// SPDX-License-Identifier: MIT
// Usage: test_core FIXTURE_DIR   (dir with the unzipped JKSV export)
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <cstdlib>
#include <cstring>

#include "ffxsm/crc16.h"
#include "ffxsm/edit.h"
#include "ffsm/zip.h"
#include "ffsm/zip_read.h"
#include "ffsm/base64.h"
#include "ffsm/config.h"
#include "ffsm/diag.h"
#include "ffsm/github.h"
#include "ffsm/modded.h"
#include "ffsm/apply.h"
#include "ffxsm/changes.h"
#include "ffsm/history.h"
#include <map>
#include "ffxsm/save.h"

using namespace ffsm;
using namespace ffxsm;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static std::vector<uint8_t> load(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}

// Edits must change only the intended bytes (+ header Gil preview) and the two CRC copies.
static void test_edits(const std::string& dir) {
    struct G { const char* name; GameKind g; int first_slot; uint16_t first_id; uint8_t first_qty; const char* first_name; };
    G games[] = {{"ffx_001", GameKind::FFX, 0, 0x2000, 43, "Potion"},
                 {"ffx2_main_001", GameKind::FFX2, 0, 0x2000, 26, "Potion"}};
    for (auto& t : games) {
        auto d = load(dir + "/" + t.name);
        auto items = list_items(t.g, d);
        CHECK(!items.empty());
        CHECK(items[0].slot == t.first_slot && items[0].id == t.first_id && items[0].qty == t.first_qty);
        CHECK(items[0].name == t.first_name);
        for (auto& it : items) CHECK(it.qty <= kItemMax);

        const Layout& l = layout_for(t.g);
        auto e = d;
        CHECK(set_gil(t.g, e, gil_max(t.g)));
        CHECK(!set_gil(t.g, e, gil_max(t.g) + 1));
        CHECK(set_item_qty(t.g, e, items[0].slot, 77));
        CHECK(!set_item_qty(t.g, e, items[0].slot, 100));
        CHECK(!set_item_qty(t.g, e, 200, 5));  // empty / out of range slot
        CHECK(fix_crc(t.g, e));
        ffxsm::SaveInfo si = inspect(t.name, e);
        CHECK(si.valid && si.gil == gil_max(t.g));
        CHECK(list_items(t.g, e)[0].qty == 77);
        for (size_t i = 0; i < d.size(); ++i) {
            auto in = [&](size_t o, size_t n) { return i >= o && i < o + n; };
            bool allowed = in(l.gil, 4) || in(l.gil_preview, 4) || in(l.item_counts + items[0].slot, 1) ||
                           in(l.hdr_crc, 2) || in(l.foot_crc, 2);
            if (!allowed) CHECK(d[i] == e[i]);
        }
    }
    CHECK(next_slot_filename(GameKind::FFX, {"ffx_001", "ffx_023", "ffx2_main_040", "GameSettings"}) == "ffx_024");
    CHECK(next_slot_filename(GameKind::FFX2, {"ffx_001", "ffx2_main_001"}) == "ffx2_main_002");
    CHECK(next_slot_filename(GameKind::FFX, {"GameSettings"}) == "ffx_001");

    // ZIP: must pass `unzip -t` and extract byte-identical.
    std::vector<ZipEntry> z = {{"ffx_001", load(dir + "/ffx_001")}, {"GameSettings", load(dir + "/GameSettings")}};
    uint16_t dd, dt;
    dos_datetime(2026, 11, 25, 12, 30, 40, dd, dt);
    auto bytes = make_zip(z, dd, dt);
    { std::ofstream f("build-host/test.zip", std::ios::binary); f.write((const char*)bytes.data(), bytes.size()); }
    CHECK(std::system("unzip -tq build-host/test.zip >/dev/null") == 0);
    CHECK(std::system("rm -rf build-host/zx && mkdir build-host/zx && unzip -q build-host/test.zip -d build-host/zx") == 0);
    CHECK(load("build-host/zx/ffx_001") == z[0].data);
    CHECK(load("build-host/zx/GameSettings") == z[1].data);
    CHECK(crc32((const uint8_t*)"123456789", 9) == 0xCBF43926u);

    // zip reader: round trip with our writer, and every kind of bad input is refused
    {
        ZipFiles back; std::string e;
        CHECK(read_zip(bytes, back, e) && back.size() == 2 && back[0].first == "ffx_001" && back[0].second == z[0].data && back[1].second == z[1].data);
        auto bad = bytes; bad[40] ^= 1;                                        // flip a byte inside the first file
        CHECK(!read_zip(bad, back, e) && e.find("checksum mismatch") != std::string::npos);
        CHECK(!read_zip(std::vector<uint8_t>(bytes.begin(), bytes.begin() + bytes.size() / 2), back, e));   // truncated
        CHECK(!read_zip({}, back, e) && !read_zip(std::vector<uint8_t>(100, 0x41), back, e));
        auto comp = bytes;                                                     // pretend the first entry is deflated
        for (size_t i = 0; i + 4 < comp.size(); ++i) if (comp[i] == 0x50 && comp[i+1] == 0x4b && comp[i+2] == 0x01 && comp[i+3] == 0x02) { comp[i + 10] = 8; break; }
        CHECK(!read_zip(comp, back, e) && e.find("compressed") != std::string::npos);
        uint16_t d2, t2; dos_datetime(2026, 1, 1, 0, 0, 0, d2, t2);
        CHECK(!read_zip(make_zip({{"../evil", {1, 2, 3}}}, d2, t2), back, e) && e.find("unsafe") != std::string::npos);
        CHECK(!read_zip(make_zip({{"dir/file", {1}}}, d2, t2), back, e));
        CHECK(!read_zip(make_zip({{"a", {1}}, {"a", {2}}}, d2, t2), back, e) && e.find("duplicate") != std::string::npos);
        CHECK(read_zip(make_zip({{"empty", {}}}, d2, t2), back, e) && back.size() == 1 && back[0].second.empty());
    }
}

static void mkdir_build_host() { int rc = std::system("mkdir -p build-host"); (void)rc; }

// A fake save device: writes/removals are journaled and only become permanent on commit (like the real one).
struct FakeSave {
    std::map<std::string, std::vector<uint8_t>> files;   // permanent state
    std::map<std::string, std::vector<uint8_t>> journal; // pending writes
    std::vector<std::string> removed;                    // pending removals
    std::map<std::string, std::vector<uint8_t>> sd;      // backup files on the SD card
    bool fail_write = false, corrupt_after_write = false, fail_commit = false, fail_backup = false, free_known = true;
    int commits = 0, writes = 0;
    int64_t free_bytes = 1 << 20;

    FileList view() const {
        std::map<std::string, std::vector<uint8_t>> m = files;
        for (auto& j : journal) m[j.first] = j.second;
        for (auto& r : removed) m.erase(r);
        return FileList(m.begin(), m.end());
    }
    SaveIo io() {
        SaveIo o;
        o.read_all = [this](FileList& out) { out = view(); return true; };
        o.write = [this](const std::string& n, const std::vector<uint8_t>& d, std::string& e) {
            if (fail_write) { e = "injected"; return false; }
            ++writes;
            journal[n] = d;
            if (corrupt_after_write) journal[n][0] ^= 0xFF;
            return true;
        };
        o.remove = [this](const std::string& n, std::string&) { removed.push_back(n); return true; };
        o.commit = [this](std::string& e) {
            if (fail_commit) { e = "injected"; return false; }
            ++commits;
            for (auto& j : journal) files[j.first] = j.second;
            for (auto& r : removed) files.erase(r);
            journal.clear(); removed.clear();
            return true;
        };
        o.write_backup = [this](const std::string& p, const std::vector<uint8_t>& d, std::string& e) {
            if (fail_backup) { e = "sd card full"; return false; }
            sd[p] = d;
            return true;
        };
        o.free_space = [this](int64_t& b) { if (!free_known) return false; b = free_bytes; return true; };
        return o;
    }
};

static void test_apply(const std::string& dir) {
    FileList raw;
    for (const char* n : {"GameSettings", "ffx2_main_001", "ffx_004", "ffx_001", "ffx_003", "ffx_002"}) raw.push_back({n, load(dir + "/" + n)});
    auto entries = make_entries(raw);
    const SaveEntry* src = nullptr;
    for (auto& e : entries) if (e.name == "ffx_003") src = &e;
    CHECK(src != nullptr);
    if (!src) return;
    auto work = src->data;
    CHECK(set_gil(GameKind::FFX, work, 5000000));
    uint16_t dd, dt; dos_datetime(2026, 11, 26, 12, 0, 0, dd, dt);
    const std::string bk = "backups/Yu/test.zip";
    auto fresh = [&]() { FakeSave f; for (auto& r : raw) f.files[r.first] = r.second; return f; };

    // override: happy path
    { FakeSave f = fresh(); auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(r.ok && r.committed && r.target == "ffx_003" && f.commits == 1 && r.backup_rel == bk && f.sd.count(bk) == 1);
      ffxsm::SaveInfo ni = inspect("ffx_003", f.files["ffx_003"]);
      CHECK(ni.valid && ni.gil == 5000000);
      for (auto& e : entries) if (e.name != "ffx_003") CHECK(f.files[e.name] == e.data);   // every other file untouched
      CHECK(verify_final(r.snapshot, ApplyOp::Override, r.target, r.edited, f.view()).empty());
      // the backup zip holds the ORIGINAL save
      { std::ofstream z("build-host/backup.zip", std::ios::binary); z.write((const char*)f.sd[bk].data(), f.sd[bk].size()); }
      CHECK(std::system("unzip -tq build-host/backup.zip >/dev/null") == 0);
      CHECK(std::system("rm -rf build-host/bz && mkdir build-host/bz && unzip -q build-host/backup.zip -d build-host/bz") == 0);
      CHECK(load("build-host/bz/ffx_003") == src->data);
      // a later change to the committed state is caught by verify_final
      auto bad = f.view(); for (auto& x : bad) if (x.first == "ffx_001") x.second[5] ^= 1;
      CHECK(!verify_final(r.snapshot, ApplyOp::Override, r.target, r.edited, bad).empty()); }

    // every failure before the commit leaves the permanent state untouched and never commits
    { FakeSave f = fresh(); f.fail_backup = true; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(!r.ok && f.commits == 0 && f.writes == 0 && f.journal.empty() && r.error.find("backup") != std::string::npos); }
    { FakeSave f = fresh(); f.fail_write = true; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(!r.ok && !r.committed && f.commits == 0 && f.sd.count(bk) == 1 && r.error.find("Nothing was changed") != std::string::npos); }
    { FakeSave f = fresh(); f.corrupt_after_write = true; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(!r.ok && f.commits == 0 && r.error.find("Verification failed") != std::string::npos); }
    { FakeSave f = fresh(); f.fail_commit = true; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(!r.ok && !r.committed && f.commits == 0 && f.files["ffx_003"] == src->data && r.error.find("commit failed") != std::string::npos); }
    { FakeSave f = fresh(); f.files["ffx_003"][100] ^= 1; auto io = f.io();   // the save changed since it was loaded
      auto r = apply_edit(io, ApplyOp::Override, *src, work, bk, dd, dt);
      CHECK(!r.ok && f.writes == 0 && f.sd.empty() && r.error.find("changed since it was loaded") != std::string::npos); }
    { FakeSave f = fresh(); auto io = f.io();                                  // no change at all: refused before any backup
      auto r = apply_edit(io, ApplyOp::Override, *src, src->data, bk, dd, dt);
      CHECK(!r.ok && f.writes == 0 && f.sd.empty() && r.error.find("nothing to change") != std::string::npos); }
    { FakeSave f = fresh(); auto io = f.io();                                  // GameSettings is not a slot
      auto r = apply_edit(io, ApplyOp::Override, entries.back(), entries.back().data, bk, dd, dt);
      CHECK(!r.ok && f.writes == 0 && f.sd.empty()); }

    // append: next number (highest + 1, gaps are never filled), space check
    { FakeSave f = fresh(); f.files.erase("ffx_002"); auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Append, *src, work, bk, dd, dt);
      CHECK(r.ok && r.target == "ffx_005" && f.files.count("ffx_005") == 1 && f.files["ffx_003"] == src->data && inspect("ffx_005", f.files["ffx_005"]).gil == 5000000); }
    { FakeSave f = fresh(); f.free_bytes = 1000; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Append, *src, work, bk, dd, dt);
      CHECK(!r.ok && f.writes == 0 && r.error.find("free space") != std::string::npos); }
    { FakeSave f = fresh(); f.free_known = false; auto io = f.io();             // unknown free space does not block
      CHECK(apply_edit(io, ApplyOp::Append, *src, work, bk, dd, dt).ok); }
    { FakeSave f = fresh(); f.files["ffx_999"] = src->data; auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Append, *src, work, bk, dd, dt);
      CHECK(!r.ok && r.error.find("999") != std::string::npos); }

    // delete
    { FakeSave f = fresh(); auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Delete, *src, {}, bk, dd, dt);
      CHECK(r.ok && r.target == "ffx_003" && f.files.count("ffx_003") == 0 && f.files.size() == raw.size() - 1 && f.sd.count(bk) == 1);
      CHECK(verify_final(r.snapshot, ApplyOp::Delete, r.target, {}, f.view()).empty());
      CHECK(!verify_final(r.snapshot, ApplyOp::Delete, r.target, {}, FileList(raw.begin(), raw.end())).empty()); }
    { FakeSave f = fresh(); auto io = f.io();
      auto r = apply_edit(io, ApplyOp::Delete, entries.back(), {}, bk, dd, dt);
      CHECK(!r.ok && f.files.size() == raw.size() && f.sd.empty()); }
    // restore: single file, whole backup, GameSettings, and every refusal / failure
    {
        FileList backup = raw;                                           // the "backup" holds the original files
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.files["ffx_002"][200] ^= 1; auto io = f.io();            // two files differ now
          const auto modified2 = f.files["ffx_002"];
          FileList one = {{"ffx_001", load(dir + "/ffx_001")}};
          auto r = apply_restore(io, one, bk, dd, dt);
          CHECK(r.ok && r.committed && r.restored.size() == 1 && r.restored[0] == "ffx_001" && f.commits == 1);
          CHECK(f.files["ffx_001"] == load(dir + "/ffx_001"));             // restored
          CHECK(f.files["ffx_002"] == modified2);                          // the other modified file is NOT touched by a single-file restore
          CHECK(verify_final_restore(r.snapshot, one, f.view()).empty()); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.files["ffx_003"] = work; auto io = f.io();               // whole backup
          auto r = apply_restore(io, backup, bk, dd, dt);
          CHECK(r.ok && r.restored.size() == 2);                           // only the two that differed are written
          for (auto& b : backup) CHECK(f.files[b.first] == b.second);
          CHECK(f.sd.count(bk) == 1);
          { std::ofstream z("build-host/prerestore.zip", std::ios::binary); z.write((const char*)f.sd[bk].data(), f.sd[bk].size()); }
          CHECK(std::system("rm -rf build-host/pr && mkdir build-host/pr && unzip -q build-host/prerestore.zip -d build-host/pr") == 0);
          CHECK(load("build-host/pr/ffx_001") == work); }                  // the pre-restore backup holds the state BEFORE the restore
        { FakeSave f = fresh(); f.files["GameSettings"][10] ^= 1; auto io = f.io();                                     // GameSettings is allowed
          FileList gs = {{"GameSettings", load(dir + "/GameSettings")}};
          CHECK(apply_restore(io, gs, bk, dd, dt).ok && f.files["GameSettings"] == gs[0].second); }
        { FakeSave f = fresh(); auto io = f.io();                                                                       // identical: nothing to do
          auto r = apply_restore(io, backup, bk, dd, dt);
          CHECK(!r.ok && f.writes == 0 && f.sd.empty() && r.error.find("nothing to restore") != std::string::npos); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; auto io = f.io();                                            // a file that is missing now gets added back
          f.files.erase("ffx_004");
          FileList two = {{"ffx_004", load(dir + "/ffx_004")}};
          CHECK(apply_restore(io, two, bk, dd, dt).ok && f.files.count("ffx_004") == 1); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.free_bytes = 100; f.files.erase("ffx_004"); auto io = f.io();   // adding a file needs room
          FileList two = {{"ffx_004", load(dir + "/ffx_004")}};
          auto r = apply_restore(io, two, bk, dd, dt); CHECK(!r.ok && r.error.find("free space") != std::string::npos && f.writes == 0); }
        FileList evil = {{"../evil", {1}}}, odd = {{"ffx_001", {1, 2, 3}}}, nonslot = {{"notes.txt", {1}}};
        { FakeSave f = fresh(); auto io = f.io();
          CHECK(!apply_restore(io, evil, bk, dd, dt).ok && !apply_restore(io, odd, bk, dd, dt).ok && !apply_restore(io, nonslot, bk, dd, dt).ok && !apply_restore(io, {}, bk, dd, dt).ok);
          CHECK(f.writes == 0 && f.sd.empty()); }
        const FileList one = {{"ffx_001", load(dir + "/ffx_001")}};
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.fail_backup = true; auto io = f.io();
          auto r = apply_restore(io, one, bk, dd, dt); CHECK(!r.ok && f.writes == 0 && f.commits == 0 && f.files["ffx_001"] == work); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.fail_write = true; auto io = f.io();
          auto r = apply_restore(io, one, bk, dd, dt); CHECK(!r.ok && f.commits == 0 && f.files["ffx_001"] == work && f.sd.count(bk) == 1); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.corrupt_after_write = true; auto io = f.io();
          auto r = apply_restore(io, one, bk, dd, dt); CHECK(!r.ok && f.commits == 0 && r.error.find("Verification failed") != std::string::npos && f.files["ffx_001"] == work); }
        { FakeSave f = fresh(); f.files["ffx_001"] = work; f.fail_commit = true; auto io = f.io();
          auto r = apply_restore(io, one, bk, dd, dt); CHECK(!r.ok && !r.committed && f.files["ffx_001"] == work); }
    }
    CHECK(std::string(apply_op_name(ApplyOp::Override)) == "override" && std::string(apply_op_name(ApplyOp::Append)) == "append" && std::string(apply_op_name(ApplyOp::Delete)) == "delete");
}

static void test_upload_pieces() {
    // base64 (RFC 4648 vectors)
    auto b64 = [](const char* t) { return base64_encode((const uint8_t*)t, std::strlen(t)); };
    CHECK(b64("") == "" && b64("f") == "Zg==" && b64("fo") == "Zm8=" && b64("foo") == "Zm9v");
    CHECK(b64("foob") == "Zm9vYg==" && b64("fooba") == "Zm9vYmE=" && b64("foobar") == "Zm9vYmFy");

    // config
    Config c; std::string err;
    CHECK(parse_config("{\"github_repo\":\"me/repo\", \"github_token\": \"tok\", \"extra\": 5, \"flag\": true}", c, err));
    CHECK(c.github_repo == "me/repo" && c.github_token == "tok" && c.branch == "inbox" && c.inbox_dir == "inbox");
    CHECK(parse_config("{\"github_repo\":\"a/b\",\"github_token\":\"t\",\"inbox_dir\":\"x/y/\",\"api_base\":\"http://h:1/\"}", c, err));
    CHECK(c.inbox_dir == "x/y" && c.api_base == "http://h:1");
    // every key is optional now: a config with only some keys parses, upload_ready() says what is missing
    CHECK(parse_config("{\"github_repo\":\"norepo\",\"github_token\":\"t\"}", c, err) && !c.upload_ready() && c.upload_missing().find("owner/name") != std::string::npos);
    CHECK(parse_config("{\"github_repo\":\"a/b\"}", c, err) && !c.upload_ready() && c.upload_missing() == "github_token");
    CHECK(parse_config("{}", c, err) && !c.upload_ready() && c.upload_missing() == "github_repo, github_token" && c.save_mode == SaveMode::Safe);
    CHECK(parse_config("{\"save_mode\": \"override\"}", c, err) && c.save_mode == SaveMode::Override && c.save_mode_set && !c.upload_ready() && c.warnings.empty());
    CHECK(parse_config("{}", c, err) && !c.save_mode_set);
    CHECK(parse_config("{\"save_mode\":\"APPEND\",\"github_repo\":\"a/b\",\"github_token\":\"t\"}", c, err) && c.save_mode == SaveMode::Append && c.upload_ready());
    CHECK(parse_config("{\"save_mode\":\"overide\"}", c, err) && c.save_mode == SaveMode::Safe && c.warnings.size() == 1);   // typo never selects a write mode
    CHECK(parse_config("{\"save_mode\": 3}", c, err) && c.save_mode == SaveMode::Safe && c.warnings.size() == 1);
    CHECK(std::string(save_mode_name(SaveMode::Safe)) == "safe" && std::string(save_mode_name(SaveMode::Override)) == "override" && std::string(save_mode_name(SaveMode::Append)) == "append");
    // save_mode plays no part in upload readiness
    CHECK(parse_config("{\"save_mode\":\"append\",\"github_repo\":\"a/b\",\"github_token\":\"t\"}", c, err) && c.upload_ready());
    CHECK(parse_config("{\"save_mode\":\"nonsense\",\"github_repo\":\"a/b\",\"github_token\":\"t\"}", c, err) && c.upload_ready());
    CHECK(!parse_config("not json", c, err));
    CHECK(!parse_config("{\"github_repo\":\"a/b\",\"github_token\":", c, err));

    // set_save_mode_in_json: only save_mode changes, everything else (token!) stays byte-for-byte
    {
        std::string out, e2;
        CHECK(set_save_mode_in_json("", SaveMode::Override, out, e2) && out == "{\n  \"save_mode\": \"override\"\n}\n");
        CHECK(set_save_mode_in_json("  \n ", SaveMode::Append, out, e2) && out == "{\n  \"save_mode\": \"append\"\n}\n");
        CHECK(set_save_mode_in_json("{}", SaveMode::Override, out, e2) && out == "{\n  \"save_mode\": \"override\"\n}");
        const std::string full = "{\n  \"github_repo\": \"a/b\",\n  \"github_token\": \"github_pat_SECRET\",\n  \"save_mode\": \"safe\",\n  \"branch\": \"main\"\n}\n";
        CHECK(set_save_mode_in_json(full, SaveMode::Append, out, e2));
        std::string expect = full; expect.replace(expect.find("\"safe\""), 6, "\"append\"");
        CHECK(out == expect);                                                    // one value replaced, nothing else touched
        CHECK(set_save_mode_in_json(out, SaveMode::Append, out, e2) && out == expect);   // idempotent
        const std::string nokey = "{\"github_repo\":\"a/b\",\"github_token\":\"github_pat_SECRET\"}";
        CHECK(set_save_mode_in_json(nokey, SaveMode::Override, out, e2));
        CHECK(out.find("\"github_token\":\"github_pat_SECRET\"") != std::string::npos && out.find("\"github_repo\":\"a/b\"") != std::string::npos);
        CHECK(parse_config(out, c, err) && c.save_mode == SaveMode::Override && c.upload_ready() && c.github_token == "github_pat_SECRET");
        CHECK(set_save_mode_in_json("{\"save_mode\": 3, \"x\": \"y\"}", SaveMode::Safe, out, e2) && out == "{\"save_mode\": \"safe\", \"x\": \"y\"}");
        CHECK(set_save_mode_in_json("{\"save_mode\":\"overide\"}", SaveMode::Safe, out, e2) && out == "{\"save_mode\":\"safe\"}");   // typo repaired
        CHECK(set_save_mode_in_json("{\"save_mode\":\"a\",\"save_mode\":\"b\"}", SaveMode::Append, out, e2) && out == "{\"save_mode\":\"append\",\"save_mode\":\"append\"}");
        CHECK(!set_save_mode_in_json("not json", SaveMode::Safe, out, e2) && e2.find("not valid JSON") != std::string::npos);
        CHECK(!set_save_mode_in_json("{\"github_token\": \"abc", SaveMode::Safe, out, e2));   // truncated file is never overwritten
    }

    // GitHub upload request + status mapping (fake HTTP)
    Config cfg; cfg.github_repo = "me/repo"; cfg.github_token = "SECRET"; cfg.author_name = "yurigm1"; cfg.author_email = "1+yurigm1@users.noreply.github.com";
    HttpRequest seen; long status = 201; std::string body;
    HttpFn fake = [&](const HttpRequest& r) { seen = r; HttpResponse x; x.status = status; x.body = body; return x; };
    std::string res;
    std::vector<uint8_t> payload = {'h', 'i'};
    CHECK(github_put_file(cfg, "diag-1.zip", payload, "diagnostics \"x\"", fake, res) && res == "inbox/diag-1.zip");
    CHECK(seen.method == "PUT" && seen.url == "https://api.github.com/repos/me/repo/contents/inbox/diag-1.zip");
    CHECK(seen.body.find("\"content\":\"aGk=\"") != std::string::npos);
    CHECK(seen.body.find("\"branch\":\"inbox\"") != std::string::npos && seen.body.find("\"committer\":{\"name\":\"yurigm1\"") != std::string::npos);
    CHECK(seen.body.find("diagnostics \\\"x\\\"") != std::string::npos);  // message is JSON-escaped
    bool auth = false; for (auto& h : seen.headers) if (h.first == "Authorization" && h.second == "Bearer SECRET") auth = true;
    CHECK(auth);
    status = 401; CHECK(!github_put_file(cfg, "a.zip", payload, "m", fake, res) && res.find("401") != std::string::npos);
    status = 403; body = "{\"message\":\"Resource not accessible by personal access token\"}";
    CHECK(!github_put_file(cfg, "a.zip", payload, "m", fake, res) && res.find("Contents") != std::string::npos && res.find("Resource not accessible") != std::string::npos);
    status = 404; CHECK(!github_put_file(cfg, "a.zip", payload, "m", fake, res) && res.find("404") != std::string::npos);
    status = 422; body = "{\"message\":\"sha wasn't supplied\"}"; CHECK(!github_put_file(cfg, "a.zip", payload, "m", fake, res) && res.find("sha") != std::string::npos);
    // credentials check (GET, read only)
    status = 200; body = "{}";
    CHECK(github_check_repo(cfg, fake, res) && res.find("Credentials OK") != std::string::npos && res.find("Write access") != std::string::npos);
    CHECK(seen.method == "GET" && seen.url == "https://api.github.com/repos/me/repo/branches/inbox" && seen.body.empty());
    status = 401; CHECK(!github_check_repo(cfg, fake, res) && res.find("401") != std::string::npos);
    status = 404; CHECK(!github_check_repo(cfg, fake, res) && res.find("404") != std::string::npos);
    { Config none; CHECK(!github_check_repo(none, fake, res) && res.find("github_repo") != std::string::npos); }
    HttpFn down = [](const HttpRequest&) { HttpResponse x; x.error = "could not resolve host"; return x; };
    CHECK(!github_put_file(cfg, "a.zip", payload, "m", down, res) && res.find("resolve host") != std::string::npos);
    CHECK(!github_put_file(cfg, "../evil.zip", payload, "m", fake, res));  // unsafe names are refused
    CHECK(diag_zip_name("0.2.0-dev.abc+1", 2026, 11, 26, 9, 5, 7) == "diag-20261126-090507-0.2.0-dev.abc-1.zip");

    // diagnostics collection: newest first, only .log/.bin, caps respected, bundle is a valid zip
    std::map<std::string, std::vector<std::string>> dirs = {
        {"atmosphere/crash_reports", {"0100_a.log", "0200_b.log", "dumps", "0300_c.txt"}},
        {"atmosphere/fatal_errors", {"report_1.bin"}},
        {"switch/ffsm/ffxsm/logs", {"ffxsm.log", "ffxsm.log.old"}}};
    SdAccess sd;
    sd.list = [&](const std::string& d, std::vector<std::string>& n) { auto it = dirs.find(d); if (it == dirs.end()) return false; n = it->second; return true; };
    sd.read = [&](const std::string& p, std::vector<uint8_t>& d) { d.assign(p.begin(), p.end()); return p.find("dumps") == std::string::npos; };
    std::string summary;
    auto files = collect_diagnostics(sd, summary);
    CHECK(files.size() == 5);
    CHECK(files[0].zip_name == "crash_reports/0200_b.log" && files[1].zip_name == "crash_reports/0100_a.log");
    CHECK(summary.find("2 crash reports") != std::string::npos && summary.find("1 fatal error") != std::string::npos);
    CHECK(collect_diagnostics(sd, summary, 2).size() == 2);
    uint16_t dd, dt; dos_datetime(2026, 11, 26, 9, 5, 7, dd, dt);
    auto zipbytes = build_diag_zip(files, dd, dt);
    { std::ofstream f("build-host/diag.zip", std::ios::binary); f.write((const char*)zipbytes.data(), zipbytes.size()); }
    CHECK(std::system("unzip -tq build-host/diag.zip >/dev/null") == 0);

    // clear_reports: only *.log in crash/fatal report dirs and *.bin in fatal_errors; never sub-dirs, other files or the app log
    {
        std::map<std::string, std::vector<std::string>> d2 = {
            {"atmosphere/crash_reports", {"0100_a.log", "0200_b.log", "readme.txt"}},
            {"atmosphere/fatal_reports", {"0300_c.log"}},
            {"atmosphere/fatal_errors", {"report_1.bin", "report_2.bin", "keep.txt"}},
            {"switch/ffsm/ffxsm/logs", {"ffxsm.log"}},
            {"switch/other", {"keep.log"}}};
        SdAccess s2;
        s2.list = [&](const std::string& d, std::vector<std::string>& n) { auto it = d2.find(d); if (it == d2.end()) return false; n = it->second; return true; };
        s2.remove = [&](const std::string& path) {
            const size_t cut = path.rfind('/');
            auto& v = d2[path.substr(0, cut)];
            const std::string name = path.substr(cut + 1);
            for (size_t i = 0; i < v.size(); ++i) if (v[i] == name) { v.erase(v.begin() + i); return true; }
            return false;
        };
        std::string sum2;
        CHECK(clear_reports(s2, sum2) && sum2 == "removed 5 report files");
        CHECK(d2["atmosphere/crash_reports"].size() == 1 && d2["atmosphere/crash_reports"][0] == "readme.txt");
        CHECK(d2["atmosphere/fatal_reports"].empty() && d2["atmosphere/fatal_errors"].size() == 1);
        CHECK(d2["switch/ffsm/ffxsm/logs"].size() == 1 && d2["switch/other"].size() == 1);
        SdAccess ro = s2; ro.remove = nullptr;
        CHECK(!clear_reports(ro, sum2));
        SdAccess bad = s2; bad.remove = [](const std::string&) { return false; };
        d2["atmosphere/crash_reports"] = {"x.log"};
        CHECK(!clear_reports(bad, sum2) && sum2.find("could not be deleted") != std::string::npos);
    }
}

static void test_item_types(const std::vector<uint8_t>& ffx, std::vector<uint8_t> f2) {
    auto d = ffx;
    auto items = list_items(GameKind::FFX, d);
    CHECK(items.size() >= 2 && !item_types(GameKind::FFX).empty());
    int s0 = items[0].slot; uint8_t q0 = items[0].qty; uint16_t other = items[1].id;
    CHECK(set_item_type(GameKind::FFX, d, s0, other) == ItemTypeResult::Duplicate);  // already in another slot
    CHECK(set_item_type(GameKind::FFX, d, s0, 0x7777) == ItemTypeResult::UnknownItem);
    CHECK(set_item_type(GameKind::FFX, d, 999, 0x2000) == ItemTypeResult::BadSlot);
    CHECK(d == ffx);  // refused changes touch nothing
    uint16_t free_id = 0;
    for (const auto& t : item_types(GameKind::FFX)) {
        bool used = false;
        for (const auto& it : items) used = used || it.id == t.id;
        if (!used) { free_id = t.id; break; }
    }
    CHECK(free_id != 0);
    CHECK(set_item_type(GameKind::FFX, d, s0, free_id) == ItemTypeResult::Ok);
    auto after = list_items(GameKind::FFX, d);
    CHECK(after[0].id == free_id && after[0].qty == q0 && after.size() == items.size());
    auto ch = describe_changes(GameKind::FFX, ffx, d);
    CHECK(ch.size() == 1 && ch[0].label == "Item slot " + std::to_string(s0 + 1));

    // every slot is listed; an empty slot can be given an item (quantity kItemQtyNewSlot), duplicates still refused
    auto e = ffx;
    auto all = list_item_slots(GameKind::FFX, e);
    CHECK(item_capacity(GameKind::FFX) == 112 && item_capacity(GameKind::FFX2) == 68);
    CHECK(all.size() == item_capacity(GameKind::FFX));  // the fixture has nothing past slot 112
    int empty_slot = -1;
    size_t empties = 0;
    for (const auto& s : all)
        if (s.empty) { empties++; if (empty_slot < 0) empty_slot = s.slot; CHECK(s.name == "Empty"); }
    CHECK(empties + items.size() == all.size() && empty_slot >= 0);
    CHECK(set_item_type(GameKind::FFX, e, empty_slot, other) == ItemTypeResult::Duplicate && e == ffx);
    CHECK(!set_item_qty(GameKind::FFX, e, empty_slot, 5) && e == ffx);  // an empty slot has no quantity to change
    CHECK(set_item_type(GameKind::FFX, e, empty_slot, free_id) == ItemTypeResult::Ok);
    auto filled = list_item_slots(GameKind::FFX, e)[static_cast<size_t>(empty_slot)];
    CHECK(!filled.empty && filled.id == free_id && filled.qty == kItemQtyNewSlot);
    CHECK(list_items(GameKind::FFX, e).size() == items.size() + 1);
    {   // the filled slot is a pending change ("Empty" before); the other way round the slot is emptied
        const std::string slot_label = "Item slot " + std::to_string(empty_slot + 1);
        const std::string item_text = filled.name + " x" + std::to_string(kItemQtyNewSlot);
        auto fc = describe_changes(GameKind::FFX, ffx, e);
        CHECK(fc.size() == 1 && format_change(fc[0]) == slot_label + ": Empty > " + item_text);
        auto rc = describe_changes(GameKind::FFX, e, ffx);
        CHECK(rc.size() == 1 && format_change(rc[0]) == slot_label + ": " + item_text + " > Empty");
        HistoryRecord hr, back;  // history keeps the line as is
        hr.changes.push_back(format_change(fc[0]));
        CHECK(parse_history(format_history(hr), back) && back.changes == hr.changes);
    }
    {
        auto s2 = list_item_slots(GameKind::FFX2, f2);
        CHECK(s2.size() == item_capacity(GameKind::FFX2));
        int es = -1;
        for (const auto& s : s2) if (s.empty) { es = s.slot; break; }
        uint16_t fid = 0;
        for (const auto& t : item_types(GameKind::FFX2)) {
            bool used = false;
            for (const auto& s : s2) used = used || (!s.empty && s.id == t.id);
            if (!used) { fid = t.id; break; }
        }
        CHECK(es >= 0 && fid != 0 && set_item_type(GameKind::FFX2, f2, es, fid) == ItemTypeResult::Ok);
        CHECK(list_item_slots(GameKind::FFX2, f2)[static_cast<size_t>(es)].qty == kItemQtyNewSlot);
    }
}

static void test_album_and_flags() {
    Config c; std::string err;
    CHECK(parse_config("{}", c, err) && !c.diag_include_album);
    CHECK(parse_config("{\"diag_include_album\": true}", c, err) && c.diag_include_album);
    CHECK(parse_config("{\"diag_include_album\": 1, \"github_repo\":\"a/b\"}", c, err) && c.diag_include_album && c.github_repo == "a/b");
    CHECK(parse_config("{\"diag_include_album\": \"true\"}", c, err) && c.diag_include_album);
    CHECK(parse_config("{\"diag_include_album\": false}", c, err) && !c.diag_include_album);
    CHECK(parse_config("{\"diag_include_album\": 0}", c, err) && !c.diag_include_album);
    CHECK(parse_config("{\"diag_include_album\": \"maybe\"}", c, err) && !c.diag_include_album);

    CHECK(c.diag_include_album_count == 6 && !c.diag_include_cur_saves);
    CHECK(parse_config("{\"diag_include_album_count\": 12, \"diag_include_cur_saves\": true}", c, err) && c.diag_include_album_count == 12 && c.diag_include_cur_saves);
    CHECK(parse_config("{\"diag_include_album_count\": \"9\"}", c, err) && c.diag_include_album_count == 9);
    CHECK(parse_config("{\"diag_include_album_count\": 0}", c, err) && c.diag_include_album_count == 1);
    CHECK(parse_config("{\"diag_include_album_count\": 500}", c, err) && c.diag_include_album_count == kMaxAlbumCount);
    CHECK(parse_config("{\"diag_include_album_count\": \"lots\"}", c, err) && c.diag_include_album_count == 6);
    CHECK(parse_config("{\"diag_include_cur_saves\": 0}", c, err) && !c.diag_include_cur_saves);
    { // generic key writer: only that key changes, everything else is byte-for-byte
        std::string out;
        CHECK(set_key_in_json("{\n  \"github_token\": \"secret\",\n  \"diag_include_album\": false\n}\n", "diag_include_album", "true", out, err));
        CHECK(out == "{\n  \"github_token\": \"secret\",\n  \"diag_include_album\": true\n}\n");
        CHECK(set_key_in_json("{\"a\": \"b\"}", "diag_include_album_count", "9", out, err) && out.find("\"diag_include_album_count\": 9") != std::string::npos && out.find("\"a\": \"b\"") != std::string::npos);
        CHECK(set_key_in_json("", "diag_include_cur_saves", "true", out, err) && parse_config(out, c, err) && c.diag_include_cur_saves);
        CHECK(!set_key_in_json("{not json", "x", "1", out, err));
    }

    std::map<std::string, std::vector<std::string>> dirs = {
        {"Nintendo/Album", {"2025", "2026"}}, {"Nintendo/Album/2026", {"10", "11"}},
        {"Nintendo/Album/2026/11", {"01", "27"}}, {"Nintendo/Album/2026/11/27", {"20261127100000-a.jpg", "20261127110000-b.jpg", "x.mp4"}},
        {"Nintendo/Album/2026/11/01", {"20261101000000-c.jpg"}}};
    SdAccess sd;
    sd.list_dirs = [&](const std::string& d, std::vector<std::string>& n) { auto it = dirs.find(d); if (it == dirs.end()) return false; n = it->second; return true; };
    sd.list = sd.list_dirs;
    sd.read = [](const std::string& p, std::vector<uint8_t>& d) { d.assign(p.begin(), p.end()); return true; };
    std::string summary;
    auto a = collect_album(sd, summary, 2);
    CHECK(a.size() == 2 && a[0].zip_name == "album/20261127110000-b.jpg" && a[1].zip_name == "album/20261127100000-a.jpg");  // newest first, no videos
    CHECK(collect_album(sd, summary, 9).size() == 3);
    CHECK(collect_album(SdAccess{}, summary).empty());
    CHECK(collect_diagnostics(sd, summary).empty());  // the normal bundle never carries screenshots
}

int main(int argc, char** argv) {
    mkdir_build_host();
    test_album_and_flags();
    // Quirk: table entry 255 is 0 -> a byte stream hitting it must differ from stock CRC.
    CHECK(crc16_game(nullptr, 0) == 0x0000);  // init 0xFFFF, final NOT

    CHECK(group_digits(0) == "0" && group_digits(999) == "999" && group_digits(1000) == "1.000" && group_digits(9999999, ',') == "9,999,999");
    { unsigned long long v = 0;
      CHECK(parse_amount("9.999.999", v) && v == 9999999);
      CHECK(parse_amount("9,999,999", v) && v == 9999999);
      CHECK(parse_amount(" 12 345 ", v) && v == 12345 && parse_amount("0", v) && v == 0);
      CHECK(!parse_amount("", v) && !parse_amount("12a", v) && !parse_amount("-5", v) && !parse_amount(".,", v));
      CHECK(!parse_amount("99999999999999999999999", v)); }
    { // history record: round trip, tolerant parsing, safe names
        HistoryRecord r;
        r.date_utc = "2026-11-26 19:00:00 UTC"; r.date_local = "2026-11-26 16:00:00"; r.app = "0.3.0"; r.user = "Yu";
        r.action = "edit"; r.mode = "safe"; r.source = "ffx_003 (FFX slot 3, 91:38:31)";
        r.target = "modded/ffxsm_modded_x.zip (new slot ffx_005)"; r.backup = ""; r.result = "OK";
        r.changes = {"Gil: 6.911.786 > 9.999.999", "Item (Potion): 45 > 98"};
        r.files = {"ffx_005", "ffx_006"};
        std::string txt = format_history(r);
        HistoryRecord q;
        CHECK(parse_history(txt, q) && q.mode == "safe" && q.user == "Yu" && q.result == "OK" && q.backup == "-");
        CHECK(q.changes.size() == 2 && q.changes[0] == "Gil: 6.911.786 > 9.999.999" && q.changes[1] == "Item (Potion): 45 > 98");
        CHECK(q.source == r.source && q.target == r.target && q.date_utc == r.date_utc);
        CHECK(q.files.size() == 2 && q.files[0] == "ffx_005" && q.files[1] == "ffx_006");
        { HistoryRecord e2; CHECK(parse_history(format_history(e2), e2) && e2.files.empty()); }   // no files
        CHECK(parse_history("ffxsm history 1\nuser: A\nchanges:\n", q) && q.files.empty());      // old record without the key
        CHECK(!parse_history("", q) && !parse_history("hello\nworld", q));
        CHECK(parse_history("ffxsm history 1\nfuture_key: x\nresult: FAILED: disk full\nchanges:\n", q) && q.result == "FAILED: disk full" && q.changes.empty());
        CHECK(parse_history("ffxsm history 1\r\nuser: A\r\nchanges:\r\nGil: 1 > 2\r\n", q) && q.user == "A" && q.changes.size() == 1);
        CHECK(history_file_name(2026, 11, 26, 9, 5, 7, "edit", "ffx_003") == "20261126-090507_edit_ffx_003.txt");
        CHECK(safe_path_component("A/B:C*?") == "A_B_C__" && safe_path_component("") == "_" && safe_path_component("...") == "_");
        CHECK(safe_path_component(std::string(80, 'x')).size() == 40);
    }
    test_upload_pieces();
    CHECK(format_playtime(321445) == "89:17:25");
    CHECK(inspect("config", {}).game == GameKind::Unknown);
    CHECK(inspect("ffx_001", std::vector<uint8_t>(10)).game == GameKind::Unknown);  // wrong size

    if (argc > 1) {
        std::string dir = argv[1];
        struct K { const char* name; GameKind g; uint16_t crc; uint32_t gil, secs; int slot; } known[] = {
            {"ffx_001", GameKind::FFX, 0x094e, 7010710, 321445, 1},      {"ffx_002", GameKind::FFX, 0x4e4a, 7477064, 298753, 2},
            {"ffx_003", GameKind::FFX, 0x733d, 6911786, 329911, 3},      {"ffx_004", GameKind::FFX, 0x4c59, 6904758, 327779, 4},
            {"ffx2_main_001", GameKind::FFX2, 0x28c3, 1901, 1541, 1},
        };
        test_item_types(load(dir + "/ffx_001"), load(dir + "/ffx2_main_001"));
        for (auto& k : known) {
            auto d = load(dir + "/" + k.name);
            ffxsm::SaveInfo si = inspect(k.name, d);
            CHECK(si.game == k.g);
            CHECK(si.valid);
            CHECK(si.computed == k.crc);
            CHECK(si.gil == k.gil);
            CHECK(si.playtime_sec == k.secs);
            CHECK(si.slot == k.slot);

            // fix_crc on an untouched save must be a byte-identical no-op.
            auto copy = d;
            CHECK(fix_crc(k.g, copy));
            CHECK(copy == d);

            // Edit one body byte: only that byte + the two CRC copies may change.
            auto e = d;
            e[0x100] ^= 0x01;
            CHECK(!inspect(k.name, e).valid);
            CHECK(fix_crc(k.g, e));
            CHECK(inspect(k.name, e).valid);
            const Layout& l = layout_for(k.g);
            for (size_t i = 0; i < d.size(); ++i) {
                bool allowed = i == 0x100 || i == l.hdr_crc || i == l.hdr_crc + 1 ||
                               i == l.foot_crc || i == l.foot_crc + 1;
                if (!allowed) CHECK(d[i] == e[i]);
            }
        }
        test_edits(dir);
        test_apply(dir);

        // describe_changes: Gil first, then items by slot; nothing when equal
        {
            auto d = load(dir + "/ffx_001");
            CHECK(describe_changes(GameKind::FFX, d, d).empty());
            auto e = d;
            auto items = list_items(GameKind::FFX, d);
            CHECK(set_gil(GameKind::FFX, e, 9999999));
            CHECK(set_item_qty(GameKind::FFX, e, items[2].slot, 7));
            CHECK(set_item_qty(GameKind::FFX, e, items[0].slot, 98));
            auto ch = describe_changes(GameKind::FFX, d, e);
            CHECK(ch.size() == 3);
            CHECK(format_change(ch[0]) == "Gil: 7.010.710 > 9.999.999");
            CHECK(format_change(ch[1]) == "Item (Potion): 43 > 98");        // slot order, not edit order
            CHECK(format_change(ch[2]) == "Item (X-Potion): 28 > 7");
        }

        // sorted entries + modded zip
        std::vector<std::pair<std::string, std::vector<uint8_t>>> raw;
        for (const char* n : {"GameSettings", "ffx2_main_001", "ffx_004", "ffx_001", "ffx_003", "ffx_002"})
            raw.push_back({n, load(dir + "/" + n)});
        auto entries = make_entries(raw);
        std::string order;
        for (auto& e : entries) order += e.name + " ";
        CHECK(order == "ffx_001 ffx_002 ffx_003 ffx_004 ffx2_main_001 GameSettings ");
        const SaveEntry& src = entries[2];  // ffx_003
        auto work = src.data;
        CHECK(set_gil(GameKind::FFX, work, 123456) && set_item_qty(GameKind::FFX, work, list_items(GameKind::FFX, work)[0].slot, 99));
        uint16_t dd2, dt2; dos_datetime(2026, 11, 26, 12, 0, 0, dd2, dt2);
        auto mr = build_modded_zip(entries, src, work, dd2, dt2);
        CHECK(mr.ok && mr.slot == "ffx_005");
        { std::ofstream f("build-host/modded.zip", std::ios::binary); f.write((const char*)mr.zip.data(), mr.zip.size()); }
        CHECK(std::system("unzip -tq build-host/modded.zip >/dev/null") == 0);
        CHECK(std::system("rm -rf build-host/mz && mkdir build-host/mz && unzip -q build-host/modded.zip -d build-host/mz") == 0);
        for (auto& e : entries) CHECK(load("build-host/mz/" + e.name) == e.data);  // originals untouched
        ffxsm::SaveInfo ni = inspect("ffx_005", load("build-host/mz/ffx_005"));
        CHECK(ni.valid && ni.gil == 123456);
        CHECK(!build_modded_zip(entries, entries.back(), work, dd2, dt2).ok);  // GameSettings is not a slot
        CHECK(modded_zip_name(2026, 11, 26, 9, 5, 7) == "ffxsm_modded_20261126-090507.zip");
    } else {
        std::printf("note: no fixture dir given, real-save tests skipped\n");
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}

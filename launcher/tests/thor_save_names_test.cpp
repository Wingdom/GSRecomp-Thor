// Thor fork: thor_save_names.h, the romhack save names and their migration.
// Build and run from the repository root (inside gsbuild):
//   g++ -std=c++20 -O1 -I launcher -I engine/src/gba -I engine/src
//       launcher/tests/thor_save_names_test.cpp engine/src/gba/sha1.cpp
//       engine/src/gba/file_replace.cpp -o work/tmp/thor_save_names_test
//   work/tmp/thor_save_names_test [path/to/Reloaded-1.83a.gba]
// The ROM (optional) is for the renamed-ROM import case; without it that case
// is skipped. Exit 0 when every check passes.
#include "collection_storage.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include "sha1.h"

namespace gsr_launcher {
bool sha1_file(const std::filesystem::path& path, std::string* out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    *out = gba::sha1(bytes.data(), bytes.size()).hex();
    return true;
}
}  // namespace gsr_launcher

namespace {
namespace fs = std::filesystem;
using namespace gsr_collection;
int g_failed = 0, g_passed = 0;
void check(bool ok, const std::string& what) {
    (ok ? g_passed : g_failed)++;
    if (!ok) std::printf("FAIL %s\n", what.c_str());
}
fs::path u8(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }
std::string sha(const fs::path& p) { std::string s; gsr_launcher::sha1_file(p, &s); return s; }
int revision(int game, const char* code) {
    const auto& g = gsr_launcher::kGames[game];
    for (int r = 0; r < gsr_launcher::rom_revision_count(g); ++r)
        if (std::string(g.rom_codes[r]) == code) return r;
    return -1;
}
// A savestate-like file: GBAS header naming `rom_sha1`, then `body`.
void state(const fs::path& p, const std::string& rom_sha1, const std::string& body) {
    std::ofstream o(p, std::ios::binary);
    o << "GBAS" << std::string("\x01\0\0\0", 4) << rom_sha1 << body;
}
void file(const fs::path& p, const std::string& body) { std::ofstream(p, std::ios::binary) << body; }
void age(const fs::path& p, int seconds_ago) {
    fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::seconds(seconds_ago));
}
// Every file under `root` (but logs/): name -> sha1 + time.
std::map<std::string, std::string> snapshot(const fs::path& root) {
    std::map<std::string, std::string> out;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        if (!e.is_regular_file()) continue;
        const auto rel = e.path().lexically_relative(root).generic_string();
        if (rel.rfind("logs/", 0) == 0) continue;
        out[rel] = sha(e.path()) + " " + std::to_string(fs::last_write_time(e.path()).time_since_epoch().count());
    }
    return out;
}
std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
struct Root {
    fs::path dir;
    explicit Root(const std::string& name) {
        dir = fs::temp_directory_path() / ("thor-save-names-" + name + "-" + std::to_string(std::random_device{}()));
        fs::create_directories(dir / "Saves");
        fs::create_directories(dir / "ROMs");
    }
    ~Root() { std::error_code ec; fs::remove_all(dir, ec); }
    fs::path saves(const std::string& name) const { return dir / "Saves" / u8(name); }
    std::string log() const { return read(dir / "logs" / "save-migration.log"); }
};
const std::string kRl = "448e73f566679fa87980d0eb46b32f395fbc231d";   // TBS Reloaded 1.83a
const std::string kDv = "c88300c6e88167fc73ca182b5ffb80cfa5077a34";   // TBS Dawn of Djinn Veteran

void names() {
    using thor_saves::family_name;
    const std::pair<const char*, const char*> cases[] = {
        {"Reloaded 1.83a", "Reloaded"}, {"Reloaded 1.83", "Reloaded"}, {"Reloaded 1.84", "Reloaded"},
        {"Reloaded v1.84", "Reloaded"}, {"Dawn of Djinn 2.0.5 Casual", "Dawn of Djinn Casual"},
        {"Dawn of Djinn 2.0.5 Veteran", "Dawn of Djinn Veteran"}, {"Jenna Edition 1.0.0 Modern", "Jenna Edition Modern"},
        {"Maheo Hack 2.0", "Maheo Hack"}, {"Polish Balance Age 1.34hf", "Polish Balance Age"}, {"1.0", "Romhack"}};
    for (const auto& [in, want] : cases) check(family_name(in) == want, std::string("family_name ") + in + " -> " + family_name(in));
    const fs::path root = "/collection";
    for (int g = 0; g < 2; ++g) {
        const auto& game = gsr_launcher::kGames[g];
        std::set<std::string> stems;
        for (int r = 0; r < gsr_launcher::rom_revision_count(game); ++r) {
            const std::string stem = thor_saves::save_stem(game, r);
            const auto upstream = storage_detail::named_paths(root, storage_detail::revision_stem(game, r));
            const auto files = managed_paths(root, game.stem, r);
            check(files.rom == upstream.rom, stem + ": ROM keeps upstream's name");
            if (!gsr_launcher::rom_is_romhack(game, r)) {
                check(files.save == upstream.save && files.state_base == upstream.state_base, stem + ": not a romhack, unchanged");
            } else {
                check(stem == std::string(game.stem) + " (" + family_name(game.rom_names[r]) + ")", stem + ": family name");
                check(stem.find('.') == std::string::npos && !u8(stem).has_extension(), stem + ": no dot");
                check(files.save == root / "Saves" / u8(stem + ".sav") && files.state_base == root / "Saves" / u8(stem),
                      stem + ": saves by family");
                check(stems.insert(stem).second, stem + ": one family per romhack");
            }
        }
        // Stock stays byte for byte upstream's.
        check(managed_paths(root, game.stem, 0).save == root / "Saves" / u8(std::string(game.stem) + ".sav"), "stock .sav");
    }
    check(thor_saves::save_stem(gsr_launcher::kGames[0], revision(0, "rl")) == "The Broken Seal (Reloaded)", "TBS Reloaded");
    check(thor_saves::save_stem(gsr_launcher::kGames[1], revision(1, "rl")) == "The Lost Age (Reloaded)", "TLA Reloaded");
    check(thor_saves::save_stem(gsr_launcher::kGames[1], revision(1, "mh")) == "The Lost Age (Maheo Hack)", "TLA Maheo");
}

// The Thor's layout on 2026-12-23: versioned .sav, the cut state and its .info.
void thor_layout() {
    Root r("thor");
    file(r.saves("The Broken Seal (Reloaded 1.83a).sav"), std::string(65536, 'S'));
    state(r.saves("The Broken Seal (Reloaded 1.state1"), kRl, "moment");
    file(r.saves("The Broken Seal (Reloaded 1.state1.info"), "Vale - 1:46\nIsaac");
    file(r.saves("The Broken Seal.sav"), "stock");
    file(r.saves("The Broken Seal.sav4-9"), "stock49");
    file(r.saves("The Lost Age.sav"), "tla");
    const auto before = snapshot(r.dir);
    const auto files = managed_paths(r.dir, "The Broken Seal", revision(0, "rl"));
    thor_saves::migrate(files);
    const auto after = snapshot(r.dir);
    for (const auto& [name, what] : before) check(after.count(name) && after.at(name) == what, "kept as it was: " + name);
    check(sha(r.saves("The Broken Seal (Reloaded).sav")) == sha(r.saves("The Broken Seal (Reloaded 1.83a).sav")), "sav carried");
    check(sha(r.saves("The Broken Seal (Reloaded).state1")) == sha(r.saves("The Broken Seal (Reloaded 1.state1")), "state carried");
    check(read(r.saves("The Broken Seal (Reloaded).state1.info")) == "Vale - 1:46\nIsaac", "info carried");
    check(fs::last_write_time(r.saves("The Broken Seal (Reloaded).sav")) ==
          fs::last_write_time(r.saves("The Broken Seal (Reloaded 1.83a).sav")), "time kept");
    check(after.size() == before.size() + 3, "three new files, nothing else: " + std::to_string(after.size()));
    // A second run does nothing.
    const std::string log = r.log();
    thor_saves::migrate(files);
    check(snapshot(r.dir) == after, "second run: no change");
    check(r.log() == log, "second run: nothing logged");
    // And upstream's own pass over it (the launcher's call) agrees.
    std::string error;
    check(sync_legacy_states(files, error) && error.empty(), "sync_legacy_states ok: " + error);
    check(snapshot(r.dir) == after, "sync_legacy_states: no change");
}

void stock_untouched() {
    Root r("stock");
    file(r.saves("The Broken Seal.sav"), "stock");
    file(r.saves("The Broken Seal.sav4-9"), "stock49");
    state(r.saves("The Broken Seal.state2"), "5c4695205413df7db52b9a184815a07783999971", "x");
    file(r.saves("The Broken Seal (Reloaded 1.83a).sav"), "hack");
    const auto before = snapshot(r.dir);
    thor_saves::migrate(managed_paths(r.dir, "The Broken Seal", 0));
    thor_saves::migrate(managed_paths(r.dir, "The Lost Age", 0));
    check(snapshot(r.dir) == before, "stock: 0 files changed");
    check(!fs::exists(r.dir / "logs" / "save-migration.log"), "stock: nothing logged");
}

void companions_and_versions() {
    Root r("companions");
    // Files 4..9 under the versioned name, and a version the table never had.
    file(r.saves("The Broken Seal (Reloaded 1.83a).sav"), "old");
    file(r.saves("The Broken Seal (Reloaded 1.83a).sav4-9"), "old49");
    age(r.saves("The Broken Seal (Reloaded 1.83a).sav"), 100);
    file(r.saves("The Broken Seal (Reloaded 1.84).sav"), "newer");
    age(r.saves("The Broken Seal (Reloaded 1.84).sav"), 10);
    thor_saves::migrate(managed_paths(r.dir, "The Broken Seal", revision(0, "rl")));
    check(read(r.saves("The Broken Seal (Reloaded).sav")) == "newer", "two old saves: the newer wins");
    check(!fs::exists(r.saves("The Broken Seal (Reloaded).sav4-9")), "its companion: the winner had none");
    check(r.log().find("also The Broken Seal (Reloaded 1.83a).sav, older: left in place") != std::string::npos, "loser logged");
    check(fs::exists(r.saves("The Broken Seal (Reloaded 1.83a).sav")) && fs::exists(r.saves("The Broken Seal (Reloaded 1.84).sav")),
          "both old saves kept");
}

void newer_and_older() {
    Root r("newer");
    const auto files = managed_paths(r.dir, "The Broken Seal", revision(0, "rl"));
    file(r.saves("The Broken Seal (Reloaded 1.83a).sav"), "old");
    age(r.saves("The Broken Seal (Reloaded 1.83a).sav"), 100);
    file(r.saves("The Broken Seal (Reloaded).sav"), "played on");
    thor_saves::migrate(files);
    check(read(r.saves("The Broken Seal (Reloaded).sav")) == "played on", "never overwrites a newer file");
    // Played on an older build since (the old name is newer now): adopted, the
    // replaced copy kept in Saves/Imported.
    age(r.saves("The Broken Seal (Reloaded).sav"), 200);
    state(r.saves("The Broken Seal (Reloaded).state3"), kRl, "canonical");
    file(r.saves("The Broken Seal (Reloaded).state3.info"), "old info");
    age(r.saves("The Broken Seal (Reloaded).state3"), 200);
    state(r.saves("The Broken Seal (Reloaded 1.state3"), kRl, "from thor.2");  // no .info
    thor_saves::migrate(files);
    check(read(r.saves("The Broken Seal (Reloaded).sav")) == "old", "older canonical replaced by the newer old name");
    const auto kept = r.dir / "Saves" / "Imported" / "The Broken Seal (Reloaded)";
    check(fs::exists(kept / "The Broken Seal (Reloaded).sav") && read(kept / "The Broken Seal (Reloaded).sav") == "played on",
          "replaced copy kept in Saves/Imported");
    check(read(r.saves("The Broken Seal (Reloaded).state3")).find("from thor.2") != std::string::npos, "state adopted");
    check(!fs::exists(r.saves("The Broken Seal (Reloaded).state3.info")), "stale .info removed (it described the replaced state)");
    check(read(kept / "The Broken Seal (Reloaded).state3.info") == "old info", "stale .info kept in Saves/Imported");
    const auto after = snapshot(r.dir);
    thor_saves::migrate(files);
    check(snapshot(r.dir) == after, "second run: no change");
}

// Casual's and Veteran's states cut to one name; the header says whose.
void collision() {
    Root r("collision");
    state(r.saves("The Broken Seal (Dawn of Djinn 2.0.state1"), kDv, "veteran");
    state(r.saves("The Broken Seal (Dawn of Djinn 2.0.state2"), std::string(40, '0'), "unknown");
    thor_saves::migrate(managed_paths(r.dir, "The Broken Seal", revision(0, "dc")));
    thor_saves::migrate(managed_paths(r.dir, "The Broken Seal", revision(0, "dv")));
    check(fs::exists(r.saves("The Broken Seal (Dawn of Djinn Veteran).state1")), "Veteran's state to Veteran");
    check(!fs::exists(r.saves("The Broken Seal (Dawn of Djinn Casual).state1")), "not to Casual");
    check(!fs::exists(r.saves("The Broken Seal (Dawn of Djinn Casual).state2")) &&
          !fs::exists(r.saves("The Broken Seal (Dawn of Djinn Veteran).state2")), "unknown ROM: neither takes it");
    check(r.log().find("owner unclear: The Broken Seal (Dawn of Djinn 2.0.state2") != std::string::npos, "unclear logged");
    check(fs::exists(r.saves("The Broken Seal (Dawn of Djinn 2.0.state1")), "old cut state kept");
}

// Names with dots that are not romhacks: a patched ROM and a dotted language.
void dotted_names() {
    Root r("dotted");
    const std::string patched = "The Broken Seal [GSTBS Reloaded v1.82c]";
    file(r.dir / "ROMs" / u8(patched + ".gba"), "patched rom bytes");
    file(r.dir / "ROMs" / "The Broken Seal [other v1.9].gba", "another patch");
    state(r.saves("The Broken Seal [GSTBS Reloaded v1.state1"), sha(r.dir / "ROMs" / u8(patched + ".gba")), "patched");
    file(r.saves("The Broken Seal [GSTBS Reloaded v1.state1.info"), "info");
    file(r.saves(patched + ".sav"), "its save");
    const auto files = storage_detail::named_paths(r.dir, u8(patched));
    thor_saves::migrate(files);
    check(read(r.saves(patched + ".state1")).find("patched") != std::string::npos, "patched ROM's cut state to its full name");
    check(read(r.saves(patched + ".state1.info")) == "info", "with its .info");
    thor_saves::migrate(managed_paths(r.dir, "The Broken Seal", revision(0, "rl")));
    check(!fs::exists(r.saves("The Broken Seal (Reloaded).state1")), "Reloaded does not take the patched ROM's state");
    // The Lost Age's Chinese (v1.0): a language, its own name, cut by the old engine.
    const int cn = revision(1, "cn");
    const std::string cn_sha = gsr_launcher::kGames[1].rom_sha1s[cn];
    state(r.saves("The Lost Age (Chinese (v1.state4"), cn_sha, "chinese");
    thor_saves::migrate(managed_paths(r.dir, "The Lost Age", cn));
    check(fs::exists(r.saves("The Lost Age (Chinese (v1.0)).state4")), "dotted language state to its full name");
}

// The player's ROM file name plays no part: a renamed copy of Reloaded
// 1.83a imports as Reloaded, its ROM under the revision's name, saves by family.
void renamed_rom(const char* rom) {
    if (!rom || !fs::is_regular_file(rom)) { std::printf("skip renamed_rom (no ROM given)\n"); return; }
    Root r("renamed");
    const fs::path picked = r.dir / "downloads" / "gs reloaded.v1.83a.final copy.gba";
    fs::create_directories(picked.parent_path());
    fs::copy_file(rom, picked);
    file(r.dir / "downloads" / "gs reloaded.v1.83a.final copy.sav", "beside the ROM");
    ManagedFiles out;
    std::string error;
    const bool ok = import_selected_rom(r.dir, picked, "The Broken Seal", out, error, revision(0, "rl"));
    check(ok, "import ok: " + error);
    check(out.rom == r.dir / "ROMs" / "The Broken Seal (Reloaded 1.83a).gba", "ROM: " + out.rom.string());
    check(out.save == r.saves("The Broken Seal (Reloaded).sav"), "save: " + out.save.string());
    check(read(out.save) == "beside the ROM", "the save beside the picked ROM came along");
}
}  // namespace

int main(int argc, char** argv) {
    names();
    thor_layout();
    stock_untouched();
    companions_and_versions();
    newer_and_older();
    collision();
    dotted_names();
    renamed_rom(argc > 1 ? argv[1] : nullptr);
    std::printf("thor_save_names_test: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}

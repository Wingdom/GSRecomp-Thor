#pragma once
// Thor fork: a romhack's progress keeps one name across the hack's updates.
//
// Upstream names a revision's ROM, battery save and savestates after its
// revision name, "The Broken Seal (Reloaded 1.83a)", so the next version of
// the hack would start with no save. Here only the ROM keeps that name; the
// saves are keyed by game and romhack family, the name without its version
// words: "The Broken Seal (Reloaded).sav", ".sav4-9", ".state1"-".state9" and
// each state's ".info". USA/Europe and the language revisions keep upstream's
// names, so their files never change.
//
// migrate() copies progress left under older names to the names in use:
//   - a romhack's versioned names, "<game> (Reloaded 1.83a).sav" and the rest;
//   - states that upstream's engine named with replace_extension, which cut
//     the name at its last dot: "<game> (Reloaded 1.state1". The engine now
//     appends (runtime.cpp slot_path), so such names come only from older
//     builds. They also come from patched ROMs and dotted language names. Two
//     names can cut to one ("Dawn of Djinn 2.0.state1" is Casual's and
//     Veteran's); the ROM SHA-1 in the state's header says whose it is.
// Rules: the old files are never deleted (a release without this code still
// finds them). Per name in use, the newest copy wins. A name in use that is
// replaced first goes to Saves/Imported/<name>/ (upstream's preserve_conflict).
// Every copy is checked by SHA-1. What it did is logged in logs/save-migration.log.
//
// Hooks: collection_storage.h managed_paths (save, state_base) and
// sync_legacy_states (migrate), each one line. If upstream ever renames
// romhack saves itself, both hooks need another look.
//
// Included by collection_storage.h after storage_detail, which it uses.

#include <chrono>
#include <cstdio>
#include <ctime>
#include <map>
#include <optional>
#include <set>
#include "save_extension.h"

namespace gsr_collection::thor_saves {

// A word that is a version: starts with a digit, or v/V and a digit
// ("1.83a", "2.0.5", "v1.0", "1.34hf").
inline bool version_word(std::string_view word) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    if (word.empty()) return false;
    if (digit(word[0])) return true;
    return word.size() > 1 && (word[0] == 'v' || word[0] == 'V') && digit(word[1]);
}

// "Reloaded 1.83a" -> "Reloaded", "Dawn of Djinn 2.0.5 Casual" -> "Dawn of
// Djinn Casual", "Maheo Hack 2.0" -> "Maheo Hack". Never holds a dot.
inline std::string family_name(std::string_view revision_name) {
    std::string result;
    std::size_t at = 0;
    while (at < revision_name.size()) {
        const std::size_t end = std::min(revision_name.find(' ', at), revision_name.size());
        const auto word = revision_name.substr(at, end - at);
        if (!word.empty() && !version_word(word)) {
            if (!result.empty()) result += ' ';
            for (char c : word) if (c != '.') result += c;
        }
        at = end + 1;
    }
    return result.empty() ? std::string("Romhack") : result;
}

// The stem of a revision's battery save and savestates in Saves.
inline std::string save_stem(const gsr_launcher::GameIdentity& game, int revision) {
    if (!gsr_launcher::rom_is_romhack(game, revision)) return storage_detail::revision_stem(game, revision);
    return std::string(game.stem) + " (" + family_name(game.rom_names[revision]) + ")";
}

namespace detail {
namespace fs = std::filesystem;
using storage_detail::text;

inline fs::path utf8(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }
inline std::string stem_of(const std::string& name) { return text(utf8(name).stem()); }  // cut at the last dot

// What a file in Saves is: kind "sav" or "stateN", main or companion.
struct Piece { std::string base, kind; bool companion = false; };
inline std::optional<Piece> piece(const std::string& name) {
    const auto ends = [&](std::string_view s) { return name.size() > s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0; };
    if (ends(".sav4-9")) return Piece{name.substr(0, name.size() - 7), "sav", true};
    if (ends(".sav")) return Piece{name.substr(0, name.size() - 4), "sav", false};
    std::string rest = name;
    bool info = false;
    if (ends(".info")) { rest = name.substr(0, name.size() - 5); info = true; }
    if (rest.size() > 7 && rest.compare(rest.size() - 7, 6, ".state") == 0 && rest.back() >= '1' && rest.back() <= '9')
        return Piece{rest.substr(0, rest.size() - 7), std::string("state") + rest.back(), info};
    return std::nullopt;
}
inline std::string suffix(const std::string& kind) { return kind == "sav" ? ".sav" : ".state" + kind.substr(5); }

// The ROM SHA-1 in a savestate's header (GBAS, version, 40 hex digits).
inline std::string state_sha1(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    char head[48] = {};
    if (!in.read(head, sizeof head) || std::string_view(head, 4) != "GBAS") return {};
    return std::string(head + 8, 40);
}
inline std::string sha1(const fs::path& path) {
    std::string out;
    if (!gsr_launcher::sha1_file(path, &out)) throw std::runtime_error("Cannot read " + text(path));
    return out;
}

// Every name a game's progress may be kept under now (a target) and the old
// names that belong to it: the revisions' and patched ROMs' stems.
struct Target {
    std::string stem;           // the name in use, in Saves
    std::string family;         // a romhack's family; empty for the others
    std::set<std::string> old;  // older full names (versioned romhack stems)
    std::string sha1;           // the revision's ROM; patched: read when needed
    fs::path rom;               // patched ROM, for its SHA-1
};
// Mirrors collection_storage.h patched_source: "<revision stem> [<file>]".
inline bool patched_stem(const std::string& stem, const gsr_launcher::GameIdentity& game) {
    const auto start = stem.find(" [");
    if (start == std::string::npos || stem.empty() || stem.back() != ']') return false;
    for (int r = 0; r < gsr_launcher::rom_revision_count(game); ++r)
        if (stem.compare(0, start, storage_detail::revision_stem(game, r)) == 0 &&
            start == storage_detail::revision_stem(game, r).size()) return true;
    return false;
}
inline std::vector<Target> targets(const fs::path& root, const gsr_launcher::GameIdentity& game) {
    std::vector<Target> list;
    for (int r = 0; r < gsr_launcher::rom_revision_count(game); ++r) {
        Target t{save_stem(game, r), {}, {}, game.rom_sha1s[r], {}};
        if (gsr_launcher::rom_is_romhack(game, r)) {
            t.family = family_name(game.rom_names[r]);
            t.old.insert(storage_detail::revision_stem(game, r));
        }
        auto same = std::find_if(list.begin(), list.end(), [&](const Target& o) { return o.stem == t.stem; });
        if (same == list.end()) list.push_back(t);
        else same->old.insert(t.old.begin(), t.old.end());
    }
    for (const auto& rom : storage_detail::files_in(root / "ROMs"))
        if (rom.extension() == ".gba" && patched_stem(text(rom.stem()), game))
            list.push_back({text(rom.stem()), {}, {}, {}, rom});
    return list;
}
// Is `base` (a file's name before its suffix) one of `t`'s older names?
// `cut`: as upstream's engine cut a state's name at the last dot.
inline bool old_name(const Target& t, const gsr_launcher::GameIdentity& game, const std::string& base, bool cut) {
    std::set<std::string> names = t.old;
    names.insert(t.stem);
    for (const auto& name : names) {
        if (!cut && name == base && name != t.stem) return true;
        if (cut && utf8(name).has_extension() && stem_of(name) == base) return true;
    }
    // A version the table no longer lists: "<game> (Reloaded 1.84)", and cut
    // states of such a version, "<game> (Reloaded 1".
    const std::string open = std::string(game.stem) + " (";
    if (t.family.empty() || base.compare(0, open.size(), open) != 0) return false;
    std::string inner = base.substr(open.size());
    if (!cut) {
        if (inner.empty() || inner.back() != ')') return false;
        inner.pop_back();
    }
    return inner.find_first_of("()[]") == std::string::npos && family_name(inner) == t.family &&
           std::string(game.stem) + " (" + inner + ")" != t.stem;
}

inline void log(const fs::path& root, const std::string& line) {
    std::error_code ec;
    fs::create_directories(root / "logs", ec);
    std::ofstream out(root / "logs" / "save-migration.log", std::ios::binary | std::ios::app);
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    char when[32] = "";
    if (const std::tm* local = std::localtime(&now)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", local);
    out << when << ' ' << line << '\n';
}

// Copy `from` over `to`, keeping its time; SHA-1 before and after must match.
inline std::string verified_copy(const fs::path& from, const fs::path& to) {
    const std::string before = sha1(from);
    storage_detail::copy_preserving_time(from, to, true);
    const std::string after = sha1(to);
    if (before != after) throw std::runtime_error("Copy changed on the way: " + text(to));
    return after;
}
}  // namespace detail

// Bring progress kept under older names to `files`' names (see the top).
// Throws on a failed copy: upstream's migration does the same, and the
// launcher then shows the error and starts nothing.
inline void migrate(const ManagedFiles& files) {
    using namespace detail;
    const auto saves = files.state_base.parent_path();
    if (saves != files.root / "Saves" || !storage_detail::path_present(saves)) return;
    const std::string stem = text(files.state_base.filename());
    const gsr_launcher::GameIdentity* game = nullptr;
    for (const auto& g : gsr_launcher::kGames) {
        const std::string name = g.stem;
        if (stem == name || stem.compare(0, name.size() + 1, name + " ") == 0) game = &g;
    }
    if (!game) return;
    const auto all = targets(files.root, *game);
    const auto mine = std::find_if(all.begin(), all.end(), [&](const Target& t) { return t.stem == stem; });
    if (mine == all.end()) return;

    // Whose is this file? Full names by name; cut states by the SHA-1 in their
    // header, else by name when only one target could have made it.
    std::map<std::string, std::string> patched_sha1;
    const auto owner = [&](const Piece& p, const fs::path& path) -> const Target* {
        std::vector<const Target*> named;
        for (const auto& t : all)
            if (old_name(t, *game, p.base, false) || (p.kind != "sav" && old_name(t, *game, p.base, true)))
                named.push_back(&t);
        if (named.empty()) return nullptr;
        if (p.kind == "sav" || p.companion) return named.size() == 1 ? named.front() : nullptr;
        const std::string sha = state_sha1(path);
        for (const auto* t : named) {
            std::string have = t->sha1;
            if (have.empty() && !t->rom.empty()) {
                auto& cached = patched_sha1[t->stem];
                if (cached.empty()) cached = sha1(t->rom);
                have = cached;
            }
            if (!sha.empty() && sha == have) return t;
        }
        // No target has this ROM (an older version, or a patched ROM since
        // replaced): only a single candidate takes it.
        return named.size() == 1 ? named.front() : nullptr;
    };

    struct Unit { fs::path main, companion; };
    std::map<std::string, std::vector<Unit>> found;  // kind -> older copies
    for (const auto& path : storage_detail::files_in(saves)) {
        if (fs::is_symlink(fs::symlink_status(path))) continue;
        const std::string name = text(path.filename());
        const auto p = piece(name);
        if (!p || p->companion || p->base == stem) continue;
        const Target* t = owner(*p, path);
        if (!t) {
            if (p->kind != "sav" && old_name(*mine, *game, p->base, true))
                log(files.root, "left in place, owner unclear: " + name);
            continue;
        }
        if (t != &*mine) continue;
        const fs::path companion = p->kind == "sav" ? gba::save_extension_path(path) : fs::path(path.native() + fs::path(".info").native());
        found[p->kind].push_back({path, storage_detail::path_present(companion) ? companion : fs::path()});
    }

    for (auto& [kind, units] : found) {
        const fs::path main = utf8(stem + suffix(kind));
        const fs::path target = saves / main;
        const fs::path target_companion = kind == "sav" ? gba::save_extension_path(target)
                                                        : fs::path(target.native() + fs::path(".info").native());
        std::sort(units.begin(), units.end(), [](const Unit& a, const Unit& b) {
            const auto ta = fs::last_write_time(a.main), tb = fs::last_write_time(b.main);
            return ta != tb ? ta > tb : a.main > b.main;
        });
        const Unit& newest = units.front();
        const bool present = storage_detail::path_present(target);
        if (present && fs::last_write_time(target) >= fs::last_write_time(newest.main)) continue;
        if (present && storage_detail::same_bytes(target, newest.main)) {
            const bool companions_same = newest.companion.empty()
                ? !storage_detail::path_present(target_companion)
                : storage_detail::same_bytes(newest.companion, target_companion);
            if (companions_same) continue;
        }
        if (present) {
            const auto kept = storage_detail::preserve_conflict(target, files);
            log(files.root, "kept " + text(target.filename()) + " (older) as " + text(kept.lexically_relative(files.root)));
        }
        if (storage_detail::path_present(target_companion) &&
            (newest.companion.empty() || !storage_detail::same_bytes(newest.companion, target_companion))) {
            const auto kept = storage_detail::preserve_conflict(target_companion, files);
            log(files.root, "kept " + text(target_companion.filename()) + " as " + text(kept.lexically_relative(files.root)));
        }
        const std::string sha = verified_copy(newest.main, target);
        log(files.root, "copied " + text(newest.main.filename()) + " -> " + text(target.filename()) + " sha1 " + sha);
        if (!newest.companion.empty()) {
            const std::string csha = verified_copy(newest.companion, target_companion);
            log(files.root, "copied " + text(newest.companion.filename()) + " -> " + text(target_companion.filename()) + " sha1 " + csha);
        } else if (storage_detail::path_present(target_companion)) {
            fs::remove(target_companion);  // kept above; it described the replaced copy
        }
        for (std::size_t i = 1; i < units.size(); ++i)
            log(files.root, "also " + text(units[i].main.filename()) + ", older: left in place");
    }
}

}  // namespace gsr_collection::thor_saves

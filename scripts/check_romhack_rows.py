#!/usr/bin/env python3
"""List every USA ROM address, overlay address and text ID the source looks up
that a supported romhack has no value for.

GSRecomp-Thor. gs::rom()/gs::ovl()/gs::text() (The Lost Age: TLA_ROM(),
TLA_OVL(), TLA_TEXT()) abort the game at the first lookup with no measured
counterpart, but only on a romhack: the USA ROM never shows it. This applies
the lookups' own rule (rom_version.cpp, tla_rom_version.cpp) to every call in
the source: upstream's table first, then, only when that has no row, the
fork's (thor_rom_addresses.inc, tla_thor_rom_addresses.inc), for each romhack
the fork lists as measured (THOR_REVISION).

Exit code 0: nothing missing. 1: the misses are listed, one per line.
scripts/android/build_apk.py runs it before it builds.
"""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

# Per game: upstream's table and revision list, the fork's table and lookup
# header, each kind's row names (upstream's, the fork's; the fork has no
# overlay rows) and the calls that read it.
GAMES = {
    "The Broken Seal": {
        "table": "rom_addresses.inc", "revisions": "rom_revisions.inc",
        "fork": "thor_rom_addresses.inc", "header": "thor_rom.h", "listed": "THOR_REVISION",
        "rows": {"address": ("GS_ROM_ADDR", "THOR_ROM_ADDR"), "text ID": ("GS_TEXT_ID", "THOR_TEXT_ID"),
                 "overlay address": ("GS_OVL_ADDR", None)},
        "calls": {"address": ("GS_ROM", "gs::rom"), "text ID": ("gs::text",), "overlay address": ("gs::ovl",)},
    },
    "The Lost Age": {
        "table": "tla_rom_addresses.inc", "revisions": "tla_rom_revisions.inc",
        "fork": "tla_thor_rom_addresses.inc", "header": "tla_thor_rom.h", "listed": "TLA_THOR_REVISION",
        "rows": {"address": ("TLA_ROM_ADDR", "TLA_THOR_ROM_ADDR"), "text ID": ("TLA_TEXT_ID", "TLA_THOR_TEXT_ID"),
                 "overlay address": ("TLA_OVERLAY_ADDR", None)},
        "calls": {"address": ("TLA_ROM", "tla_rom::address"), "text ID": ("TLA_TEXT", "tla_rom::text"),
                  "overlay address": ("TLA_OVL", "tla_rom::overlay")},
    },
}
# The lookups themselves, which are not callers.
LOOKUPS = {"rom_version.h", "rom_version.cpp", "tla_rom_version.h", "tla_rom_version.cpp"}


def code(path: Path) -> str:
    """The file without its comments, line numbers kept."""
    text = path.read_text(encoding="utf-8", errors="replace")
    return re.sub(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/',
                  lambda m: m.group() if m.group()[0] == '"' else "\n" * m.group().count("\n"),
                  text, flags=re.S)


def number(text: str) -> int | None:
    text = text.strip().replace("'", "").rstrip("uU")
    return int(text, 0) if re.fullmatch(r"0[xX][0-9A-Fa-f]+|[1-9]\d*|0", text) else None


def rows(text: str, name: str, columns: list[str]) -> dict:
    """A table's rows: (overlay id or "", USA value) -> {revision code: value}."""
    out = {}
    for args in re.findall(rf"^{name}\(([^)]*)\)", text, re.M):
        fields = [field.strip() for field in args.split(",")]
        overlay = fields.pop(0) if number(fields[0]) is None else ""
        values = [number(field) for field in fields]
        if len(values) != len(columns) + 1 or None in values:
            sys.exit(f"{name}({args}): expected {len(columns) + 1} numbers")
        out.setdefault((overlay, values[0]), dict(zip(columns, values[1:])))
    return out


def arguments(text: str, start: int) -> str:
    """The text between the bracket at `start` and its partner."""
    depth = 0
    for i in range(start, len(text)):
        depth += {"(": 1, ")": -1}.get(text[i], 0)
        if depth == 0:
            return text[start + 1:i]
    return text[start + 1:]


def check(game: str) -> tuple[int, list[str], list[str]]:
    """How many values are looked up, the misses, and what romhacks were checked."""
    spec, src = GAMES[game], ROOT / game / "src"
    codes = re.findall(r'^GSR_ROM_REVISION\("(\w+)"', code(src / spec["revisions"]), re.M)
    table, fork = code(src / spec["table"]), code(src / spec["fork"])
    listed = re.findall(rf'^{spec["listed"]}\("(\w+)"\)', fork, re.M)
    columns = re.search(r"kColumns\[\] = \{([^}]*)\}", code(src / spec["header"]))
    if not codes or not listed or not columns:
        sys.exit(f"{game}: the revision lists could not be read")
    fork_columns = re.findall(r'"(\w+)"', columns.group(1))

    skipped = LOOKUPS | {spec["table"], spec["fork"], spec["header"], spec["revisions"]}
    texts = {path: code(path) for folder in (src, ROOT / "shared_game") for path in sorted(folder.rglob("*"))
             if path.suffix in (".h", ".cpp", ".inc") and path.name not in skipped}
    seen, problems = set(), []
    for kind, calls in spec["calls"].items():
        upstream_name, fork_name = spec["rows"][kind]
        upstream = rows(table, upstream_name, codes[1:])
        ours = rows(fork, fork_name, fork_columns) if fork_name else {}
        if not upstream:
            sys.exit(f"{game}: no {upstream_name} rows in {spec['table']}")
        call = re.compile(r"\b(" + "|".join(map(re.escape, calls)) + r")\b\s*(\(?)")
        for path, text in texts.items():
            for m in call.finditer(text):
                where = f"{path.relative_to(ROOT)}:{text.count(chr(10), 0, m.start()) + 1}"
                args = arguments(text, m.end() - 1) if m.group(2) else ""
                overlay, _, value = args.rpartition(",") if kind == "overlay address" else ("", "", args)
                overlay, usa = overlay.strip().strip('"'), number(value)
                if usa is None:
                    problems.append(f"{where}: {m.group(1)}({' '.join(args.split())}) is not a plain number: "
                                    "its rows cannot be checked")
                    continue
                seen.add((kind, overlay, usa))
                row = upstream.get((overlay, usa))
                known = row if row is not None else ours.get((overlay, usa), {})
                missing = [c for c in listed if not known.get(c)]
                if missing:
                    problems.append(f"{where}: {kind} {overlay + ' ' if overlay else ''}0x{usa:X}: "
                                    f"no value for {', '.join(missing)}")
    return len(seen), problems, listed


def main() -> int:
    failed = False
    for game in GAMES:
        count, problems, listed = check(game)
        print(f"{game}: {count} addresses and text IDs looked up, "
              f"{len(problems)} without a value in every romhack ({', '.join(listed)})")
        for problem in problems:
            print(f"  {problem}")
        failed = failed or bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

"""Makes app/src/main/assets/community.json from players' reports that somebody has read and accepted.

    python tools/community_reports.py <folder> [--write]
    python tools/community_reports.py --selftest

The folder has one text file for each accepted report, as PortHub makes them (diagnostics/PlayReports.kt). Name a file "<sender>--<anything>.txt"
to have only that sender's newest report for a port and model count. The list is made anew each time, so taking a file away takes its report
out. Neither the sender, the note nor the report's id gets into the list. Without --write it only says what it would do.
"""
import datetime, json, pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "app/src/main/assets"
HEAD = "PortHub play report 1"
RESULTS = ["GREAT", "PROBLEMS", "STUCK", "FAILS"]
PROBLEMS = ["CRASHES", "GRAPHICS", "SOUND", "CONTROLS", "SAVES", "LOADING", "ONLINE", "TEXT"]


def read(text, ports, today):
    """The report as a row for the list, and its id. Raises ValueError when it isn't one."""
    lines = [l.strip() for l in text.replace("\r", "").split("\n")]
    if lines.count(HEAD) != 1:
        raise ValueError("not one play report")
    found = {}
    for line in lines[lines.index(HEAD) + 1:]:
        key, colon, value = line.partition(": ")
        if not colon:
            break
        if key in found:
            raise ValueError(f"{key} twice")
        found[key] = value
    port = re.search(r"\[([\w.-]+)\]$", found.get("Port", ""))
    if not port or port[1] not in ports:
        raise ValueError("not a port PortHub has")
    if found.get("Result") not in RESULTS:
        raise ValueError("no result")
    if not re.fullmatch(r"[0-9a-f-]{36}", found.get("Id", "")):
        raise ValueError("no id")
    day = datetime.date.fromisoformat(found.get("Day", ""))
    if not datetime.date(2026, 12, 1) <= day <= today + datetime.timedelta(days=1):
        raise ValueError("the day can't be right")
    for key in ("Model", "Release", "GPU"):
        value = found.get(key, "")
        if key != "GPU" and not value or len(value) > 100 or not value.isprintable() or "://" in value:
            raise ValueError(f"{key} can't be right")
    problems = [p for p in found.get("Problems", "").split(", ") if p]
    if any(p not in PROBLEMS for p in problems):
        raise ValueError("a problem it doesn't know")
    row = {"port": port[1], "release": found["Release"], "result": found["Result"], "model": found["Model"]}
    if found.get("GPU"):
        row["gpu"] = found["GPU"]
    if problems:
        row["problems"] = problems
    row["day"] = day.isoformat()
    return row, found["Id"]


def collect(reports, ports, today):
    """[reports]: (file name, text). Returns the rows, and what was left out and why."""
    kept, seen, out = {}, set(), []
    for name, text in sorted(reports):
        try:
            row, ident = read(text, ports, today)
        except ValueError as e:
            out.append(f"{name}: {e}")
            continue
        if ident in seen:
            out.append(f"{name}: the same report again")
            continue
        seen.add(ident)
        sender = name.split("--")[0] if "--" in name else None
        key = (sender, row["port"], row["model"].lower()) if sender else ident
        if key in kept:
            out.append(f"{name}: {sender} has more than one for this port and model; the newest counts")
            if row["day"] < kept[key]["day"]:
                continue
        kept[key] = row
    return sorted(kept.values(), key=lambda r: (r["port"], r["model"], r["day"], r["release"], r["result"])), out


def selftest():
    good = """Note:\nI like it\n\nWhat you said, and the device:\n""" + "\n".join([
        HEAD, "Id: 0b0f7c1e-5a55-4c39-9d0e-0d3c1d0a7e11", "Game: Some Game (Steam)", "Port: Some Game (port) [some-game]", "Release: v1.2.3.4", "Result: PROBLEMS",
        "Runs: UNEVEN", "Problems: SOUND, SAVES", "Model: Pocket 5", "Chip: SM8250", "GPU: Adreno (TM) 650", "Android: 13", "Driver: Android's own", "Day: 2026-12-24"])
    other = good.replace("0b0f7c1e", "1b0f7c1e")
    today = datetime.date(2026, 12, 24)
    want = {"port": "some-game", "release": "v1.2.3.4", "result": "PROBLEMS", "model": "Pocket 5", "gpu": "Adreno (TM) 650", "problems": ["SOUND", "SAVES"], "day": "2026-12-24"}
    run = lambda *r: collect(r, {"some-game"}, today)
    assert run(("a.txt", good)) == ([want], [])
    assert len(run(("a.txt", good), ("b.txt", good))[0]) == 1  # sent twice
    assert len(run(("a.txt", good), ("b.txt", other))[0]) == 2
    newer = other.replace("2026-12-24", "2026-12-23").replace("PROBLEMS\nRuns", "GREAT\nRuns")
    assert run(("sam--1.txt", newer), ("sam--2.txt", good))[0] == [want]  # one sender, the newest
    assert run(("sam--1.txt", good), ("sam--2.txt", newer))[0] == [want]
    for bad in (good.replace("[some-game]", "[another]"), good.replace("Result: PROBLEMS", "Result: BEST"), good.replace("2026-12-24", "2027-05-01"), good + "\n\n" + good,
                good.replace("Model: Pocket 5", "Model: https://example.com"), good.replace("Chip: SM8250", "Result: GREAT"), "hello", good.replace("SOUND", "SMELL")):
        rows, out = run(("a.txt", bad))
        assert rows == [] and len(out) == 1, bad
    assert "I like it" not in json.dumps(run(("sam--1.txt", good))[0]) and "sam" not in json.dumps(run(("sam--1.txt", good))[0])
    print("selftest passed")


def main(args):
    if args == ["--selftest"]:
        return selftest()
    write = "--write" in args
    folders = [a for a in args if a != "--write"]
    if len(folders) != 1 or not pathlib.Path(folders[0]).is_dir():
        sys.exit(__doc__)
    ports = {r["id"] for r in json.loads((ASSETS / "recipes.json").read_text("utf8"))["recipes"]}
    files = sorted(pathlib.Path(folders[0]).glob("*.txt"))
    rows, out = collect([(f.name, f.read_text("utf8", "replace")) for f in files if f.stat().st_size < 100_000], ports, datetime.date.today())
    print(*out, sep="\n") if out else None
    print(f"{len(rows)} of {len(files)} reports count" + ("" if write else ". Nothing written: add --write"))
    if write:
        text = '{\n  "version": 1,\n  "rows": [' + ",".join("\n    " + json.dumps(r, ensure_ascii=False) for r in rows) + ("\n  " if rows else "") + "]\n}\n"
        (ASSETS / "community.json").write_text(text, "utf8", newline="\n")


if __name__ == "__main__":
    main(sys.argv[1:])

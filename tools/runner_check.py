#!/usr/bin/env python3
"""Plays the test games of our runners on a connected device and says what changed since the last good run.

Run it before a runner is released, so a fix for one game can't quietly break another:

    python tools/runner_check.py -s SERIAL --runner love                    the games of one runner
    python tools/runner_check.py -s SERIAL --game deadbolt-butterscotch     one game (may be repeated)
    python tools/runner_check.py -s SERIAL --runner love --install new.apk  install that build first
    python tools/runner_check.py -s SERIAL --runner love --good             keep this run as the one to compare with
    python tools/runner_check.py --list | --self-test

For each game: does it start, draw, react to the controller, hold its frame rate, keep its saves, and start a second time.
The steps are in runner_games.json. The games have to be set up on the device already; nothing is downloaded, no permission
is granted, and nothing is started while another app is in front. A game's save folder is copied first and put back afterwards.

Pictures, logs and results go to --out (never into the repository: they show the games). A person still looks at the
sheet of pictures and listens: this finds what broke, it doesn't say that a game is good.
"""
import argparse, hashlib, io, json, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {"a": 304, "b": 305, "x": 307, "y": 308, "l1": 310, "r1": 311, "l2": 312, "r2": 313, "select": 314, "start": 315,
        "up": 544, "down": 545, "left": 546, "right": 547}
STICK = {"up": (1, -1), "down": (1, 1), "left": (0, -1), "right": (0, 1)}
FAIL, WARN, OK = "FAIL", "LOOK", "ok"


# ---- without a device (see self_test) ----

def find_pad(listing):
    """The built-in controller in `getevent -lp`: (event file, highest stick value)."""
    for block in re.split(r"(?m)^add device ", listing)[1:]:
        path, x = re.search(r"(/dev/input/event\d+)", block), re.search(r"ABS_X\s*:.*?max (\d+)", block)
        if path and x and re.search(r"BTN_(GAMEPAD|SOUTH|A)\b", block):
            return path[1], int(x[1])
    return None


def pad_commands(step, pad, size):
    """One step as shell commands: "a", "wait 2", "stick down 0.5", "tap 0.5 0.9" (parts of the screen), "intro"."""
    event, top = pad
    sync = f"sendevent {event} 0 0 0"
    word, *rest = step.split()
    if word == "intro":  # what's pressed in this part skips moving pictures, so its effect isn't judged
        return ":"
    if word == "wait":
        return f"sleep {float(rest[0])}"
    if word == "stick":
        axis, sign = STICK[rest[0]]
        return f"sendevent {event} 3 {axis} {sign * int(top * 0.98)}; {sync}; sleep {float(rest[1])}; sendevent {event} 3 {axis} 0; {sync}; sleep 0.3"
    if word == "tap":
        x, y = (int(float(v) * s) for v, s in zip(rest, size))
        return f"input swipe {x} {y} {x} {y} 250; sleep 0.5"
    k = KEYS[word]
    return f"sendevent {event} 1 {k} 1; {sync}; sleep 0.12; sendevent {event} 1 {k} 0; {sync}; sleep 0.3"


def parse_fps(dump, app):
    """Average frame rate of the app's busiest layer in `dumpsys SurfaceFlinger --timestats -dump`."""
    best = (0, None)
    for block in re.split(r"(?m)^layerName = ", dump)[1:]:
        frames, fps = re.search(r"totalFrames = (\d+)", block), re.search(r"averageFPS = ([\d.]+)", block)
        if app in block.split("\n", 1)[0] and frames and fps and int(frames[1]) > best[0]:
            best = (int(frames[1]), round(float(fps[1]), 1))
    return best[1]


def errors_in(log):
    """Error lines of a log, without what differs from run to run, so two runs can be compared."""
    out = {}
    for line in log.splitlines():
        m = re.match(r"^[\d-]+ [\d:.]+\s+\d+\s+\d+ ([EF]) ([^:]+?)\s*: (.*)", line)
        if m:
            text = re.sub(r"0x[0-9a-f]+|\d+(\.\d+)?", "#", m[3])[:160]
            out[f"{m[2]}: {text}"] = out.get(f"{m[2]}: {text}", 0) + 1
    return out


def crashed(log, app):
    """The first line of a crash of this app, or None."""
    for line in log.splitlines():
        if re.search(rf">>> {re.escape(app)}\S* <<<|ANR in {re.escape(app)}\b|Process: {re.escape(app)}\b", line):
            return line.split(": ", 1)[-1].strip()[:160]
    return None


def lost_saves(before, after):
    """Saves that were there with content and are gone or empty now. Both are {file: (size, hash)}. Games clear out their old logs."""
    return sorted(f for f, (size, _) in before.items() if size and not f.endswith(".log") and not after.get(f, (0, ""))[0])


def compare(now, good):
    """What got worse since the last good run of the same game on the same model."""
    out = []
    if not good:
        return out
    if good.get("fps") and now.get("fps") and now["fps"] < good["fps"] * 0.85:
        out.append((FAIL, f"{now['fps']} fps, was {good['fps']}"))
    fresh = [e for e in now.get("errors", {}) if e not in good.get("errors", {})]
    if fresh:
        out.append((WARN, f"{len(fresh)} new error message(s) in the log, first: {fresh[0][:110]}"))
    if now.get("load") and good.get("load") and now["load"] > good["load"] * 1.5 + 3:
        out.append((WARN, f"first picture after {now['load']} s, was {good['load']} s"))
    return out


def compare_pictures(differ, judged):
    """differ: how much of each step's picture isn't as in the last good run, in percent; judged: is that step compared."""
    counted = [(i, d) for i, (d, j) in enumerate(zip(differ, judged), 1) if j]
    odd = [(i, d) for i, d in counted if d > 45]
    if not odd:
        return []
    everywhere = len(counted) > 1 and len(odd) == len(counted)
    return [(FAIL if everywhere else WARN, "no step looks as in the last good run" if everywhere else
             "looks different from the last good run: " + ", ".join(f"step {i} ({d}%)" for i, d in odd))]


def self_test():
    listing = ("add device 1: /dev/input/event9\n  name: \"kalama Headset Jack\"\n    SW (0005): SW_HEADPHONE\n"
               "add device 2: /dev/input/event8\n  name: \"Pad\"\n    KEY (0001): BTN_GAMEPAD BTN_EAST\n    ABS (0003): ABS_X : value 0, min -32767, max 32767, fuzz 0\n")
    assert find_pad(listing) == ("/dev/input/event8", 32767)
    assert find_pad(listing.split("add device 2")[0]) is None
    pad = ("/dev/input/event8", 1000)
    assert "1 304 1" in pad_commands("a", pad, (100, 50)) and "3 1 980" in pad_commands("stick down 0.5", pad, (100, 50))
    assert "3 0 -980" in pad_commands("stick left 1", pad, (100, 50)) and "50 25 50 25" in pad_commands("tap 0.5 0.5", pad, (100, 50))
    dump = "layerName = SurfaceView[a.b/Main]#1\ntotalFrames = 240\naverageFPS = 59.98\nlayerName = a.b/Main#2\ntotalFrames = 2\naverageFPS = 1.0\nlayerName = other#3\ntotalFrames = 999\naverageFPS = 120\n"
    assert parse_fps(dump, "a.b/") == 60.0 and parse_fps(dump, "c.d/") is None
    log = "12-25 17:00:00.000  10  11 E SDL     : bad 0x1f at 12\n12-25 17:00:01.000  10  11 E SDL     : bad 0x2e at 13\n12-25 17:00:01.000  10  11 I SDL     : fine"
    assert errors_in(log) == {"SDL: bad # at #": 2}
    assert crashed("x E AndroidRuntime: Process: a.b, PID: 4", "a.b") == "Process: a.b, PID: 4" and crashed("Process: a.bc, PID: 4", "a.b") is None
    assert crashed("F DEBUG : pid: 1, name: x  >>> a.b <<<", "a.b")
    assert lost_saves({"s": (5, "x"), "t": (0, ""), "old.log": (9, "z")}, {"t": (0, "")}) == ["s"] and not lost_saves({"s": (5, "x")}, {"s": (6, "y")})
    assert compare({"fps": 40.0}, {"fps": 60.0})[0][0] == FAIL and not compare({"fps": 58.0}, {"fps": 60.0}) and not compare({"fps": 5}, None)
    assert compare({"errors": {"new": 1}}, {"errors": {"old": 1}})[0][0] == WARN
    assert compare_pictures([90, 5, 60], [False, True, True])[0][0] == WARN and not compare_pictures([90, 5], [False, True])
    assert compare_pictures([90, 80, 60], [False, True, True])[0][0] == FAIL
    games = json.load(open(os.path.join(HERE, "runner_games.json"), encoding="utf-8"))["games"]
    assets = os.path.join(HERE, "..", "app", "src", "main", "assets", "recipes.json")
    recipes = json.load(open(assets, encoding="utf-8"))
    recipes = {r["id"] for r in (recipes if isinstance(recipes, list) else recipes["recipes"])}
    for g in games:
        assert g["id"] in recipes, f"{g['id']} isn't a recipe"
        for s in [x for part in g["steps"] for x in part]:
            pad_commands(s, pad, (100, 50))
    assert len({g["id"] for g in games}) == len(games)
    print("ok")


# ---- on the device ----

class Device:
    def __init__(self, serial):
        self.adb = ["adb"] + (["-s", serial] if serial else [])
        self.env = dict(os.environ, MSYS_NO_PATHCONV="1")

    def run(self, *args, timeout=90, binary=False):
        p = subprocess.run(self.adb + list(args), capture_output=True, timeout=timeout, env=self.env)
        return p.stdout if binary else p.stdout.decode("utf-8", "replace").replace("\r\n", "\n")

    def sh(self, command, timeout=90):
        return self.run("shell", command, timeout=timeout)

    def picture(self):
        from PIL import Image
        for _ in range(2):
            data = self.run("exec-out", "screencap", "-p", binary=True)
            at = data.find(b"\x89PNG")  # a device with two screens prints a warning first
            if at >= 0:
                return Image.open(io.BytesIO(data[at:])).convert("RGB")
        raise SystemExit("The device sent no picture")

    def front(self):
        return re.findall(r"mCurrentFocus=Window\{\S+ \S+ ([^\s}/]+)", self.sh("dumpsys window displays | grep mCurrentFocus"))


def difference(a, b, area=(0, 0, 1, 1)):
    """Share of the picture that changed, in percent, below the line at the top where a frame counter may sit.
    area: only that part of the screen, for a menu over a moving background."""
    from PIL import ImageChops
    x0, y0, x1, y1 = area
    a, b = (p.crop((int(p.width * x0), int(p.height * max(y0, 0.07)), int(p.width * x1), int(p.height * y1))).resize((480, 250)) for p in (a, b))
    d = ImageChops.difference(a, b).convert("L")
    return round(sum(d.histogram()[24:]) * 100 / (480 * 250), 2)


def empty(picture):
    """True for a black or one-coloured screen."""
    small = picture.crop((0, picture.height // 12, picture.width, picture.height * 11 // 12)).resize((192, 108)).convert("L")
    h = small.histogram()
    return max(sum(h[max(0, i - 3):i + 4]) for i in range(256)) > 192 * 108 * 0.995


def as_before(shots, game, folder):
    """Compares the pictures after each step with the last good run's, kept in that folder."""
    from PIL import Image
    kept = [os.path.join(folder, f"{game['id']}-{i}.png") for i in range(1, len(game["steps"]) + 1)]
    if len(shots) <= len(kept) or not all(map(os.path.exists, kept)):
        return []
    return compare_pictures([difference(s, Image.open(k).convert("RGB")) for s, k in zip(shots[1:], kept)], ["intro" not in part for part in game["steps"]])


def one_sided(pictures):
    """True if in all pictures one half of the screen, the same one, stays black: the game doesn't fill the screen."""
    def filled(picture, left):
        w, h = picture.size
        half = picture.crop((0 if left else w // 2, h // 10, w // 2 if left else w * 97 // 100, h)).convert("L").resize((96, 90))
        return sum(half.histogram()[6:]) / (96 * 90)  # very dark counts as drawn
    sides = [(filled(p, True), filled(p, False)) for p in pictures]
    return bool(sides) and any(all(s[a] < 0.005 and s[1 - a] > 0.03 for s in sides) for a in (0, 1))


def saves_of(dev, folder):
    if not folder:
        return {}
    out = dev.sh(f"cd '{folder}' 2>/dev/null && find . -type f -exec md5sum {{}} + ; echo ==; cd '{folder}' 2>/dev/null && find . -type f -exec stat -c '%s %n' {{}} +")
    sums, sizes = out.split("==\n", 1) if "==\n" in out else ("", "")
    size = {n: int(s) for s, n in (l.split(" ", 1) for l in sizes.splitlines() if " " in l)}
    return {l[34:].strip(): (size.get(l[34:].strip(), 0), l[:32]) for l in sums.splitlines() if len(l) > 34}


def put_back(dev, folder, copy, before):
    """The save folder as it was: changed and missing files from the copy, new ones removed. Only below that folder."""
    now = saves_of(dev, folder)
    for f in before:
        if now.get(f) != before[f]:
            dev.run("push", os.path.join(copy, *f.split("/")[1:]), f"{folder}/{f[2:]}")
    for f in now:
        if f not in before:
            dev.sh(f"rm -f '{folder}/{f[2:]}'")
    return saves_of(dev, folder) == before


def start(dev, game):
    """Starts the game; returns the seconds until it drew something, or None."""
    app = game["app"]
    # Android may swallow a start that comes right after a forced stop, which players don't do: wait, and ask once more if nothing runs.
    dev.sh(f"am force-stop {app}; sleep 2.5; logcat -c")
    again = False
    launch = f"am start {game['intent']} >/dev/null 2>&1" if game.get("intent") else f"monkey -p {game['start']} -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1"
    begun = time.time()
    dev.sh(launch)
    while time.time() - begun < game.get("load", 40):
        time.sleep(1.5)
        if not again and time.time() - begun > 5 and not dev.sh(f"pidof {app}").strip() and not crashed(dev.sh("logcat -d"), app):
            again, begun = True, time.time()
            dev.sh(launch)
        if app in dev.front() and not empty(dev.picture()):
            return round(time.time() - begun, 1)
    return None


def check(dev, game, pad, size, out, good):
    app, found, now, shots = game["app"], [], {}, []
    say = lambda level, text: found.append((level, text))
    folder = f"/sdcard/PortHub/{game['saves']}" if game.get("saves") else None
    before = saves_of(dev, folder)
    copy = os.path.join(out, game["id"] + "-saves")
    if before:
        shutil.rmtree(copy, ignore_errors=True)
        dev.run("pull", folder, copy, timeout=180)
        missing = [f for f, (_, h) in before.items() if not os.path.isfile(p := os.path.join(copy, *f.split("/")[1:])) or hashlib.md5(open(p, "rb").read()).hexdigest() != h]
        if missing:
            return [(FAIL, f"its saves couldn't be copied, so it wasn't started ({missing[0]})")], now, shots
    try:
        now["load"] = start(dev, game)
        if now["load"] is None:
            shots.append(dev.picture())
            front = dev.front()
            say(FAIL, "asks for a permission or shows an Android message" if any("permission" in f or "settings" in f for f in front) else
                "nothing drawn" if app in front else "isn't in front")
        else:
            time.sleep(game.get("settle", 4))
            shots.append(dev.picture())
            for part in game["steps"]:
                time.sleep(0.7)
                last, idle = dev.picture(), difference(shots[-1], dev.picture(), game.get("area", (0, 0, 1, 1)))
                # the device looks itself, right before each press, that the game is in front: never press in another app
                guard = f"dumpsys window displays | grep mCurrentFocus | grep -q '{app}/' || {{ echo gone; exit; }}"
                if "gone" in dev.sh("; ".join(f"{guard}; {pad_commands(s, pad, size)}" for s in part)):
                    break
                shots.append(dev.picture())
                moved = difference(last, shots[-1], game.get("area", (0, 0, 1, 1)))
                if "intro" not in part and moved < max(0.15, idle * 1.3):
                    say(WARN, f"no clear reaction to {', '.join(part)} ({moved}% of the picture changed, {idle}% without a press)")
            if one_sided(shots[1:]):
                say(FAIL, "one half of the screen stays black")
            if app not in dev.front():
                say(FAIL, "closed or left the screen while it was played")
            else:
                now["fps"] = parse_fps(dev.sh("S='dumpsys SurfaceFlinger --timestats'; $S -clear -enable >/dev/null; sleep 5; $S -dump -maxlayers 12; $S -disable >/dev/null"), app + "/")
                if now["fps"] is None:
                    say(WARN, "frame rate not measured (a picture that stands still has none)")
        log = dev.sh("logcat -d", timeout=60)
        pids = set(dev.sh(f"pidof {app}").split())
        open(os.path.join(out, game["id"] + ".log"), "w", encoding="utf-8").write(log)
        now["errors"] = errors_in("\n".join(l for l in log.splitlines() if len(l.split()) > 2 and l.split()[2] in pids))
        if why := crashed(log, app):
            say(FAIL, f"crashed: {why}")
        if now["load"] is not None:
            if start(dev, game) is None:
                say(FAIL, "doesn't start a second time")
            else:
                time.sleep(2)
                shots.append(dev.picture())
                if why := crashed(dev.sh("logcat -d", timeout=60), app):
                    say(FAIL, f"crashed at the second start: {why}")
        after = saves_of(dev, folder)
        if gone := lost_saves(before, after):
            say(FAIL, f"lost saves: {', '.join(gone[:3])}")
        now["wrote"] = sum(before.get(f) != v for f, v in after.items())
    finally:
        dev.sh(f"am force-stop {app}")
        if folder and not put_back(dev, folder, copy, before):
            say(FAIL, f"its saves couldn't be put back; the copy is in {copy}")
    return found + compare(now, good), now, shots


def sheet(rows, path):
    """All pictures, one row per game."""
    from PIL import Image, ImageDraw
    w, h, wide = 480, 270, max(len(s) for _, s in rows)
    page = Image.new("RGB", (w * wide, (h + 22) * len(rows)), "white")
    pen = ImageDraw.Draw(page)
    for y, (title, shots) in enumerate(rows):
        pen.text((6, y * (h + 22) + 5), title, fill="black")
        for x, s in enumerate(shots):
            page.paste(s.resize((w, h)), (x * w, y * (h + 22) + 22))
    page.save(path)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("-s", "--serial"); p.add_argument("--runner", action="append"); p.add_argument("--game", action="append")
    p.add_argument("--install", help="an APK to install first, over the one that's there")
    p.add_argument("--good", action="store_true", help="keep this run to compare later ones with (only the games without a FAIL)")
    p.add_argument("--out", default=os.path.join(os.path.expanduser("~"), "porthub-runner-checks"))
    p.add_argument("--list", action="store_true"); p.add_argument("--self-test", action="store_true")
    a = p.parse_args()
    if a.self_test:
        return self_test()
    games = json.load(open(os.path.join(HERE, "runner_games.json"), encoding="utf-8"))["games"]
    if a.list:
        return print("\n".join(f"{g['runner']:<10} {g['id']}" for g in games))
    unknown = set(a.game or []) - {g["id"] for g in games} | set(a.runner or []) - {g["runner"] for g in games}
    if unknown or not (a.runner or a.game):
        raise SystemExit(f"Unknown: {', '.join(unknown)} (see --list)" if unknown else "Name a --runner or a --game (see --list)")
    games = [g for g in games if g["runner"] in (a.runner or []) or g["id"] in (a.game or [])]

    dev = Device(a.serial)
    model = dev.sh("getprop ro.product.model").strip()
    if not model:
        raise SystemExit("No device answers")
    dev.sh("input keyevent 224; sleep 1")
    home = set(re.findall(r"(?m)^\s*([\w.]+)/", dev.sh("cmd package query-activities --brief -a android.intent.action.MAIN -c android.intent.category.HOME")))
    busy = [f for f in dev.front() if "." in f and f not in home | {"dev.porthub", "com.android.settings", "com.android.systemui"}]
    if busy:
        raise SystemExit(f"{busy[0]} is in front on {model}. Close it first, so nobody's game is interrupted.")
    pad = find_pad(dev.sh("getevent -lp 2>/dev/null"))
    if not pad:
        raise SystemExit("No built-in controller found")
    if a.install:
        said = dev.run("install", "-r", a.install, timeout=300)
        if "Success" not in said:
            raise SystemExit(f"Not installed: {said.strip()[-200:] or 'see adb install -r'}")
    out = os.path.join(a.out, time.strftime("%Y-%m-%d_%H%M%S") + "_" + re.sub(r"\W+", "-", model))
    os.makedirs(out)
    kept = os.path.join(a.out, "good-" + re.sub(r"\W+", "-", model) + ".json")
    good = json.load(open(kept, encoding="utf-8")) if os.path.exists(kept) else {}
    size, rows, bad, results = None, [], 0, {}
    installed = set(re.findall(r"package:(\S+)", dev.sh("pm list packages")))
    try:
        for g in games:
            if not {g["app"], g["start"]} <= installed:
                print(f"--    {g['id']}: not set up here, skipped", flush=True); continue
            size = size or dev.picture().size
            version = re.search(r"versionCode=(\d+).*?versionName=(\S+)", dev.sh(f"dumpsys package {g['app']} | grep -E 'versionCode|versionName'"), re.S)
            found, now, shots = check(dev, g, pad, size, out, good.get(g["id"]))
            pictures = kept[:-5]
            if good.get(g["id"], {}).get("steps") == g["steps"]:
                found += as_before(shots, g, pictures)
            now["version"] = f"{version[2]} ({version[1]})" if version else "?"
            worst = FAIL if any(l == FAIL for l, _ in found) else WARN if found else OK
            bad += worst == FAIL
            print(f"{worst:<5} {g['id']}, {now['version']}: {now.get('load')} s to the first picture, {now.get('fps')} fps, {now.get('wrote', 0)} save file(s) written", flush=True)
            for level, text in found:
                print(f"        {level}: {text}", flush=True)
            results[g["id"]] = dict(now, found=found)
            rows.append((f"{worst}  {g['id']}  {now['version']}", shots))
            if a.good and worst != FAIL:
                good[g["id"]] = dict(now, steps=g["steps"])
                os.makedirs(pictures, exist_ok=True)
                for i, shot in enumerate(shots[1:len(g["steps"]) + 1], 1):
                    shot.resize((480, 270)).save(os.path.join(pictures, f"{g['id']}-{i}.png"))
    finally:
        dev.sh("input keyevent 223")
        json.dump(results, open(os.path.join(out, "results.json"), "w", encoding="utf-8"), indent=1)
        if a.good:
            json.dump(good, open(kept, "w", encoding="utf-8"), indent=1)
        if any(s for _, s in rows):
            sheet(rows, os.path.join(out, "pictures.png"))
            print(f"Pictures: {os.path.join(out, 'pictures.png')}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

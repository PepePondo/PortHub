"""Generate only the signed file inventory from an owned Steam copy."""
import argparse
import hashlib
from pathlib import Path


def inventory(game):
    rows = []
    for source in game.rglob("*"):
        name = source.relative_to(game).as_posix()
        if name.startswith("Launcher/") or name == "UnityCrashHandler64.exe":
            continue
        if source.is_symlink() or not source.resolve().is_relative_to(game.resolve()):
            raise ValueError("Unexpected link in game folder")
        if source.is_file():
            with source.open("rb") as stream:
                digest = hashlib.file_digest(stream, "sha256").hexdigest()
            rows.append((name, digest))
    data = "".join(f"{digest} {name}\n" for name, digest in sorted(rows)).encode()
    if hashlib.sha256(data).hexdigest() != "9d0db94fc7cab92c351c6afd077e54cd8220120acaf2161ad5c796c0beadcbfa":
        raise ValueError("Expected unmodified Windows Steam build 20332490")
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(inventory(args.game))

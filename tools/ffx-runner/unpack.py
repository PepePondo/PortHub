"""Extract the pinned AArch64 compiler inputs from a local directory of Termux packages."""
import argparse
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import posixpath
import shutil
import subprocess
import tarfile

PACKAGES = Path(__file__).with_name("termux.json")


def inside(root, name):
    path = PurePosixPath(name)
    if not name or path.is_absolute() or ".." in path.parts or "\\" in name or ":" in name:
        raise ValueError("Invalid package path")
    return root.joinpath(*path.parts)


def needed(name):
    return (name.startswith("share/doc/") or
            (name.startswith("lib/python3.14/") and not any(part in name for part in
                                                           ("/test/", "/__pycache__/", "/site-packages/"))) or
            (name.startswith("lib/") and name.count("/") == 1 and ".so" in name) or
            name in {"bin/clang-21", "bin/lld", "bin/python3.14"})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packages", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    base = args.out / "root/data/data/com.termux/files/usr"
    base.mkdir(parents=True)
    links = {}
    for spec in json.loads(PACKAGES.read_text(encoding="utf8")).values():
        deb = args.packages / Path(spec["Filename"]).name
        if deb.stat().st_size != int(spec["Size"]) or hashlib.sha256(deb.read_bytes()).hexdigest() != spec["SHA256"]:
            raise ValueError(f"Unexpected package {deb.name}")
        data = subprocess.check_output(["tar", "-xOf", deb, "data.tar.xz"])
        with tarfile.open(fileobj=io.BytesIO(data), mode="r|xz") as stream:
            for member in stream:
                path = PurePosixPath(member.name)
                if not path.is_relative_to("data/data/com.termux/files/usr"):
                    continue
                name = path.relative_to("data/data/com.termux/files/usr").as_posix()
                if not needed(name):
                    continue
                target = inside(base, name)
                if member.issym():
                    links[name] = posixpath.normpath(posixpath.join(posixpath.dirname(name), member.linkname))
                elif member.isfile():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with stream.extractfile(member) as src, target.open("wb") as output:
                        shutil.copyfileobj(src, output)
    for name, source in links.items():
        for _ in range(8):
            if source not in links:
                break
            source = links[source]
        # Termux points these notices at the separate central licence directory.
        # Identical copies ship in the pinned LLVM and liblzma inputs.
        notices = {"NCSA.txt": "libllvm/LICENSE.TXT", "GPL-2.0.txt": "liblzma/COPYING.GPLv2",
                   "GPL-3.0.txt": "liblzma/COPYING.GPLv3", "LGPL-2.1.txt": "liblzma/COPYING.LGPLv2.1"}
        if name.startswith("share/doc/") and source.startswith("share/LICENSES/"):
            source = "share/doc/" + notices[PurePosixPath(source).name]
        src = inside(base, source)
        dest = inside(base, name)
        if src.is_file() and not dest.exists():
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, dest)


if __name__ == "__main__":
    main()

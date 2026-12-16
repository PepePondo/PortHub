#!/usr/bin/env python3
"""
Writes app/src/main/assets/compatibility.json's "ports" section: what each recipe's port needs from a device, read from the
port's own release APK. PortHub shows it before downloading a game instead of failing at the install step.

Only the APK's file list and AndroidManifest.xml are fetched (HTTP range requests). Recorded per recipe:
  release, apk   where this was read; a later release may need something else, so then it's advice, not a block
  minSdk         the lowest Android API level the APK installs on
  abis           the CPU types it has native code for (none listed: it runs on any)
  gles, vulkan   graphics the manifest marks as required
The other sections of the file are written by hand and kept.

Usage: GITHUB_TOKEN=$(gh auth token) python3 tools/port_needs.py [recipe id ...]   (no ids: all of them)
Standard library only.
"""
import io
import json
import struct
import sys
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

import check_recipes as cr

OUT = cr.ROOT / "app" / "src" / "main" / "assets" / "compatibility.json"


class RemoteFile(io.RawIOBase):
    """A file read by HTTP range requests, in blocks."""
    BLOCK = 1 << 20

    def __init__(self, url):
        self.url, self.at, self.blocks = url, 0, {}
        with self._open("bytes=0-0") as r:
            if r.status != 206:
                raise cr.CheckError("the server doesn't support range requests")
            self.url = r.url  # where GitHub redirects to, so it's only asked once
            self.size = int(r.headers["Content-Range"].rsplit("/", 1)[1])

    def _open(self, rng):
        return urllib.request.urlopen(urllib.request.Request(
            self.url, headers={"Range": rng, "User-Agent": "PortHub-recipe-check"}), timeout=60)

    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.at

    def seek(self, off, whence=0):
        self.at = off + (0 if whence == 0 else self.at if whence == 1 else self.size)
        return self.at

    def readinto(self, b):
        n = min(len(b), self.size - self.at)
        if n <= 0:
            return 0
        i = self.at // self.BLOCK
        if i not in self.blocks:
            last = min((i + 1) * self.BLOCK, self.size) - 1
            with self._open(f"bytes={i * self.BLOCK}-{last}") as r:
                self.blocks[i] = r.read()
        part = self.blocks[i][self.at - i * self.BLOCK:][:n]
        b[:len(part)] = part
        self.at += len(part)
        return len(part)


def manifest_elements(data):
    """(tag, {attribute: value}) for each element of a binary AndroidManifest.xml."""
    u32 = lambda o: struct.unpack_from("<I", data, o)[0]
    u16 = lambda o: struct.unpack_from("<H", data, o)[0]
    strings, resources, at = [], [], u16(2)
    while at < len(data) - 8:
        kind, head, size = u16(at), u16(at + 2), u32(at + 4)
        if size == 0:
            break
        if kind == 0x0001:
            count, flags, start = u32(at + 8), u32(at + 16), u32(at + 20)
            for i in range(count):
                o = at + start + u32(at + head + 4 * i)
                if flags & 0x100:
                    o += 2 if data[o] & 0x80 else 1
                    n = data[o]; o += 1
                    if n & 0x80:
                        n = (n & 0x7F) << 8 | data[o]; o += 1
                    strings.append(data[o:o + n].decode("utf-8", "replace"))
                else:
                    n = u16(o); o += 2
                    if n & 0x8000:
                        n = (n & 0x7FFF) << 16 | u16(o); o += 2
                    strings.append(data[o:o + 2 * n].decode("utf-16-le", "replace"))
        elif kind == 0x0180:
            resources = [u32(at + 8 + 4 * i) for i in range((size - 8) // 4)]
        elif kind == 0x0102:
            ext = at + head
            first, step, count = ext + u16(ext + 8), u16(ext + 10), u16(ext + 12)
            attrs = {}
            for i in range(count):
                a = first + i * step
                name, raw, typ, value = u32(a + 4), u32(a + 8), data[a + 15], u32(a + 16)
                # Shrunk APKs drop attribute names; the resource id still says which one it is.
                known = {0x0101020C: "minSdkVersion", 0x01010281: "glEsVersion", 0x0101028E: "required",
                         0x01010003: "name", 0x01010600: "version"}
                key = known.get(resources[name]) if name < len(resources) else None
                attrs[key or strings[name]] = strings[value] if typ == 3 else value
            yield strings[u32(ext + 4)], attrs
        at += size


def needs(url):
    with zipfile.ZipFile(io.BufferedReader(RemoteFile(url), 1 << 16)) as z:
        abis = sorted({n.split("/")[1] for n in z.namelist() if n.startswith("lib/") and n.endswith(".so")})
        out = {"abis": abis}
        for tag, a in manifest_elements(z.read("AndroidManifest.xml")):
            required = a.get("required", 1) != 0
            if tag == "uses-sdk" and isinstance(a.get("minSdkVersion"), int):
                out["minSdk"] = a["minSdkVersion"]
            elif tag == "uses-feature" and required:
                if a.get("glEsVersion"):
                    v = int(str(a["glEsVersion"]), 0)  # some APKs store it as text
                    out["gles"] = f"{v >> 16}.{v & 0xFFFF}"
                if a.get("name") == "android.hardware.vulkan.version" and a.get("version"):
                    v = int(str(a["version"]), 0)
                    out["vulkan"] = f"{v >> 22}.{v >> 12 & 0x3FF}"
        return out


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    old = json.loads(OUT.read_text(encoding="utf-8")) if OUT.exists() else {"version": 1}
    only = sys.argv[1:]
    ports, failed = dict(old.get("ports", {})) if only else {}, []

    def read(r):
        apk = r.get("apk") or {}
        if r.get("unavailable") or not apk.get("repo") or only and r["id"] not in only:
            return
        try:
            pattern = apk.get("assetPattern", r"\.apk$")
            rel = cr.fetch_release(apk["repo"], apk.get("tag", "latest"), pattern)
            name = cr.pick(rel, pattern)
            if not name.lower().endswith(".apk"):
                raise cr.CheckError(f"{name} isn't an APK")
            asset = next(a for a in rel["assets"] if a["name"] == name)
            ports[r["id"]] = {"release": rel["tag_name"], "apk": name, **needs(asset["browser_download_url"])}
            print(r["id"], ports[r["id"]])
        except Exception as e:  # one port that can't be read mustn't lose the others
            failed.append(r["id"])
            print(f"SKIP  {r['id']}: {type(e).__name__}: {e}")

    with ThreadPoolExecutor(8) as pool:
        list(pool.map(read, json.loads(cr.RECIPES.read_text(encoding="utf-8"))["recipes"]))
    old["ports"] = dict(sorted(ports.items()))
    OUT.write_text(json.dumps(old, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    print(f"\n{len(ports)} read, {len(failed)} skipped")


if __name__ == "__main__":
    main()

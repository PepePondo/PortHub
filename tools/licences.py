#!/usr/bin/env python3
"""Writes the licence texts that Settings, About, Licences shows: app/src/main/assets/legal/.

Run it after adding, removing or updating anything PortHub ships, together with THIRD_PARTY_NOTICES.md:
    python -X utf8 tools/licences.py
Each text is the project's own file, fetched from its repository with the GitHub command line tool.
"""
import json, os, pathlib, subprocess, sys, zipfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "app/src/main/assets"
OUT = ASSETS / "legal"

# name, licence, where its text is: "owner/repo:path[@ref]", a file of this repository, an asset PortHub has already, or a library's jar.
ITEMS = [
    ("PortHub", "GPL-3.0", "file:LICENSE"),
    ("AndroidX, Jetpack Compose, Kotlin, kotlinx, Coil, apksig, OkHttp, ZXing", "Apache-2.0", "square/okhttp:LICENSE.txt"),
    ("JavaSteam", "MIT", "Longi94/JavaSteam:LICENSE"),
    ("Protocol Buffers", "BSD-3-Clause", "protocolbuffers/protobuf:LICENSE"),
    ("Bouncy Castle", "MIT", "bcgit/bc-java:LICENSE.md"),
    ("XZ for Java", "0BSD", "tukaani-project/xz-java:COPYING"),
    ("zstd-jni", "BSD-2-Clause", "luben/zstd-jni:LICENSE"),
    ("Zstandard", "BSD-3-Clause", "facebook/zstd:LICENSE"),
    ("R8", "BSD-3-Clause", "jar:r8"),
    ("Public Suffix List (part of OkHttp)", "MPL-2.0", "publicsuffix/list:LICENSE"),
    ("Box64 (in the IL2CPP loader, the Hades runner and the Windows runner)", "MIT", "file:tools/hades-runner/Box64-LICENSE.txt"),
    ("DXVK (in the Windows runner)", "zlib", "file:tools/windows-runner/DXVK-LICENSE.txt"),
    ("Mono, bdwgc and corefx", "MIT and others", "asset:mono64-LICENSE.txt"),
    ("AdrenoTools, linkernsbypass", "BSD-2-Clause", "asset:adrenotools-LICENSE.txt"),
    ("Hephaistos (Hades widescreen rules and patches)", "MIT", "nbusseneau/hephaistos:LICENSE"),
    ("Hades-Any-Aspect-Ratio (Hades UIData patch)", "MIT", "TLin-Y/SteamAnyAspectRatioMods:LICENSE"),
    ("hactool", "ISC", "asset:hactool-LICENSE.txt"),
    ("dxil-spirv", "MIT", "HansKristian-Work/dxil-spirv:LICENSE.MIT"),
    ("glslang SPIR-V builder", "BSD-3-Clause and others", "KhronosGroup/glslang:LICENSE.txt"),
    ("SPIRV-Headers", "MIT", "KhronosGroup/SPIRV-Headers:LICENSE"),
    ("HLSLcc", "MIT", "Unity-Technologies/HLSLcc:license.txt"),
    ("SQLite", "Public domain", "asset:unity/sqlite-notice.txt"),
    ("LLVM libc++", "Apache-2.0 with LLVM exception", "llvm/llvm-project:libcxx/LICENSE.TXT"),
    (".NET runtime", "MIT", "dotnet/runtime:LICENSE.TXT"),
    ("Mono.Cecil", "MIT", "jbevain/cecil:LICENSE.txt"),
    ("K4os.Compression.LZ4", "MIT", "MiloszKrajewski/K4os.Compression.LZ4:LICENSE"),
    ("Mods of Mistria Installer", "GPL-3.0", "file:LICENSE"),
    ("Tomlyn", "BSD-2-Clause", "xoofx/Tomlyn:license.txt"),
    ("Newtonsoft.Json", "MIT", "JamesNK/Newtonsoft.Json:LICENSE.md"),
    ("SharpCompress", "MIT", "adamhathcock/sharpcompress:LICENSE.txt"),
    ("Esprima .NET", "BSD-3-Clause", "sebastienros/esprima-dotnet:LICENSE.txt"),
    ("SixLabors.ImageSharp", "Apache-2.0 under the Six Labors Split License", "SixLabors/ImageSharp:LICENSE"),
    ("Godot Engine (Java part)", "MIT", "godotengine/godot:LICENSE.txt"),
    ("pop-sot-android, pop-ww-android, pop-t2t-android (controls)", "MIT", "asset:ports/pop-sot-LICENSE.txt"),
]

def text(source):
    kind, _, path = source.partition(":")
    if kind == "file": return (ROOT / path).read_text(encoding="utf8")
    if kind == "jar":  # the library's own copy, in Gradle's cache
        home = pathlib.Path(os.environ.get("GRADLE_USER_HOME") or pathlib.Path.home() / ".gradle")
        jars = sorted(home.glob(f"caches/modules-2/files-2.1/*/{path}/*/*/{path}-*.jar")) or sorted(home.glob(f"caches/*/transforms/*/transformed/{path}-*.jar"))
        if not jars: raise SystemExit(f"{path}: build PortHub once first, or set GRADLE_USER_HOME")
        with zipfile.ZipFile(jars[-1]) as z: return z.read("LICENSE").decode("utf8")
    if kind == "asset": return (ASSETS / path).read_text(encoding="utf8")
    p = subprocess.run(["gh", "api", f"repos/{kind}/contents/{path}", "-H", "Accept: application/vnd.github.raw"], capture_output=True)
    if p.returncode: raise SystemExit(f"{source}: {p.stderr.decode(errors='replace').strip()}")
    return p.stdout.decode("utf8", "replace")

def main():
    OUT.mkdir(exist_ok=True)
    with ThreadPoolExecutor(8) as pool: texts = list(pool.map(lambda i: text(i[2]), ITEMS))
    index, seen = [], {}
    for old in OUT.glob("*.txt"): old.unlink()
    for (name, licence, source), body in zip(ITEMS, texts):
        body = body.replace("\r\n", "\n").strip() + "\n"
        if source.startswith("asset:"): file = source[6:]
        elif body in seen: file = seen[body]
        else:
            file = "legal/" + "".join(c if c.isalnum() else "-" for c in name.split(",")[0].split(" (")[0].lower()).strip("-") + ".txt"
            seen[body] = file
            (ASSETS / file).write_text(body, encoding="utf8", newline="\n")
        index.append({"name": name, "licence": licence, "file": file})
    (OUT / "index.json").write_text(json.dumps(index, indent=1, ensure_ascii=False) + "\n", encoding="utf8", newline="\n")
    print(f"{len(index)} licences, {len(seen)} texts")

if __name__ == "__main__": sys.exit(main())

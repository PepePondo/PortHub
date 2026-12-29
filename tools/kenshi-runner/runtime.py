"""Stage only the matching engine and JNI payload in a patched KenshiDroid checkout."""
import hashlib
from pathlib import Path
import sys
from zipfile import ZipFile

SHA256 = "66d3aa31929af8fa2916f31781e8c0cc4b69bbbe6fea01f99f1f7ff11f475d57"
LIBRARIES = {
    "libc++_shared.so", "libclrhost.so", "libfreetype.so", "libglfw.so",
    "libopenal.so", "librdexhelper.so", "librdglibc.so", "libshaderc_shared.so",
    "libvkdriverhook.so", "libvulkan.so",
}


def stage(apk):
    root = Path("app/src")
    if not root.is_dir() or "com.kenshidroid.porthub" not in Path("app/build.gradle").read_text("utf8"):
        sys.exit("Run in a fresh, patched KenshiDroid checkout.")
    with open(apk, "rb") as source:
        if hashlib.sha256(source.read()).hexdigest() != SHA256:
            sys.exit("Expected the upstream 0.1.5v4 arm64 release APK.")
        with ZipFile(source) as archive:
            for name in LIBRARIES:
                target = root / "main/jniLibs/arm64-v8a" / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.read("lib/arm64-v8a/" + name))
            for name in archive.namelist():
                if name.startswith(("assets/dotnet/meitou/", "assets/dotnet/kenshihooks/")):
                    archive.extract(name, root / "dotnet")


if __name__ == "__main__":
    stage(sys.argv[1])

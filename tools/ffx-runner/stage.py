"""Verify a locally built FFX template and stage only that APK for PortHub."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[2]
PERMISSIONS = {"VIBRATE", "FOREGROUND_SERVICE", "FOREGROUND_SERVICE_DATA_SYNC", "WAKE_LOCK"}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def validate(apk, aapt, qa_cert):
    package = "dev.porthub.ffxrunner" + ("" if qa_cert else ".release")
    launcher = "dev.porthub.rp5qa" if qa_cert else "dev.porthub"
    official = re.search(r'^CERT = "([a-f0-9]{64})"$', (ROOT / "tools/check_release.py").read_text(encoding="utf8"), re.M)[1]
    pin = qa_cert.lower() if qa_cert else official
    require(re.fullmatch("[0-9a-f]{64}", pin), "Invalid host digest")
    manifest = subprocess.check_output([aapt, "dump", "xmltree", "--file", "AndroidManifest.xml", apk], text=True)
    manifest = re.sub(r"\(0x[0-9a-f]+\)", "", manifest)
    require(f'package="{package}"' in manifest and f'android:name="{launcher}"' in manifest, "Wrong package or launcher")
    require(f'android:knownCerts="{pin.upper()}"' in manifest, "Wrong host pin")
    permission = package + ".permission.START"
    require(f'android:name="{permission}"' in manifest and "android:protectionLevel=0x08000002" in manifest,
            "Missing signature and known-signer permission")
    require("android:minSdkVersion=31" in manifest and "android:versionCode=11" in manifest, "Unexpected API or version")
    require(("android:debuggable=true" in manifest) == bool(qa_cert), "Wrong build type")
    require(set(re.findall(r'android:name="android.permission.([^"]+)"', manifest)) == PERMISSIONS,
            "Unexpected Android permissions")
    exported = [part for part in manifest.split("E: ") if "android:exported=true" in part]
    require(len(exported) == 2 and all(f'android:permission="{permission}"' in part for part in exported)
            and any("com.ffxthor.game.StartActivity" in part for part in exported)
            and any("dev.porthub.bridge.BridgeProvider" in part for part in exported), "Unexpected exported components")
    with zipfile.ZipFile(apk) as archive:
        names = set(archive.namelist())
        require(len(names) == len(archive.namelist()), "Duplicate APK entries")
        require({"assets/toolchain.zip", "assets/releases.txt", "assets/licenses.txt", "lib/arm64-v8a/libffxdriver.so",
                 "lib/arm64-v8a/libexe_convert.so", "lib/arm64-v8a/libSDL2.so"} <= names, "Missing runner components")
        require(not any(n.endswith(("libvulkan_turnip.so", ".vbf", ".exe", ".dll", "porthub.properties"))
                        for n in names), "Unexpected driver, game or launcher data")
        if not qa_cert:
            for name, source in (("LICENSE.RetroWave64", ROOT / "tools/ffx-runner/LICENSE.upstream"),
                                 ("LICENSE.PortHub", ROOT / "LICENSE")):
                require(archive.read("assets/" + name) == source.read_bytes(), "Incorrect licence " + name)
        dex = b"".join(archive.read(name) for name in names if re.fullmatch(r"classes[0-9]*[.]dex", name))
        require(pin.upper().encode() in dex and launcher.encode() in dex, "Launch code does not contain the expected host")
        require(qa_cert or b"dev.porthub.rp5qa" not in dex, "QA host in release")
    return package, pin


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("dest", type=Path)
    parser.add_argument("--qa-cert", help="Only for a local debug build. Public certificate SHA-256.")
    parser.add_argument("--check-host", type=Path, help="Check an assembled PortHub APK against this template.")
    args = parser.parse_args()
    src = args.source.resolve()
    variant = "debug" if args.qa_cert else "release"
    apk = src / "android/app/build/outputs/apk" / variant / ("app-debug.apk" if args.qa_cert else "app-release-unsigned.apk")
    sdk = Path(os.environ["ANDROID_HOME"])
    aapt = sdk / "build-tools/35.0.0" / ("aapt2.exe" if os.name == "nt" else "aapt2")
    package, pin = validate(apk, aapt, args.qa_cert)
    subprocess.run([sys.executable, "-B", "tools/apk_check.py", str(apk)], cwd=src, check=True)
    if args.check_host:
        with zipfile.ZipFile(args.check_host) as host:
            path = "assets/ffx/template.apk"
            require([n for n in host.namelist() if n.startswith("assets/ffx/")] == [path],
                    "Missing or unexpected FFX assets in PortHub")
            require(host.read(path) == apk.read_bytes(), "PortHub contains a different FFX template")
        print("Matched the verified template in", args.check_host)
        return
    folder = args.dest / "assets/ffx"
    folder.mkdir(parents=True, exist_ok=True)
    staged = folder / "template.apk"
    shutil.copyfile(apk, staged)
    digest = hashlib.sha256(staged.read_bytes()).hexdigest()
    (args.dest / "template.properties").write_text(
        f"variant={variant}\npackage={package}\nhostCert={pin}\nsha256={digest}\n", encoding="ascii")
    print(package, digest)


if __name__ == "__main__":
    main()

"""Build a local debug runner in a new directory, outside the PortHub tree."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request

HERE = Path(__file__).resolve().parent
REVISION = "8812d9ac9b464a47507c632fe2b85291de58e86c"
PROJECT = "https://github.com/udarmolota/KenshiDroid"
RELEASE = "kenshidroid-release-0.1.5v4.apk"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path, help="new or empty working directory")
    parser.add_argument("--apk", type=Path, help="use a cached copy of the pinned upstream APK")
    parser.add_argument("--gradle", type=Path, help="local Gradle 8.13 executable instead of the wrapper")
    args = parser.parse_args()
    work = args.work.resolve()
    if work.is_relative_to(HERE.parents[1]):
        sys.exit("Choose a work directory outside PortHub.")
    work.mkdir(parents=True, exist_ok=True)
    if any(work.iterdir()):
        sys.exit("Please use an empty directory.")
    src = work / "source"
    subprocess.run(["git", "clone", "--depth=1", "--branch", "0.1.5", PROJECT + ".git", src], check=True)
    actual = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=src, text=True).strip()
    if actual != REVISION:
        sys.exit("Unexpected KenshiDroid revision.")
    for patch in ("porthub.patch", "upstream-test.patch"):
        subprocess.run(["git", "apply", HERE / patch], cwd=src, check=True)
    donor = args.apk.resolve() if args.apk else work / RELEASE
    if not args.apk:
        urllib.request.urlretrieve(f"{PROJECT}/releases/download/0.1.5/{RELEASE}", donor)
    subprocess.run([sys.executable, HERE / "runtime.py", donor], cwd=src, check=True)
    gradle = args.gradle.resolve() if args.gradle else src / ("gradlew.bat" if sys.platform == "win32" else "gradlew")
    command = [gradle] if args.gradle or sys.platform == 'win32' else ['sh', gradle]
    subprocess.run([*command, "--max-workers=4", ":app:assembleDebug", ":app:testDebugUnitTest"], cwd=src, check=True)
    assets = work / "assets"
    target = assets / "kenshi" / "runner.apk"
    target.parent.mkdir(parents=True)
    shutil.copyfile(src / "app/build/outputs/apk/debug/kenshidroid-debug-0.1.5.apk", target)
    print(f'PortHub debug build argument: "-Pporthub.kenshiAssets={assets}"')


if __name__ == "__main__":
    main()

"""Create a source checkout with the PortHub changes. No game or external APK is used."""
import argparse
from pathlib import Path
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
REV = "f9ca36fe8fe712416022562893848806cefb19b6"
UPSTREAM = "https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp.git"
VPX_REV = "12f3a2ac603e8f10742105519e0cd03c3b8f71dd"


def checkout(path, repository, revision):
    # Require a new output, so no local edits or old native build products can be used.
    path.mkdir(parents=True)
    git = ["git", "-c", "core.autocrlf=false"]
    subprocess.run([*git, "clone", "--no-checkout", "--no-hardlinks", repository, str(path)], check=True)
    subprocess.run([*git, "-C", path, "checkout", "--detach", revision], check=True)


def release_notices(dest):
    assets = dest / "android/app/src/release/assets"
    assets.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(HERE / "LICENSE.upstream", assets / "LICENSE.RetroWave64")
    shutil.copyfile(HERE.parents[1] / "LICENSE", assets / "LICENSE.PortHub")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--upstream", default=UPSTREAM)
    parser.add_argument("--vpx", default="https://github.com/webmproject/libvpx.git")
    args = parser.parse_args()
    dest = args.output.resolve()
    checkout(dest, args.upstream, REV)
    subprocess.run(["git", "-C", dest, "-c", "core.autocrlf=false", "apply", "--unidiff-zero",
                    HERE / "runner.patch"], check=True)
    # The standalone updater and the second sign-in have no role in PortHub.
    package = dest / "android/app/src/main/java/com/ffxthor/game"
    for name in ("SteamLink.java", "Updater.java"):
        (package / name).unlink()
    shutil.copytree(HERE / "overlay", dest, dirs_exist_ok=True)
    release_notices(dest)
    checkout(dest / "third_party/libvpx", args.vpx, VPX_REV)


if __name__ == "__main__":
    main()

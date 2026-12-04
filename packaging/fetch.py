"""Fetch the pinned upstream desktop dependencies into a build-only directory."""
from pathlib import Path
import argparse
import hashlib
import shutil
import subprocess
import sys
import tarfile

WX_FILE = "wxWidgets-3.2.8.tar.bz2"
WX_HASH = "c74784904109d7229e6894c85cfa068f1106a4a07c144afd78af41f373ee0fe6"
ENGINES = {
    "darwin": ("7z2606-mac.tar.xz", "b6f17920b4240940461dac8ef4009891881ac44d2a5ead625ede2ec8472185dd"),
    "win32": ("7z2606-x64.exe", "9b697f65ecc2d9b0152f5ee96d72dde522a7827690349d9307935dacf40f42ec"),
    "linux": ("7z2606-linux-x64.tar.xz", "2b539cf067b2ad48e1baa5093dbaa8818b73542d1222a0ffde9dc5f2922ea62e"),
}


def download(root, name, sha, url):
    out = root / name
    if not out.exists() or hashlib.sha256(out.read_bytes()).hexdigest() != sha:
        subprocess.run(["curl", "-fLsS", "--retry", "3", url, "-o", str(out)], check=True)
    if hashlib.sha256(out.read_bytes()).hexdigest() != sha:
        raise ValueError(f"{name}: upstream checksum mismatch")
    return out


def main():
    args = argparse.ArgumentParser()
    args.add_argument("directory", type=Path)
    args.add_argument("--wx", action="store_true")
    opts = args.parse_args()
    root = opts.directory.resolve()
    root.mkdir(parents=True, exist_ok=True)
    file, sha = ENGINES[sys.platform]
    archive = download(root, file, sha, f"https://github.com/ip7z/7zip/releases/download/26.06/{file}")
    engine = root / "engine"
    engine.mkdir(exist_ok=True)
    if sys.platform == "win32":
        seven = shutil.which("7z") or r"C:\Program Files\7-Zip\7z.exe"
        subprocess.run([seven, "x", "-y", "-o" + str(engine), str(archive)], check=True, stdout=subprocess.DEVNULL)
    else:
        with tarfile.open(archive) as tar:
            tar.extractall(engine, filter="data")
    if opts.wx:
        wx = download(root, WX_FILE, WX_HASH, "https://github.com/wxWidgets/wxWidgets/releases/download/v3.2.8/"+WX_FILE)
        if not (root / "wxWidgets-3.2.8/CMakeLists.txt").is_file():
            with tarfile.open(wx) as tar:
                tar.extractall(root,filter="data")

if __name__ == "__main__":
    main()

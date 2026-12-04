"""Assemble a native installer from release binaries and verified upstream tools."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

repo = Path(__file__).resolve().parents[1]
assets = repo / "packaging/assets"
version = "2.0.0"


def copy(src, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)
    shutil.copymode(src, dest)


def notices(dest, deps):
    for name in ("LICENSE", "NOTICE", "packaging/THIRD-PARTY.md"):
        copy(repo/name, dest/Path(name).name)
    files = [p for p in (deps/"engine").rglob("*") if p.name.lower() in ("license.txt","7zip-license.txt")]
    if not files:
        raise RuntimeError("Missing 7-Zip licence")
    copy(files[0], dest/"7-Zip-License.txt")
    wx = deps/"wxWidgets-3.2.8"
    if wx.exists():
        for name in ("licence.txt", "lgpl.txt", "gpl.txt"):
            copy(wx/"docs"/name, dest/"wxWidgets"/name)
        for sub in ("jpeg", "png", "tiff", "expat", "zlib", "nanosvg", "pcre"):
            for p in (wx/"src"/sub).rglob("*"):
                if p.is_file() and p.name.lower() in ("license","license.txt","copying","readme.ijg"):
                    copy(p,dest/"wxWidgets"/p.relative_to(wx))
    z = deps/"zlib-license"
    if z.exists():
        copy(z,dest/"zlib.txt")


def run(*args):
    subprocess.run([str(a) for a in args], check=True)


def package(build, deps, out, stage):
    engine = deps/"engine"
    if sys.platform == "darwin":
        image = stage/"image"
        app = image/"Inflate7z.app"
        shutil.copytree(build/"Inflate7z.app", app, copy_function=shutil.copy)
        helpers = app/"Contents/Helpers"
        copy(build/"inflate7z",helpers/"inflate7z")
        copy(engine/"7zz",helpers/"7zz")
        copy(assets/"inflate7z.icns",app/"Contents/Resources/inflate7z.icns")
        notices(app/"Contents/Resources/Licenses",deps)
        run("strip","-x",app/"Contents/MacOS/Inflate7z",helpers/"inflate7z")
        run("xattr","-cr",app)
        for binary in (helpers/"7zz",helpers/"inflate7z",app):
            run("codesign","--force","--sign","-",binary)
        run("codesign","--verify","--deep","--strict",app)
        (image/"Applications").symlink_to("/Applications")
        run("hdiutil","create","-ov","-format","UDZO","-volname","Inflate7z","-srcfolder",image,out/f"Inflate7z-{version}-macOS-arm64.dmg")
    elif sys.platform == "win32":
        app=stage/"app"
        copy(build/"Inflate7z.exe",app/"Inflate7z.exe")
        copy(build/"inflate7z-cli.exe",app/"inflate7z-cli.exe")
        for name in ("7z.exe","7z.dll"):
            copy(engine/name,app/"engine"/name)
        notices(app/"Licenses",deps)
        iscc=shutil.which("ISCC") or Path(os.environ["ProgramFiles(x86)"])/"Inno Setup 6/ISCC.exe"
        run(iscc,"/Qp","/DPayload="+str(app),"/DOutDir="+str(out),repo/"packaging/windows.iss")
    else:
        app=stage/"usr/lib/inflate7z"
        copy(build/"Inflate7z",app/"Inflate7z")
        copy(build/"inflate7z",app/"inflate7z")
        copy(engine/"7zz",app/"engine/7zz")
        run("strip","--strip-unneeded",app/"Inflate7z",app/"inflate7z")
        notices(stage/"usr/share/doc/inflate7z",deps)
        copy(repo/"packaging/inflate7z.desktop",stage/"usr/share/applications/inflate7z.desktop")
        copy(assets/"inflate7z.png",stage/"usr/share/icons/hicolor/256x256/apps/inflate7z.png")
        bin_dir=stage/"usr/bin";bin_dir.mkdir(parents=True)
        (bin_dir/"inflate7z-desktop").symlink_to("../lib/inflate7z/Inflate7z")
        (bin_dir/"inflate7z").symlink_to("../lib/inflate7z/inflate7z")
        meta=stage/"DEBIAN";meta.mkdir()
        (meta/"control").write_text(
            f"Package: inflate7z\nVersion: {version}\nArchitecture: amd64\nSection: utils\nPriority: optional\n"
            "Maintainer: SorriCant <222342093+SorriCant@users.noreply.github.com>\n"
            "Depends: libc6 (>= 2.36), libstdc++6, zlib1g, libwxgtk3.2-1 | libwxgtk3.2-1t64\n"
            "Description: Native archive manager with target-size BZip2 and reverse DEFLATE layers\n")
        run("dpkg-deb","--root-owner-group","--build",stage,out/f"inflate7z_{version}_amd64.deb")


if __name__=="__main__":
    parser=argparse.ArgumentParser();parser.add_argument("build",type=Path);parser.add_argument("deps",type=Path);parser.add_argument("out",type=Path)
    args=parser.parse_args();args.out.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="inflate7z-package-") as tmp:
        package(args.build.resolve(),args.deps.resolve(),args.out.resolve(),Path(tmp))

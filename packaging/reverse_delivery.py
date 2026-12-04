"""Build a one-layer delivery archive and compare the extracted installer."""
import argparse
import filecmp
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path


def sha256(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def wrap(encoder, extractor, installer, dest):
    dest.mkdir(parents=True, exist_ok=True)
    output = dest / (installer.name + ".7z")
    if output.exists():
        raise FileExistsError(output)
    with tempfile.TemporaryDirectory(dir=dest) as temporary:
        stage = Path(temporary)
        archive = stage / output.name
        subprocess.run([encoder, "pack", installer, "1", archive], check=True)
        decoded = stage / "restored"
        subprocess.run([extractor, "x", "-y", "-o" + str(decoded), "--", archive], check=True)
        if list(decoded.iterdir()) != [decoded / installer.name] or not filecmp.cmp(
            decoded / installer.name, installer, shallow=False
        ):
            raise ValueError(f"Extracted file must match {installer.name} byte for byte")
        record = dict(installer=installer.name, installer_bytes=installer.stat().st_size,
                      installer_sha256=sha256(installer), archive=output.name,
                      archive_bytes=archive.stat().st_size, archive_sha256=sha256(archive),
                      layers=1, round_trip="byte comparison passed")
        archive.rename(output)
    return record


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("encoder", type=Path)
    p.add_argument("extractor", type=Path)
    p.add_argument("installer", type=Path)
    p.add_argument("destination", type=Path)
    p.add_argument("--record", type=Path)
    args = p.parse_args()
    record = wrap(*(path.resolve() for path in
                    (args.encoder, args.extractor, args.installer, args.destination)))
    text = json.dumps(record, indent=2) + "\n"
    if args.record:
        args.record.write_text(text, encoding="utf-8")
    print(text, end="")

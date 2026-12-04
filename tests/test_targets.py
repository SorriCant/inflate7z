"""Check complete archive sizes and decode all compressed streams independently."""
import bz2
import json
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

cli = Path(sys.argv[1]).resolve()
records = []


def run(command, *args):
    result = subprocess.check_output([cli, command, *args], text=True)
    return {k: int(v) for k, v in (line.split("=") for line in result.splitlines())}


def check(folder, name, original, mode, value, expected=None):
    source, archive = folder / name, folder / "result.7z"
    source.write_bytes(original)
    preview = run("estimate", source, mode, value)
    assert run("pack", source, mode, value, archive) == preview
    raw = archive.read_bytes()
    archive.unlink()
    assert len(raw) == preview["archive_bytes"]
    if expected is not None:
        assert len(raw) == expected, (value, preview)
    offset, header_size, crc = struct.unpack_from("<QQI", raw, 12)
    assert len(raw) == 32 + offset + header_size
    assert zlib.crc32(raw[32 + offset:]) == crc
    payload = raw[32:32 + offset]
    layers = [v for k, v in preview.items() if k.startswith("layer_")]
    for size in reversed(layers):
        assert len(payload) == size
        dec = bz2.BZ2Decompressor()
        payload = dec.decompress(payload)
        assert dec.eof and not dec.unused_data
    assert payload == original
    records.append(dict(input=name, input_bytes=len(original), mode=mode, value=value,
                        archive_bytes=len(raw), layer_bytes=layers))


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    for n in (150, 226, 237, 376, 777, 1000, 1001, 1002, 1776, 2000, 3499, 4000, 5223, 5326, 10000):
        check(root, "A.txt", b"A", "--size", str(n), n)
    check(root, "A.txt", b"A", "--size", "1.5 KiB", 1536)
    check(root, "A.txt", b"A", "--size", "1 MB", 1000000)
    check(root, "A.txt", b"A", "--ratio", "4000", 4000)
    check(root, "A.txt", b"A", "--layers", "2000,4000")
    check(root, "A.txt", b"A", "--layers", "30,30,30")
    check(root, "A.txt", b"A", "--size", "1")
    check(root, "empty", b"", "--size", "1000")
    for value in ("1000", "2000", "3499.5", "4000", "5223", "10000"):
        check(root, "all.bin", bytes(range(256)), "--ratio", value, int(256 * float(value)))
    check(root, "中文.txt", "跨平台归档".encode(), "--size", "64 KiB", 65536)
    for value in ("1.5MBx", "-2", "nan", "1..2", "18446744073709551616"):
        assert subprocess.run([cli,"estimate",root/"A.txt","--size",value],capture_output=True).returncode
if len(sys.argv) > 2:
    Path(sys.argv[2]).write_text(json.dumps(records, ensure_ascii=False, indent=2)+"\n")
print(f"{len(records)} size, ratio and explicit-layer round trips passed")

"""Verify deterministic output, failure handling and independent DEFLATE decoding."""
import hashlib
import pathlib
import struct
import subprocess
import sys
import tempfile
import zlib

exe = pathlib.Path(sys.argv[1]).resolve()
examples = pathlib.Path(sys.argv[2]).resolve()


def run(*args, ok=True):
    p = subprocess.run([exe, *args], capture_output=True, text=True)
    if (p.returncode == 0) != ok:
        raise AssertionError((args, p.stdout, p.stderr))
    return p.stdout


def check_archive(blob, levels, expected):
    assert blob[:8] == bytes.fromhex("377abcaf271c0004")
    crc, offset, size, header_crc = struct.unpack_from("<IQQI", blob, 8)
    header = blob[32 + offset:]
    assert zlib.crc32(blob[12:32]) == crc
    assert len(header) == size and zlib.crc32(header) == header_crc
    payload = blob[32:32 + offset]
    if expected:
        for _ in range(levels):
            decoder = zlib.decompressobj(-15)
            payload = decoder.decompress(payload) + decoder.flush()
            assert decoder.eof and not decoder.unused_data
    assert payload == expected


with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    for name, layers in [("A", 1), ("A", 2), ("A", 3), ("hello", 2)]:
        source = examples / (name + ".txt")
        target = root / (name + "-layer" + str(layers) + ".7z")
        estimate = run("estimate", source, str(layers))
        assert run("pack", source, str(layers), target) == estimate
        data = target.read_bytes()
        reference = (examples / target.name).read_bytes()
        assert data == reference, (
            target.name, source.stat().st_size, len(data), len(reference),
            hashlib.sha256(data).hexdigest(), hashlib.sha256(reference).hexdigest()
        )
        assert f"archive_bytes={len(data)}\n" in estimate
        check_archive(data, layers, source.read_bytes())
    for index, data in enumerate([b"", b"ab", b"abc", bytes(range(256)),
                                  bytes(range(256)) * 16 + b"X"]):
        source = root / f"例子 {index}.txt"
        target = root / (source.name + ".7z")
        source.write_bytes(data)
        run("pack", source, "1", target)
        check_archive(target.read_bytes(), 1, data)
        assert source.name.encode("utf-16le") in target.read_bytes()
        digest = hashlib.sha256(target.read_bytes()).digest()
        run("pack", source, "1", target, ok=False)
        assert hashlib.sha256(target.read_bytes()).digest() == digest
    for depth in ("0", "8", "65", "abc", "-1"):
        run("estimate", examples / "A.txt", depth, ok=False)
    assert "archive_bytes=2037005863649" in run("estimate", examples / "A.txt", "5")
    assert "payload_bytes=170721970672909460" in run("estimate", examples / "A.txt", "7")
    run("pack", root / "missing", "1", root / "missing.7z", ok=False)
    assert not list(root.glob(".inflate7z-*"))
print("round trips, boundaries, fixtures, estimates and no-clobber checks passed")

"""Pipe tests/bzip-blocks.cpp into the reference decoder without creating archives."""
import bz2
import subprocess
import sys

with subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE) as proc:
    for width in range(27, 5224):
        size = 14 + 256 * width
        stream = proc.stdout.read(size)
        assert len(stream) == size
        decoder = bz2.BZ2Decompressor()
        assert decoder.decompress(stream) == bytes(range(256)), width
        assert decoder.eof and not decoder.unused_data
    assert not proc.stdout.read(1)
    assert proc.wait() == 0
print("5197 widths × 256 byte values = 1,330,432 blocks passed")

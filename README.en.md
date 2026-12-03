# inflate7z

[简体中文](README.md) · English

inflate7z makes a file larger by encoding it into a standard 7z archive. Each input byte becomes a separate dynamic Huffman block in a DEFLATE stream. Each additional layer encodes the previous stream in the same way. A compatible extractor follows the chain in a single extraction and restores the original filename and contents.

The [one-byte input](examples/A.txt) contains just the ASCII letter `A` (`0x41`). Its [three-layer archive](examples/A-layer3.7z) occupies **24,305,081 bytes**. 7-Zip, MacZip, WinRAR and Bandizip each recovered that byte. On macOS, 7-Zip and MacZip also extracted a four-layer archive written to disk. On Linux, 7-Zip 23.01 read all **2,037,005,863,649 bytes** of a five-layer archive generated on demand through a read-only FUSE mount. Extraction took **3 h 48 min 4.32 s** and recovered the original byte. [Compatibility results](results/README.md) · [Five-layer measurements](results/linux-layer5.json)

## Try a sample

| Original file | Layers | Archive size, including headers | Download |
|---|---:|---:|---|
| A.txt, 1 byte | 1 | 379 bytes | [A-layer1.7z](examples/A-layer1.7z) |
| A.txt, 1 byte | 2 | 84,053 bytes | [A-layer2.7z](examples/A-layer2.7z) |
| A.txt, 1 byte | 3 | 24,305,081 bytes | [A-layer3.7z](examples/A-layer3.7z) |
| [hello.txt](examples/hello.txt), 215 bytes of Chinese text | 2 | 18,019,458 bytes | [hello-layer2.7z](examples/hello-layer2.7z) |

Choose **Download raw file** on the GitHub file page. In MacZip, select **Extract All**. From a repository checkout, you can use 7-Zip and compare the extracted file directly with its source. The manifest lists SHA-256 digests for both. [Sample manifest](examples/manifest.json)

```sh
7zz x examples/A-layer3.7z -oextracted
cmp examples/A.txt extracted/A.txt
```

## Build and use

On macOS and Linux, the CLI requires a C++17 compiler, CMake and the zlib development files. The tests also require Python 3. On macOS, Xcode Command Line Tools provide the compiler and zlib.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

build/inflate7z estimate examples/A.txt 3
build/inflate7z pack examples/A.txt 3 my-sample.7z
```

`estimate` calculates the exact output size from the input length, filename and layer count. `payload_bytes` counts the outermost DEFLATE stream. `archive_bytes` includes the 7z headers.

`pack` takes one regular file and stores its basename. An empty input produces an empty-file entry. The encoder writes in chunks to a temporary file on the destination volume and publishes the finished archive at a new path. Ctrl-C cancels the operation and cleans up the temporary file on exit. The destination filesystem must support hard links, as APFS and ext4 do.

## How many layers fit?

For a nonempty input of size `S₀` bytes, each layer emits exactly 2,316 bits per input byte and rounds up to a whole byte **once at the end of the stream**. The next layer encodes this payload. The 7z headers are added once, after the final layer.

```text
Sₙ₊₁ = ceil(2316 × Sₙ / 8) = ceil(579 × Sₙ / 2)
```

Starting from one byte, the fourth-layer payload is **7,036,289,684 bytes** and the fifth is **2,037,005,863,518 bytes**. The seventh would reach **170,721,970,672,909,460 bytes**. The eighth would require **49,424,010,509,807,288,670 bytes**, exceeding the 7z format’s unsigned 64-bit size field. **Seven layers is the theoretical maximum for this template; five is the deepest extraction tested here.** Larger inputs reach the format limit sooner. Available storage, filesystem limits and decoder support further constrain what can be written or extracted. 7-Zip 25.01 also limits a 7z Folder to 64 coders. [7z size fields](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt#L209-L218) · [7-Zip 25.01 parser](https://github.com/ip7z/7zip/blob/25.01/CPP/7zip/Archive/7z/7zIn.cpp#L66-L67)

## Encoding and compatibility

The decoder reads a Huffman table, one literal and an end-of-block symbol for every block. Two consecutive blocks occupy exactly 579 bytes, which lets the encoder map an arbitrary output range back to its input bytes. A single 7z Folder chains DEFLATE coders with method ID `04 01 08`. The archive records each intermediate stream size, the original file’s CRC32 and a regular-file attribute that MacZip uses to identify the entry. The same basename, contents and layer count produce a byte-identical archive.

Extractors need support for successive DEFLATE coders within one Folder. In the macOS tests, Archive Utility could not extract the two-layer sample, and the system `bsdtar` reported an unsupported filter combination. In Finder, **Open With → MacZip** worked. The three-layer WinRAR and Bandizip tests used their Windows x64 builds under CrossOver. [Per-extractor results](results/examples.json) · [Four-layer macOS results](results/macos-layer4.json)

## License and credits

inflate7z is licensed under the [Apache License 2.0](LICENSE). The one-literal dynamic Huffman block with a wide header follows the design in [Evihcra PR #3](https://github.com/Henglie/Evihcra/pull/3). This project implements seekable multilayer encoding, 7z packaging and end-to-end verification. [DEFLATE specification](https://www.rfc-editor.org/rfc/rfc1951) · [7z format specification](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt)

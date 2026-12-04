# Inflate7z · Technical guide

[Project home](../README.en.md) · [简体中文](technical.md)

## Try a sample

| Original file | Layers | Archive size, including headers | Download |
|---|---:|---:|---|
| A.txt, 1 byte | 1 | 379 bytes | [A-layer1.7z](../examples/A-layer1.7z) |
| A.txt, 1 byte | 2 | 84,053 bytes | [A-layer2.7z](../examples/A-layer2.7z) |
| A.txt, 1 byte | 3 | 24,305,081 bytes | [A-layer3.7z](../examples/A-layer3.7z) |
| [hello.txt](../examples/hello.txt), 215 bytes of Chinese text | 2 | 18,019,458 bytes | [hello-layer2.7z](../examples/hello-layer2.7z) |

Choose **Download raw file** on the GitHub file page. In MacZip, select **Extract All**. From a repository checkout, you can use 7-Zip and compare the extracted file directly with its source. The manifest lists SHA-256 digests for both. [Sample manifest](../examples/manifest.json)

```sh
7zz x examples/A-layer3.7z -oextracted
cmp examples/A.txt extracted/A.txt
```

## Build and use

The CLI requires a C++17 compiler and CMake. The tests also require Python 3. To build the GUI, enable `-DINFLATE7Z_DESKTOP=ON` and supply wxWidgets 3.2. The [desktop build workflow](../.github/workflows/desktop.yml) includes the build, packaging and installation checks for all three platforms.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

build/inflate7z estimate examples/A.txt 3
build/inflate7z pack examples/A.txt 3 my-sample.7z
```

`estimate` calculates the exact output size from the input length, filename and layer count. `payload_bytes` counts the outermost DEFLATE stream. `archive_bytes` includes the 7z headers.

`pack` takes one regular file and stores its basename. An empty input produces an empty-file entry. The encoder writes in chunks to a temporary file on the destination volume and publishes the finished archive at a new path. Ctrl-C cancels the operation and cleans up the temporary file on exit. On macOS and Linux, the CLI destination filesystem must support hard links, as APFS and ext4 do. Windows publishes the completed file with a same-volume move.

## How many layers fit?

For a nonempty input of size `S₀` bytes, each layer emits exactly 2,316 bits per input byte and rounds up to a whole byte **once at the end of the stream**. The next layer encodes this payload. The 7z headers are added once, after the final layer.

```text
Sₙ₊₁ = ceil(2316 × Sₙ / 8) = ceil(579 × Sₙ / 2)
```

Starting from one byte, the fourth-layer payload is **7,036,289,684 bytes** and the fifth is **2,037,005,863,518 bytes**. The seventh would reach **170,721,970,672,909,460 bytes**. The eighth would require **49,424,010,509,807,288,670 bytes**, exceeding the 7z format’s unsigned 64-bit size field. **Seven layers is the theoretical maximum for this template; five is the deepest extraction tested here.** Larger inputs reach the format limit sooner. Available storage, filesystem limits and decoder support further constrain what can be written or extracted. 7-Zip 25.01 also limits a 7z Folder to 64 coders. [7z size fields](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt#L209-L218) · [7-Zip 25.01 parser](https://github.com/ip7z/7zip/blob/25.01/CPP/7zip/Archive/7z/7zIn.cpp#L66-L67)

## Encoding and compatibility

The decoder reads a Huffman table, one literal and an end-of-block symbol for every block. Two consecutive blocks occupy exactly 579 bytes, which lets the encoder map an arbitrary output range back to its input bytes. A single 7z Folder chains DEFLATE coders with method ID `04 01 08`. The archive records each intermediate stream size, the original file’s CRC32 and a regular-file attribute that MacZip uses to identify the entry. The same basename, contents and layer count produce a byte-identical archive.

Extractors need support for successive DEFLATE coders within one Folder. In the macOS tests, Archive Utility could not extract the two-layer sample, and the system `bsdtar` reported an unsupported filter combination. In Finder, **Open With → MacZip** worked. The three-layer WinRAR and Bandizip tests used their Windows x64 builds under CrossOver. [Per-extractor results](../results/examples.json) · [Four-layer macOS results](../results/macos-layer4.json)

[Desktop installer and format tests](../results/desktop-1.1.0.md) · [Installer checksums and round-trip verification](../results/v1.1.0-reverse-delivery.json)

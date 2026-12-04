# Inflate7z

[简体中文](README.md) · English

**Inflate7z 2.0 lets you choose the final size of a reverse-compressed archive.** Set a target of `10000 B` for a one-byte file named `A.txt`. Inflate7z automatically selects two BZip2 layers and produces a `.7z` file exactly 10,000 bytes long. Extract it once with 7-Zip to recover the original `A.txt`. [Download the 10,000-byte sample](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-10000B.7z)

**Three new ways to set a target in 2.0**

- **Final size** accepts an exact byte count or a size such as `10 MB` or `1.5 MiB`. The target includes the 7z headers.
- **Final ratio** sets how many times larger the archive should be than the input. Enter `4000`, for example, and Inflate7z chooses the number of layers and the ratio for each.
- **Per-layer ratios** let you choose each layer’s ratio yourself or adjust the automatically generated plan.

Before writing the archive, Inflate7z shows each layer’s size, the final archive size and any difference from the target in bytes. Inflate7z is an open-source archive manager for Windows, macOS and Linux. It also creates ZIP, 7z and tar.gz archives and supports extraction and integrity testing for common formats including RAR.

## Download and install

The installers themselves have one layer of reverse compression. Download the `.7z` for your platform and extract it once with 7-Zip or MacZip to get the installer.

| Platform | Download v2.0.0 |
|---|---|
| Windows x64 | [EXE · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/Inflate7z-2.0.0-windows-x64-setup.exe.7z) |
| macOS 13+ · Apple Silicon | [DMG · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/Inflate7z-2.0.0-macOS-arm64.dmg.7z) |
| Debian 12 / Ubuntu 24.04 · amd64 | [DEB · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/inflate7z_2.0.0_amd64.deb.7z) |

![Browsing a ZIP archive in Inflate7z on macOS](docs/archive-browser-macos.png)

## Create your first reverse archive

The desktop interface uses Simplified Chinese.

1. Click **新建** (New) and add a small file.
2. Under **格式** (Format), choose **反向压缩 (.7z)** and choose final ratio (最终倍率), final file size (最终大小), per-layer ratios (逐层倍率) or classic DEFLATE. The dialog shows the predicted archive size, expansion ratio and available disk space.
3. Click **创建** (Create). Open the archive with your extractor and compare the restored file with the original.

## How it works and how many layers fit

**BZip2 target mode.** Enter a complete archive size (for example `10 MB` or `1.5 MiB`), a final ratio, or a comma-separated list of ratios from the innermost layer out. The first two modes plan the layers automatically. Switching to per-layer mode copies the plan as exact stream sizes (`@bytes`), ready to edit. The preview shows each stream size, its effective ratio, and the final archive size. The final ratio includes the 7z header. A per-layer ratio applies to that BZip2 stream including its 14-byte framing.

Each source byte becomes one nonempty BZip2 block. The encoder chooses 2–6 complete Huffman tables and varies the ordering of their code lengths. Every integral block size from 27 through 5,223 bytes has been decoded for all 256 input values. With `n` bytes going into a layer, every integer stream size from `27n + 14` through `5223n + 14` is available. One 7z Folder joins the BZip2 methods in decoding order. The writer streams the layers directly into the final archive.

Archive headers, the stored filename and whole-byte rounding affect the reachable final sizes. The preview reports the planned size and difference before creation. The minimum block width permits up to 13 BZip2 layers from a one-byte input under the 7z size-field limit. Disk space and platform file-size limits also apply. Empty files have a fixed archive size and no ratio. [Measured target sizes](results/targets-v2.json) · [Exhaustive block test](tests/verify_widths.py)

### Classic DEFLATE mode

In classic mode, three layers turn the same one-byte `A.txt` into a 24,305,081-byte archive (about 24.3 MB). [Download the three-layer sample](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer3.7z)

Inflate7z represents each input byte with a separate DEFLATE block. The block contains a Huffman table, the byte encoded with that table, and an end-of-block symbol. The extractor reads the table to recover the byte. With this encoding, a block takes 2,316 bits, so two input bytes become 579 bytes. **Each layer expands the encoded data by about 289.5 times.** The 7z header records the order of the layers so the extractor can work back from the outermost layer to the original file.

**Seven layers is the theoretical limit for this encoding. Five layers have been decoded end to end.** Starting with a single byte, the eighth layer would need about 49.42 EB, beyond the roughly 18.45 EB that a 64-bit 7z size field can represent. Larger inputs reach the limit sooner. Available disk space also limits the archives you can create.

### Exact size calculation and 7z header fields

Let `S₀` be the nonempty input size in bytes. Each layer rounds up once, at the end of its DEFLATE stream. The 7z headers are added after the final layer.

```text
Sₙ₊₁ = ceil(2316 × Sₙ / 8) = ceil(579 × Sₙ / 2)
```

Starting from one byte, the payload is 7,036,289,684 bytes at layer four and 2,037,005,863,518 at layer five. At layer seven it would be 170,721,970,672,909,460 bytes. At layer eight it would reach 49,424,010,509,807,288,670 bytes.

Because two blocks occupy exactly 579 bytes, the encoder can map an output range back to the input bytes it needs. One 7z Folder chains DEFLATE coders with method ID `04 01 08`. Its header records the intermediate stream sizes and the original data’s CRC32. A regular-file attribute lets MacZip identify the extracted entry. A given basename, file contents and layer count produce a byte-identical archive. 7-Zip 25.01 also enforces a parser limit of 64 coders per Folder. [7z size fields](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt#L209-L218) · [7-Zip parser limit](https://github.com/ip7z/7zip/blob/25.01/CPP/7zip/Archive/7z/7zIn.cpp#L66-L67)

## Test archives

Two BZip2 samples show one-byte targeting and automatic layering. [1,001 B](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-1001B.7z) · [10,000 B](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-10000B.7z)

Both BZip2 samples extracted byte-for-byte with 7-Zip 25.01, MacZip 2.4’s bundled Vita7 engine, WinRAR 7.23 and Bandizip 7.47. The Windows applications ran under CrossOver. macOS bsdtar extracted the single-layer sample and reported an unsupported filter chain for the two-layer sample. [Verification results](results/compatibility-v2.json)

The first three classic samples in the table below all contain the same [A.txt](examples/A.txt), a single letter `A`. They let you compare the effect of each extra layer. The sizes below include the 7z headers.

| Sample download | Archive size | What to try |
|---|---:|---|
| [A.txt · one layer](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer1.7z) | 379 bytes | Extract the smallest sample and check the file size. The original is exactly one byte. |
| [A.txt · two layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer2.7z) | 84,053 bytes | A quick test with your own extractor. A single extraction produces `A.txt` directly. |
| [A.txt · three layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer3.7z) | 24,305,081 bytes | The compatibility sample. 7-Zip, WinRAR, Bandizip and MacZip all recovered the same byte. |
| [Chinese text · two layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/hello-layer2.7z) | 18,019,458 bytes | Open the extracted 215-byte [hello.txt](examples/hello.txt) in a text editor to compare the characters, punctuation and line breaks. |

The same letter `A` was used for two larger tests. On macOS, a 7.04 GB four-layer archive was written to disk and extracted. On Linux, 7-Zip read an entire 2.037 TB five-layer virtual archive generated on demand and recovered `A`. [Four-layer results](results/macos-layer4.json) · [Five-layer results](results/linux-layer5.json) · [Sample SHA-256 digests](examples/manifest.json)

On macOS, open multilayer samples with MacZip. Apple Archive Utility failed to extract the two-layer sample, and the system `bsdtar` reported an unsupported filter combination. The WinRAR and Bandizip tests used Windows x64 builds under CrossOver. [Compatibility results](results/README.md)

## Build and use

### Build the CLI and verify a sample

The CLI requires a C++17 compiler and CMake. The tests also require Python 3. To build the GUI, enable `-DINFLATE7Z_DESKTOP=ON` and supply wxWidgets 3.2. The [desktop build workflow](.github/workflows/desktop.yml) includes the build, packaging and installation checks for all three platforms.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

build/inflate7z estimate examples/A.txt --size 1.5MiB
build/inflate7z pack examples/A.txt --size 10000 exact.7z
build/inflate7z estimate examples/A.txt --ratio 4000
build/inflate7z estimate examples/A.txt --layers 2000,4000
build/inflate7z estimate examples/A.txt 3
build/inflate7z pack examples/A.txt 3 my-sample.7z
7zz x my-sample.7z -oextracted
cmp examples/A.txt extracted/A.txt
```

`estimate` calculates the exact output size from the input length, filename and layer count. `payload_bytes` counts the outermost encoded stream. `archive_bytes` includes the 7z headers.

`pack` takes one regular file and stores its basename. An empty input produces an empty-file entry. The encoder writes in chunks to a temporary file on the destination volume and publishes the finished archive at a new path. Ctrl-C cancels the operation and cleans up the temporary file on exit. On macOS and Linux, the CLI destination filesystem must support hard links, as APFS and ext4 do. Windows publishes the completed file with a same-volume move.

## License and credits

Inflate7z uses the [Apache License 2.0](LICENSE). [Evihcra](https://github.com/Henglie/Evihcra/pull/3) inspired the project and its single-layer DEFLATE design.

[BZip2 coding design by Hansen0223](https://github.com/Henglie/Evihcra/pull/6).

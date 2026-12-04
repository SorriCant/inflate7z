# Inflate7z

[简体中文](README.md) · English

Inflate7z is an open-source archive manager for Windows, macOS and Linux. Its specialty is **reverse compression**. It encodes a small file into a larger `.7z` archive, one layer at a time. A compatible extractor restores the original file in a single operation.

A text file containing just the letter `A` takes up **1 byte**. After three layers of encoding, the archive is **24.3 MB**. Extract it with 7-Zip, WinRAR, Bandizip or MacZip and you get the same one-byte text file back. To try it with your own extractor, download the [two-layer sample (84 KB)](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer2.7z).

For everyday use, Inflate7z can also create ZIP, 7z and tar.gz archives, open common formats including RAR, extract selected files and test archive integrity.

## Download and install

The installers themselves have one layer of reverse compression. Download the `.7z` for your platform and extract it once with 7-Zip or MacZip to get the installer.

| Platform | Download v1.1.0 | After extraction |
|---|---:|---|
| Windows x64 | [1.26 GB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-windows-x64-setup.exe.7z) | Run the 4.35 MB EXE installer. |
| macOS 13+ · Apple Silicon | [1.06 GB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-macOS-arm64.dmg.7z) | Open the 3.67 MB DMG and drag the app into Applications. |
| Debian 12 / Ubuntu 24.04 · amd64 | [340 MB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/inflate7z_1.1.0_amd64.deb.7z) | Install the 1.17 MB DEB with your package manager. |

![Browsing a ZIP archive in Inflate7z on macOS](docs/archive-browser-macos.png)

## Create your first reverse archive

The desktop interface uses Simplified Chinese.

1. Click **新建** (New) and add a small file.
2. Under **格式** (Format), choose **反向压缩 (.7z)** and select the number of layers. The dialog shows the predicted archive size, expansion ratio and available disk space.
3. Click **创建** (Create). Open the archive with your extractor and compare the restored file with the original.

## How it works and how many layers fit

Inflate7z represents each input byte with a separate DEFLATE block. The block contains a Huffman table, the byte encoded with that table, and an end-of-block symbol. The extractor reads the table to recover the byte. With this encoding, a block takes 2,316 bits, so two input bytes become 579 bytes. **Each layer expands the encoded data by about 289.5 times.** The 7z header records the order of the layers so the extractor can work back from the outermost layer to the original file.

**Seven layers is the theoretical limit for this encoding. Five layers have been decoded end to end.** Starting with a single byte, the eighth layer would need about 49.42 EB, beyond the roughly 18.45 EB that a 64-bit 7z size field can represent. Larger inputs reach the limit sooner. Available disk space also limits the archives you can create. [Size formula and derivation](docs/technical.en.md)

## Test archives

The first three samples all contain the same [A.txt](examples/A.txt), a single letter `A`. They let you compare the effect of each extra layer. The sizes below include the 7z headers.

| Sample download | Archive size | What to try |
|---|---:|---|
| [A.txt · one layer](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer1.7z) | 379 bytes | Extract the smallest sample and check the file size. The original is exactly one byte. |
| [A.txt · two layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer2.7z) | 84,053 bytes | A quick test with your own extractor. A single extraction produces `A.txt` directly. |
| [A.txt · three layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer3.7z) | 24,305,081 bytes | The compatibility sample. 7-Zip, WinRAR, Bandizip and MacZip all recovered the same byte. |
| [Chinese text · two layers](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/hello-layer2.7z) | 18,019,458 bytes | Open the extracted 215-byte [hello.txt](examples/hello.txt) in a text editor to compare the characters, punctuation and line breaks. |

The same letter `A` was used for two larger tests. On macOS, a 7.04 GB four-layer archive was written to disk and extracted. On Linux, 7-Zip read an entire 2.037 TB five-layer virtual archive generated on demand and recovered `A`. [Four-layer results](results/macos-layer4.json) · [Five-layer results](results/linux-layer5.json) · [Sample SHA-256 digests](examples/manifest.json)

## License and credits

Inflate7z uses the [Apache License 2.0](LICENSE). [Evihcra](https://github.com/Henglie/Evihcra/pull/3) inspired the project and its single-layer DEFLATE design.

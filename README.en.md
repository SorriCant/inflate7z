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

The current encoding has a theoretical limit of seven layers. Five layers have been decoded end to end. The input size and available disk space determine how many layers will fit. [Encoding and CLI guide](docs/technical.en.md) · [Test results](results/README.md)

## License and credits

Inflate7z uses the [Apache License 2.0](LICENSE). [Evihcra](https://github.com/Henglie/Evihcra/pull/3) inspired the project and its single-layer DEFLATE design.

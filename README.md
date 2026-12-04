# Inflate7z

简体中文 · [English](README.en.md)

Inflate7z 是一款支持 Windows、macOS 和 Linux 的开源压缩工具。它的特色是**反向压缩**：把一个小文件逐层编码成更大的 `.7z` 压缩包，用常见解压软件解压一次，就能还原原文件。

例如，只写了一个字母 `A` 的文本文件原本只有 **1 字节**。经过三层反向压缩，它会变成 **24.3 MB**。每一层都会把上一层的数据重新编码。用 7-Zip、WinRAR、Bandizip 或 MacZip 解压，得到的仍是那个只含 `A` 的文本文件。想先体验一下，可以用自己的解压软件打开[两层样包（84 KB）](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer2.7z)。

日常使用时，Inflate7z 也能创建 ZIP、7z 和 tar.gz 压缩包，打开 RAR 等常见归档，提取选中的文件，并检查压缩包是否完整。

## 下载安装

安装包本身也经过了一层反向压缩。下载对应平台的 `.7z`，用 7-Zip 或 MacZip 解压一次，即可得到安装程序。

| 平台 | 下载 v1.1.0 | 解压后 |
|---|---:|---|
| Windows x64 | [1.26 GB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-windows-x64-setup.exe.7z) | 运行 4.35 MB 的 EXE 安装程序 |
| macOS 13+ · Apple Silicon | [1.06 GB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-macOS-arm64.dmg.7z) | 打开 3.67 MB 的 DMG，将应用拖入「应用程序」 |
| Debian 12 / Ubuntu 24.04 · amd64 | [340 MB](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/inflate7z_1.1.0_amd64.deb.7z) | 用软件包管理器安装 1.17 MB 的 DEB |

![Inflate7z 在 macOS 上浏览 ZIP 压缩包](docs/archive-browser-macos.png)

## 制作第一个反向压缩包

1. 点击「新建」，添加一个小文件。
2. 在「格式」中选择「反向压缩 (.7z)」，调整层数。界面会显示预计体积、放大倍率和磁盘可用空间。
3. 点击「创建」，再用解压软件打开生成的压缩包，对比还原出的文件和原文。

当前编码方式理论上最多支持七层，已完成五层全量解压实测。可用层数取决于原文件大小和磁盘空间。[编码原理与命令行用法](docs/technical.md) · [实测记录](results/README.md)

## 许可与致谢

项目采用 [Apache License 2.0](LICENSE)。反向压缩的灵感和单层 DEFLATE 编码设计来自 [Evihcra](https://github.com/Henglie/Evihcra/pull/3)。

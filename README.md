# Inflate7z

简体中文 · [English](README.en.md)

**Inflate7z 2.0 可以按你指定的大小生成反向压缩包。** 例如，把 1 字节的 `A.txt` 的目标大小设为 `10000 B`，程序会自动安排两层 BZip2 编码，生成恰好 10,000 字节的 `.7z` 文件。用 7-Zip 解压一次，就能还原原来的 `A.txt`。[下载 10,000 字节的样包](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-10000B.7z)

**2.0 新增三种设置方式**

- **按最终大小**指定完整归档的大小，可输入精确字节数、`10 MB` 或 `1.5 MiB`。目标大小包含 7z 包头。
- **按最终倍率**指定归档要放大多少倍。例如输入 `4000`，程序会自动选择层数和每层倍率。
- **按层设置**可以逐层填写倍率，也可以从自动生成的方案开始微调。

创建前可以预览每层大小、最终归档大小，以及与目标相差多少字节。Inflate7z 是一款支持 Windows、macOS 和 Linux 的开源归档工具，也能创建 ZIP、7z 和 tar.gz 归档，从 RAR 等常见归档中提取文件，并检查归档完整性。

## 下载安装

安装包本身也经过了一层反向压缩。下载对应平台的 `.7z`，用 7-Zip 或 MacZip 解压一次，即可得到安装程序。

| 平台 | 下载 v2.0.0 |
|---|---|
| Windows x64 | [EXE · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/Inflate7z-2.0.0-windows-x64-setup.exe.7z) |
| macOS 13+ · Apple Silicon | [DMG · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/Inflate7z-2.0.0-macOS-arm64.dmg.7z) |
| Debian 12 / Ubuntu 24.04 · amd64 | [DEB · .7z](https://github.com/SorriCant/inflate7z/releases/download/v2.0.0/inflate7z_2.0.0_amd64.deb.7z) |

![Inflate7z 在 macOS 上浏览 ZIP 压缩包](docs/archive-browser-macos.png)

## 制作第一个反向压缩包

1. 点击「新建」，添加一个小文件。
2. 在「格式」中选择「反向压缩 (.7z)」，选择「最终倍率」「最终大小」「逐层倍率」或「经典 DEFLATE」。界面会显示预计体积、放大倍率和磁盘可用空间。
3. 点击「创建」，再用解压软件打开生成的压缩包，对比还原出的文件和原文。

## 反向压缩原理与层数上限

**BZip2 目标模式。** 可以指定完整归档的大小（如 `10 MB` 或 `1.5 MiB`）、最终倍率，或从内到外用逗号分隔的逐层倍率。前两种方式自动选层。切换到「逐层倍率」会带入刚才的方案，用 `@字节数` 锁定每层大小，也可以改填倍率。预览列出每层实际字节数、倍率和最终归档大小。最终倍率包含 7z 包头；逐层倍率以该层 BZip2 数据流的完整大小计算。

每个输入字节对应一个非空 BZip2 数据块。编码器选择 2 至 6 张哈夫曼表并调整码长的排列顺序。独立解码测试覆盖了全部 256 种字节值与 27 至 5,223 B 的每个整数块长。若一层输入为 `n` 字节，加上流头尾后，该层可生成 `27n + 14` 至 `5223n + 14` 之间的每个整数字节数。7z 包头记录 BZip2 解码顺序；创建时各层在内存中串流，直接写出最终归档。

完整归档还要计入文件名和可变长头部。界面会在创建前显示实际大小及其与目标的差额。从 1 字节起按最小块长编码，7z 长度字段最多能容纳 13 层 BZip2；实际写入还受磁盘和平台文件大小限制。空文件的成品大小固定，倍率无定义。[目标大小实测](results/targets-v2.json) · [逐块解码验证](tests/verify_widths.py)

### 经典 DEFLATE 模式

在经典模式下，同一个 1 字节的 `A.txt` 经过三层编码后，归档大小为 24,305,081 字节（约 24.3 MB）。[下载三层样包](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer3.7z)

Inflate7z 用一个独立的 DEFLATE 块表示一个输入字节。块里包含一张哈夫曼码表、用这张表编码的字节，以及结束标记。解压器需要读这张表才能还原那个字节。按本项目的编码方式，每个块占 2,316 位，两个字节就会编码成 579 字节，所以**每增加一层，编码数据约变为上一层的 289.5 倍**。7z 包头记录了各层的顺序，解压软件会从最外层一路还原到原文。

**理论上限是七层，当前完整解压实测达到五层。** 从 1 字节开始，第八层的编码数据约为 49.42 EB，超出 7z 的 64 位长度字段能表示的约 18.45 EB。输入越大，能容纳的层数越少；实际创建时还要看磁盘余量。

### 精确体积怎么算？7z 头部记录了什么？

设非空原文件大小为 `S₀` 字节。每层只在整个 DEFLATE 流的末尾对齐到字节，最后再加上一次 7z 包头。

```text
Sₙ₊₁ = ceil(2316 × Sₙ / 8) = ceil(579 × Sₙ / 2)
```

从 1 字节开始，第四、五层的编码数据分别为 7,036,289,684 和 2,037,005,863,518 字节。第七层需要 170,721,970,672,909,460 字节，第八层需要 49,424,010,509,807,288,670 字节。

每两个块固定占 579 字节，因此编码器可以从任意输出区间反推出所需的输入字节。7z 在同一个 Folder 中串联方法 ID 为 `04 01 08` 的 DEFLATE 编码器，记录各中间流的大小及原文 CRC32，并写入普通文件属性供 MacZip 识别。文件名、内容和层数相同时，输出可逐字节复现。7-Zip 25.01 的解析器另有每个 Folder 最多 64 个编码器的限制。[7z 大小字段](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt#L209-L218) · [7-Zip 解析器上限](https://github.com/ip7z/7zip/blob/25.01/CPP/7zip/Archive/7z/7zIn.cpp#L66-L67)

## 测试样本

这两个 BZip2 样本展示精确到字节的最终大小，以及自动选层的结果。 [1,001 B](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-1001B.7z) · [10,000 B](https://raw.githubusercontent.com/SorriCant/inflate7z/v2.0.0/examples/A-10000B.7z)

两份 BZip2 样包均已用 7-Zip 25.01、MacZip 2.4 自带的 Vita7 解码库、WinRAR 7.23 和 Bandizip 7.47 逐字节还原。Windows 软件通过 CrossOver 运行。macOS 的 bsdtar 成功提取单层包，双层包提示不支持此编码链。 [验证结果](results/compatibility-v2.json)

下表前三个经典模式样包使用同一份 [A.txt](examples/A.txt)，内容只有一个字母 `A`，方便直接比较层数对体积的影响。表中大小包含 7z 包头。

| 样包下载 | 归档大小 | 可以验证什么 |
|---|---:|---|
| [A.txt · 一层](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer1.7z) | 379 字节 | 最小示例。解压后查看文件大小，原文恰好是 1 字节。 |
| [A.txt · 两层](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer2.7z) | 84,053 字节 | 适合快速试用。执行一次解压，就会直接得到 `A.txt`。 |
| [A.txt · 三层](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/A-layer3.7z) | 24,305,081 字节 | 兼容性样本。7-Zip、WinRAR、Bandizip 和 MacZip 均已还原出相同的原文。 |
| [中文短信 · 两层](https://raw.githubusercontent.com/SorriCant/inflate7z/v1.1.0/examples/hello-layer2.7z) | 18,019,458 字节 | 解压后得到 215 字节的 [hello.txt](examples/hello.txt)。用文本编辑器打开，可核对中文、标点和换行。 |

更高层数也用同一个字母 `A` 验证过：Mac 上生成并解开了 7.04 GB 的四层实体包；Linux 上按需生成了 2.037 TB 的五层虚拟包，7-Zip 读完整个归档后还原出了 `A`。[四层实测](results/macos-layer4.json) · [五层实测](results/linux-layer5.json) · [样本 SHA-256](examples/manifest.json)

在 macOS 上可用 MacZip 打开多层样包。实测系统归档实用工具无法提取两层样包，系统 `bsdtar` 提示不支持这种过滤器组合。WinRAR 和 Bandizip 的实测使用了 CrossOver 中的 Windows x64 版本。[兼容性记录](results/README.md)

## 编译与使用

### 编译命令行工具并验证样包

命令行版使用 C++17 和 CMake，运行测试需要 Python 3。构建桌面版时开启 `-DINFLATE7Z_DESKTOP=ON`，并提供 wxWidgets 3.2。三平台的完整构建、打包及安装验证命令见[桌面构建工作流](.github/workflows/desktop.yml)。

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

`estimate` 根据原始文件长度、文件名和层数精确计算最终字节数。输出中的 `payload_bytes` 为最外层编码流大小，`archive_bytes` 还包括 7z 头部。`pack` 接受一个普通文件，保留其基本文件名。空文件使用 7z 的空文件条目。工具按块写入，在目标卷上完成后发布成品；目标路径须尚未被占用。按 Ctrl-C 取消，临时文件会随正常退出清理。macOS/Linux 命令行编码器的输出目录需要支持硬链接，例如 APFS 或 ext4。Windows 使用同卷移动发布输出。

## 许可与致谢

项目采用 [Apache License 2.0](LICENSE)。反向压缩的灵感和单层 DEFLATE 编码设计来自 [Evihcra](https://github.com/Henglie/Evihcra/pull/3)。

单字节 BZip2 块的码表设计参考了 [Hansen0223 的实现](https://github.com/Henglie/Evihcra/pull/6)。

# inflate7z

简体中文 · [English](README.en.md)

## 桌面版 1.1.0

Inflate7z 可以浏览归档、提取选中项目、创建普通压缩包，或把单个文件反向编码成指定层数的 7z。桌面版随附 7-Zip 26.06 引擎，文件在本机处理。

**先解压，再安装。** 桌面版的三个安装程序均由 Inflate7z 自己做了一层反向压缩。下载对应平台的 `.7z`，用已有的 7-Zip 或 MacZip 执行一次「全部解压」，即可得到安装程序。下表按十进制 GB / MB 标示大小。

| 平台 | 下载反向压缩包 | 解压后 | 安装 |
|---|---:|---:|---|
| macOS 13+ · Apple Silicon | [1.06 GB · .7z](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-macOS-arm64.dmg.7z) | 3.67 MB · DMG | 打开 DMG 并拖入「应用程序」。本地签名，未做 Apple 公证。 |
| Windows x64 | [1.26 GB · .7z](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/Inflate7z-1.1.0-windows-x64-setup.exe.7z) | 4.35 MB · EXE | 运行每用户 EXE 安装程序。未使用 Authenticode 签名。 |
| Debian 12 / Ubuntu 24.04 · amd64 | [340 MB · .7z](https://github.com/SorriCant/inflate7z/releases/download/v1.1.0/inflate7z_1.1.0_amd64.deb.7z) | 1.17 MB · DEB | 运行 `sudo apt install ./inflate7z_1.1.0_amd64.deb`。使用系统 wxGTK 3.2。 |

- **普通压缩**：点「新建」，添加文件或文件夹，选择 ZIP、7z 或 tar.gz，再选择压缩级别及输出目录。
- **反向压缩**：在同一对话框选择「反向压缩 (.7z)」，添加一个文件并选择 1～7 层。对话框显示精确归档字节数、倍率和磁盘可用空间。空间不足或层数超出格式上限时无法开始。
- **解压和测试**：拖入归档或点「打开」。双击文件夹逐级浏览，再用「提取所选」「全部解压」或「测试」。提取时在所选位置新建文件夹。支持 ZIP、7z、RAR、TAR、gzip 和 tar.gz 的普通文件及目录。耗时操作可取消。

[安装包验收记录](results/desktop-1.1.0.md) · [反向发行校验](results/v1.1.0-reverse-delivery.json)

![macOS 上浏览 ZIP 文件](docs/archive-browser-macos.png)

## 反向编码原理

一个文件可以编码成比原文大很多的标准 7z 归档。inflate7z 把每个原始字节写成独立的 DEFLATE 动态哈夫曼块，再按指定层数编码上一层的数据。解压器按归档声明的编码链执行一次提取，即可还原原文件名和内容。

例如，仓库里的 [A.txt](examples/A.txt) 只有一个字节 `0x41`。[三层样包](examples/A-layer3.7z) 有 **24,305,081 字节**。7-Zip、MacZip、WinRAR 和 Bandizip 均实测还原出相同的 `A.txt`。Mac 四层实体包与 Linux 五层虚拟包也已通过完整解压。五层测试中，7-Zip 23.01 在 3 小时 48 分 4.32 秒内读取了全部 2,037,005,863,649 字节，还原内容与原文逐字节一致。具体测试环境见[测试结果](results/README.md)。

## 下载和试用

| 原文件 | 层数 | 完整归档大小 | 样包 |
|---|---:|---:|---|
| A.txt，1 字节 | 1 | 379 B | [A-layer1.7z](examples/A-layer1.7z) |
| A.txt，1 字节 | 2 | 84,053 B | [A-layer2.7z](examples/A-layer2.7z) |
| A.txt，1 字节 | 3 | 24,305,081 B | [A-layer3.7z](examples/A-layer3.7z) |
| [hello.txt](examples/hello.txt)，215 字节中文文本 | 2 | 18,019,458 B | [hello-layer2.7z](examples/hello-layer2.7z) |

在 GitHub 文件页面选择 **Download raw file**。在 MacZip 中点「全部解压」，或在终端执行以下命令。原文件及归档的 SHA-256 见[样本清单](examples/manifest.json)。

```sh
7zz x examples/A-layer3.7z -oextracted
cmp examples/A.txt extracted/A.txt
```

## 编译与使用

命令行版使用 C++17 和 CMake，运行测试需要 Python 3。构建桌面版时开启 `-DINFLATE7Z_DESKTOP=ON`，并提供 wxWidgets 3.2。三平台的完整构建、打包及安装验证命令见[桌面构建工作流](.github/workflows/desktop.yml)。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure

build/inflate7z estimate examples/A.txt 3
build/inflate7z pack examples/A.txt 3 my-sample.7z
```

`estimate` 根据原始文件长度、文件名和层数精确计算最终字节数。输出中的 `payload_bytes` 为最外层 DEFLATE 字节数，`archive_bytes` 还包括 7z 头部。`pack` 接受一个普通文件，保留其基本文件名。空文件使用 7z 的空文件条目。工具按块写入，在目标卷上完成后发布成品；目标路径须尚未被占用。按 Ctrl-C 取消，临时文件会随正常退出清理。macOS/Linux 命令行编码器的输出目录需要支持硬链接，例如 APFS 或 ext4。Windows 使用同卷移动发布输出。

## 最大放大层数

对非空输入，令 `S₀` 为原始字节数。当前模板中，每个输入字节编码为 2,316 bit，每层末尾对齐到字节：

```text
Sₙ₊₁ = ceil(2316 × Sₙ / 8) = ceil(579 × Sₙ / 2)
```

对一字节的 A，第四层正文为 **7,036,289,684 B**，第五层为 **2,037,005,863,518 B**。第七层为 **170,721,970,672,909,460 B**；第八层需要 **49,424,010,509,807,288,670 B**，超过 7z 的 64 位大小字段。因此以该模板编码任何非空输入最多能到七层，更大的输入会更早到达上限。7-Zip 25.01 另有每个 Folder 最多 64 个编码器的解析限制。实际可写层数还受文件系统、磁盘余量与解码器支持影响。[7z 大小字段](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt#L209-L218) · [7-Zip 25.01 解析源码](https://github.com/ip7z/7zip/blob/25.01/CPP/7zip/Archive/7z/7zIn.cpp#L66-L67)

## 编码与兼容性

每块的码表、一个字面量和块结束符均由解码器解析。两块合计 579 字节，编码器据此可以直接计算任意输出区间对应的输入字节。7z Folder 中串联若干个方法 ID 为 `04 01 08` 的 DEFLATE 编码器，每个中间流都记录准确大小，末端记录原文 CRC32。归档还明确写入普通文件属性，MacZip 据此识别文件类型。对同一个基本文件名、内容和层数，输出可逐字节复现。

兼容性取决于解压软件是否支持同一 Folder 内连续多个 DEFLATE。已测版本见[结果表](results/README.md)。本次使用的 macOS 归档实用工具无法提取双层样包，系统 bsdtar 报告不支持这一过滤器组合。在访达中可使用「打开方式 → MacZip」。

## 许可与来源

项目采用 [Apache License 2.0](LICENSE)。单字节宽动态哈夫曼块的设计参考 [Evihcra PR #3](https://github.com/Henglie/Evihcra/pull/3)。独立项目实现了该块模板的多层可寻址编码、7z 封装和端到端验证。[DEFLATE 规范](https://www.rfc-editor.org/rfc/rfc1951) · [7z 格式规范](https://github.com/ip7z/7zip/blob/25.01/DOC/7zFormat.txt)

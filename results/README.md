# 实测记录

下列用例均以提取出的文件名和内容为验收依据。历史样包随仓库提供，清单记录原文和归档的 SHA-256。

| 样包 | 测试环境 | 实际结果 |
|---|---|---|
| 一、二、三层 A.txt；二层中文 hello.txt | macOS，7-Zip 25.01 CLI | 四个样包均逐字节还原 |
| 二层中文 hello.txt | macOS，MacZip 2.4 GUI | 「全部解压」后逐字节还原 |
| 三层 A.txt | macOS，MacZip 2.4 GUI | 单次解压得到 1 B，内容为 A |
| 三层 A.txt | Windows x64 版 WinRAR 7.23、Bandizip 7.47.0.1，在 CrossOver 中运行 | 两款软件均单次解压并通过原文比对 |
| 四层 A.txt，7,036,289,803 B | macOS 27.2.1 arm64，7-Zip 25.01 CLI、MacZip 2.4 GUI | 两款软件均从实体归档还原同名、同哈希文件。生成用时 3.55 秒，7-Zip 提取用时 48.55 秒 |
| 五层 A.txt，2,037,005,863,649 B | Linux x86_64，7-Zip 23.01 CLI，只读 FUSE | 单次提取通过，归档读取覆盖 100%，还原为 1 B；实际用时 13,684.32 秒 |

[小样本逐项记录](examples.json) · [Mac 四层数据及归档 SHA-256](macos-layer4.json) · [Linux 五层完整覆盖和清理记录](linux-layer5.json) · [随附原始资料](../examples/manifest.json)

## 复现四层

```sh
build/inflate7z estimate examples/A.txt 4
build/inflate7z pack examples/A.txt 4 A-layer4.7z
7zz x A-layer4.7z -oseven-out
cmp examples/A.txt seven-out/A.txt
```

MacZip 验证使用独立输出目录，并以同样的方式比较提取出的 A.txt。

## 在 Linux 上验证五层

该用例通过 FUSE 提供标准解压器需要的 seek/read 接口。只读文件的每个字节由同一归档编码器实时生成。测试先用三层实体包逐字节校验虚拟文件，再让标准 7-Zip 从五层虚拟档案中实际提取 A.txt。记录 FUSE 实际处理的读取字节数及所有读取区间的并集；重复读取不会增加覆盖量。

依赖为 libfuse3 开发包、可用的 /dev/fuse、fusermount3、7-Zip、GNU time、zlib 和 CMake。在专用空目录中运行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DINFLATE7Z_FUSE=ON
cmake --build build
run=$(mktemp -d)
RUN_DIR="$run" SAMPLE_DIR="$PWD/examples" MOUNT_TOOL="$PWD/build/inflate7z-mount" \
  SEVENZIP="$(command -v 7zz || command -v 7z)" tests/verify-linux.sh
```

成功退出前，脚本会逐字节比较还原内容、检查覆盖量等于完整归档长度并卸载虚拟文件。RUN_DIR 中留下精简日志和 1 字节的解压结果，供核对后删除。

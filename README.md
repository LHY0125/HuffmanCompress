# 哈夫曼压缩与解压工具

这是一个基于哈夫曼编码（Huffman Coding）的简单文件压缩和解压工具，使用 C 语言编写。

## 功能

- **压缩**: 将任意文件压缩为 `.huff` 格式。
- **解压**: 将 `.huff` 文件还原为原始文件。
- 支持所有类型的文件（文本、二进制、图片等）。

## 编译

本项目使用 `Makefile` 进行管理，需要安装 GCC 编译器和 Make 工具（如 MinGW）。

在项目根目录下运行：

```bash
make
```

或者使用 Windows 上的 `mingw32-make`：

```bash
mingw32-make
```

编译成功后，可执行文件将生成在 `bin/main.exe`。

## 使用方法

### 压缩文件

```bash
./bin/main.exe -c <输入文件> <输出文件>
```

示例：

```bash
./bin/main.exe -c test/input.txt test/output.huff
```

### 解压文件

```bash
./bin/main.exe -d <输入文件> <输出文件>
```

示例：

```bash
./bin/main.exe -d test/output.huff test/decompressed.txt
```

## 文件结构

- `src/`: 源代码文件
  - `main.c`: 程序入口，参数解析。
  - `huffman.c`: 哈夫曼树构建、编码生成等核心算法。
  - `compress.c`: 压缩逻辑实现。
  - `decompress.c`: 解压逻辑实现。
  - `file_io.c`: 文件读写和位操作辅助函数。
- `include/`: 头文件
  - `huffman.h`: 数据结构定义和函数声明。
  - `file_io.h`: 文件 I/O 接口声明。
- `bin/`: 存放编译后的可执行文件。
- `obj/`: 存放编译过程中的目标文件。
- `test/`: 存放测试文件。

## 注意事项

- 压缩文件包含特定的文件头，用于存储重建哈夫曼树所需的信息。
- 请确保解压时使用的输出文件名不与现有重要文件冲突，以免覆盖。

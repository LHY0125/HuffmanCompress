CC = gcc
# 使用 iup-3.31_Win64_dllw6_lib (最佳选择：MinGW 动态库 + 头文件)
IUP_DIR = libs/iup-3.31_Win64_dllw6_lib

CFLAGS = -Wall -Wextra -Iinclude -I$(IUP_DIR)/include
# 链接动态库
LDFLAGS = -L$(IUP_DIR) -liup -lgdi32 -lcomdlg32 -lcomctl32 -luuid -lole32

SRC_CORE = src/huffman.c src/file_io.c src/compress.c src/decompress.c src/archive.c src/chunk.c
SRC_CLI = src/main.c
SRC_GUI = src/gui_main.c

OBJ_CORE = obj/huffman.o obj/file_io.o obj/compress.o obj/decompress.o obj/archive.o obj/chunk.o
OBJ_CLI = obj/main.o
OBJ_GUI = obj/gui_main.o

TARGET_CLI = bin/huffman.exe
TARGET_GUI = bin/huffman_gui.exe

all: cli gui

cli: $(TARGET_CLI)
gui: $(TARGET_GUI) copy_dll

# 命令行版本
$(TARGET_CLI): $(OBJ_CORE) $(OBJ_CLI)
	$(CC) $(CFLAGS) -o $@ $^

# GUI 版本
$(TARGET_GUI): $(OBJ_CORE) $(OBJ_GUI)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) -mwindows

# 复制 DLL 到 bin 目录 (覆盖之前的)
copy_dll:
	cp "$(IUP_DIR)/iup.dll" bin/

# 编译核心对象文件
obj/%.o: src/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	del /Q obj\*.o bin\*.exe bin\*.dll

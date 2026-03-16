#include <stdio.h>
#include <string.h>
#include "../include/huffman.h"
#include "../include/compress.h"

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#endif

/*
 * 打印用法
 */
void printUsage(const char *progName)
{
    printf("用法:\n");
    printf("  压缩: %s -c <输入文件> <输出文件>\n", progName);
    printf("  解压: %s -d <输入文件> <输出文件>\n", progName);
}

/*
 * 命令行进度回调
 */
void cliProgressCallback(float progress, const char *msg)
{
    printf("[%.0f%%] %s\n", progress * 100, msg);
}

int main(int argc, char *argv[])
{
    // 设置控制台编码为UTF-8,防止中文乱码
#ifdef _WIN32
    system("chcp 65001 > nul"); // 设置控制台编码为UTF-8
    SetConsoleOutputCP(65001);  // 设置控制台输出编码
    SetConsoleCP(65001);        // 设置控制台输入编码
    _mkdir("records");
#endif

    if (argc != 4)
    {
        printUsage(argv[0]);
        return 1;
    }

    const char *mode = argv[1];
    const char *inputFile = argv[2];
    const char *outputFile = argv[3];

    if (strcmp(mode, "-c") == 0)
    {
        printf("正在压缩 %s 到 %s ...\n", inputFile, outputFile);
        compressFile(inputFile, outputFile, cliProgressCallback, NULL); // 无密码
    }
    else if (strcmp(mode, "-d") == 0)
    {
        printf("正在解压 %s 到 %s ...\n", inputFile, outputFile);
        decompressFile(inputFile, outputFile, cliProgressCallback, NULL); // 无密码
    }
    else
    {
        printf("无效的选项: %s\n", mode);
        printUsage(argv[0]);
        return 1;
    }

    return 0;
}
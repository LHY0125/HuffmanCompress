#ifndef ARCHIVE_H
#define ARCHIVE_H

#include <stdio.h>

// 归档文件
// inputPath: 输入文件或文件夹路径
// outputArchive: 输出归档文件路径
// progressCallback: 进度回调
// 返回 1 成功，0 失败
int archiveFiles(const char *inputPath, const char *outputArchive, void (*progressCallback)(float, const char*));

// 解归档文件
// inputArchive: 输入归档文件路径
// outputDir: 输出目录路径
// progressCallback: 进度回调
// 返回 1 成功，0 失败
int extractArchive(const char *inputArchive, const char *outputDir, void (*progressCallback)(float, const char*));

#endif // ARCHIVE_H
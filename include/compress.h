#ifndef COMPRESS_H
#define COMPRESS_H

// 压缩文件
// inputFile: 输入文件路径
// outputFile: 输出文件路径
// progressCallback: 进度回调函数
// password: 加密密码 (NULL 或空字符串表示不加密)
void compressFile(const char *inputFile, const char *outputFile, void (*progressCallback)(float, const char*), const char *password);

// 解压文件
// inputFile: 输入文件路径
// outputFile: 输出文件路径
// progressCallback: 进度回调函数
// password: 解密密码 (NULL 或空字符串表示无密码)
void decompressFile(const char *inputFile, const char *outputFile, void (*progressCallback)(float, const char*), const char *password);

#endif // COMPRESS_H

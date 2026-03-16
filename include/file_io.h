#ifndef FILE_IO_H
#define FILE_IO_H

#include <stdio.h>

// 缓冲区大小定义 (64KB)
#define BUFFER_SIZE (64 * 1024)

// 设置加密密钥 (NULL 表示不加密)
void setEncryptionKey(const unsigned char *key, int keyLen);

// 初始化位写入缓冲区
void initBitWriter(FILE *out);

// 写入一个位（0 或 1）
void writeBit(FILE *out, int bit);

// 刷新缓冲区，将剩余的位写入文件
void flushBits(FILE *out);

// 初始化位读取缓冲区
void initBitReader(FILE *in);

// 读取一个位（返回 0 或 1，如果到达文件末尾返回 -1）
int readBit(FILE *in);

// 写入文件头（包括字符频率表）
void writeHeader(FILE *out, unsigned long freq[]);

// 读取文件头（读取字符频率表）
int readHeader(FILE *in, unsigned long freq[]);

// 显示进度条
void printProgress(unsigned long current, unsigned long total);

#endif // FILE_IO_H

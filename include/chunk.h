#ifndef CHUNK_H
#define CHUNK_H

#include <stdio.h>

// 分块大小 (例如 1MB)
#define CHUNK_SIZE (1024 * 1024)

// 压缩后的块头结构
typedef struct {
    unsigned long compressedSize; // 压缩后的数据大小 (不含此头部)
    unsigned long originalSize;   // 原始数据大小
    // 这里不再存储完整的频率表 (256 * 4 bytes = 1KB)，太浪费了
    // 可以存储精简版频率表或者规范哈夫曼编码表
    // 为了简单，我们还是存完整频率表，虽然有 1KB 开销，但对于 1MB 块来说还可以接受 (0.1%)
    unsigned long freq[256];      // 字符频率表
} ChunkHeader;

// 压缩数据块
// inputBuffer: 输入数据
// inputSize: 输入数据大小
// outputBuffer: 输出缓冲区 (需要足够大，例如 inputSize * 1.1 + HeaderSize)
// outputSize: 输出数据大小 (传出参数)
// 返回 1 成功，0 失败
int compressChunk(const unsigned char *inputBuffer, size_t inputSize, unsigned char *outputBuffer, size_t *outputSize);

// 解压数据块
// inputBuffer: 输入数据 (含 ChunkHeader)
// inputSize: 输入数据大小
// outputBuffer: 输出缓冲区
// outputSize: 输出数据大小 (传出参数)
// 返回 1 成功，0 失败
int decompressChunk(const unsigned char *inputBuffer, size_t inputSize, unsigned char *outputBuffer, size_t *outputSize);

#endif // CHUNK_H
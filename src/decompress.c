#include "../include/huffman.h"
#include "../include/file_io.h"
#include "../include/chunk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * 解压文件
 * progressCallback: 进度回调函数，参数为当前进度(0.0-1.0)和状态描述
 */
void decompressFile(const char *inputFile, const char *outputFile, void (*progressCallback)(float, const char *), const char *password)
{
    if (progressCallback)
        progressCallback(0.0, "Debug: decompressFile 函数已进入");

    clock_t start = clock();
    FILE *in = fopen(inputFile, "rb");
    if (!in)
    {
        if (progressCallback)
        {
            char errMsg[512];
            snprintf(errMsg, sizeof(errMsg), "错误：无法打开输入文件 %s", inputFile);
            progressCallback(1.0, errMsg);
        }
        else
        {
            perror("无法打开输入文件");
        }
        return;
    }

    FILE *out = fopen(outputFile, "wb");
    if (!out)
    {
        if (progressCallback)
        {
            char errMsg[512];
            snprintf(errMsg, sizeof(errMsg), "错误：无法创建输出文件 %s", outputFile);
            progressCallback(1.0, errMsg);
        }
        else
        {
            perror("无法创建输出文件");
        }
        fclose(in);
        return;
    }

    if (progressCallback)
        progressCallback(0.0, "开始多线程解压...");

    // 读取文件头 (魔数)
    char magic[5] = {0};
    fread(magic, 1, 4, in);
    if (strcmp(magic, "HUFF") != 0)
    {
        if (progressCallback)
            progressCallback(1.0, "错误：无效的文件格式。");
        fclose(in);
        fclose(out);
        return;
    }

    // 准备解密
    unsigned char *key = NULL;
    int keyLen = 0;
    int keyPos = 0;
    if (password && strlen(password) > 0)
    {
        keyLen = strlen(password);
        key = (unsigned char *)malloc(keyLen);
        memcpy(key, password, keyLen);
    }

    // 缓冲区
    // ChunkHeader (4+4+1024) + CompressedData
    // 最大的头部开销是 1032 字节。
    // 为了读取块，我们需要先读 8 字节的 header (CompressedSize + OriginalSize)
    // 但实际上我们不知道 CompressedSize。
    // 我们的 compressFile 逻辑是：[CompressedSize(4)][OriginalSize(4)][FreqTable][CompressedData]
    // 所以先读 4 字节的 CompressedSize 是安全的。

    // 获取文件总大小用于进度条
    fseek(in, 0, SEEK_END);
    unsigned long long totalBytes = (unsigned long long)_ftelli64(in);
    fseek(in, 4, SEEK_SET); // 跳过魔数

    unsigned char *chunkBuffer = (unsigned char *)malloc(CHUNK_SIZE * 2); // 预留足够空间
    size_t currentBufferSize = CHUNK_SIZE * 2;                            // 当前缓冲区大小
    unsigned char *outputBuffer = (unsigned char *)malloc(CHUNK_SIZE);

    unsigned long long processedBytes = 4; // 已处理的输入字节数

    while (processedBytes < totalBytes)
    {
        // 读取 Chunk 头部前 4 字节 (CompressedSize)
        unsigned long compressedSize = 0;
        size_t read = fread(&compressedSize, 1, sizeof(unsigned long), in);
        if (read < sizeof(unsigned long))
            break; // EOF

        // 解密头部 (如果是加密的)
        if (key)
        {
            unsigned char *p = (unsigned char *)&compressedSize;
            for (int i = 0; i < 4; ++i)
            {
                p[i] ^= key[keyPos % keyLen];
                keyPos++;
            }
        }

        if (progressCallback)
        {
            char debugMsg[256];
            sprintf(debugMsg, "Debug: 读取块 compressedSize = %lu", compressedSize);
            progressCallback((float)processedBytes / totalBytes, debugMsg);
        }

        // 安全检查：compressedSize 过大
        if (compressedSize > CHUNK_SIZE * 2)
        {
            if (progressCallback)
            {
                char debugMsg[256];
                sprintf(debugMsg, "错误：压缩块大小异常 (%lu) > 阈值 (%d)。文件可能损坏或解密失败。", compressedSize, CHUNK_SIZE * 2);
                progressCallback(1.0, debugMsg);
            }
            break;
        }

        // 计算该块剩余部分的大小
        // HeaderSize = 8 + 1024 = 1032 (Assuming 4-byte long)
        // 确保 remainingChunkSize 计算不会溢出
        size_t headerRemaining = sizeof(unsigned long) + sizeof(unsigned long) * 256;
        size_t remainingChunkSize = headerRemaining + compressedSize;

        // 动态调整 chunkBuffer 大小
        // 初始分配是 CHUNK_SIZE * 2，如果不足则 realloc
        // 注意：chunkBuffer 之前是 malloc(CHUNK_SIZE * 2)
        // 这里为了安全，我们检查是否需要更大空间
        if (remainingChunkSize + 4 > currentBufferSize)
        {
            // 需要扩容
            unsigned char *newBuffer = (unsigned char *)realloc(chunkBuffer, remainingChunkSize + 4 + 1024);
            if (!newBuffer)
            {
                if (progressCallback)
                    progressCallback(1.0, "错误：内存不足。");
                break;
            }
            chunkBuffer = newBuffer;
            currentBufferSize = remainingChunkSize + 4 + 1024;
        }

        // 将已读的 4 字节放入 buffer
        *(unsigned long *)chunkBuffer = compressedSize;

        // 读取剩余部分
        read = fread(chunkBuffer + 4, 1, remainingChunkSize, in);
        if (read < remainingChunkSize)
        {
            if (progressCallback)
                progressCallback(1.0, "错误：文件截断。");
            break;
        }

        // 解密剩余部分
        if (key)
        {
            for (size_t i = 0; i < remainingChunkSize; ++i)
            {
                chunkBuffer[4 + i] ^= key[keyPos % keyLen];
                keyPos++;
            }
        }

        // 解压块
        size_t outputSize = CHUNK_SIZE; // max output
        if (!decompressChunk(chunkBuffer, 4 + remainingChunkSize, outputBuffer, &outputSize))
        {
            if (progressCallback)
                progressCallback(1.0, "错误：解压失败，可能是密码错误。");
            break;
        }

        // 写入输出
        fwrite(outputBuffer, 1, outputSize, out);

        processedBytes += 4 + remainingChunkSize;

        if (progressCallback)
        {
            char msg[256];
            sprintf(msg, "正在解压... %.1f%%", (float)processedBytes / totalBytes * 100.0);
            progressCallback((float)processedBytes / totalBytes, msg);
        }
    }

    free(chunkBuffer);
    free(outputBuffer);
    if (key)
        free(key);

    fclose(in);
    fclose(out);

    clock_t end = clock();
    double time_spent = (double)(end - start) / CLOCKS_PER_SEC;

    if (progressCallback)
    {
        char msg[256];
        sprintf(msg, "解压完成！\n耗时: %.2f 秒", time_spent);
        progressCallback(1.0, msg);
    }
}
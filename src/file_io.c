#include "../include/file_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * 写入相关变量
 */
static unsigned char writeBuffer[BUFFER_SIZE];
static int writeBufferPos = 0;        // 当前在 buffer 中的字节位置
static unsigned char currentByte = 0; // 当前正在构建的字节
static int writeBitCount = 0;         // 当前字节已写入的位数

/*
 * 读取相关变量
 */
static unsigned char readBuffer[BUFFER_SIZE];
static int readBufferPos = 0;             // 当前在 buffer 中的字节位置
static int readBufferEnd = 0;             // buffer 中有效数据的结束位置
static int readBitCount = 0;              // 当前字节已读取的位数
static unsigned char currentReadByte = 0; // 当前正在读取的字节

/*
 * 加密相关变量
 */
static unsigned char *encryptionKey = NULL;
static int encryptionKeyLen = 0;
static int encryptionKeyPos = 0; // 当前密钥流的位置

void setEncryptionKey(const unsigned char *key, int keyLen) {
    if (encryptionKey) {
        free(encryptionKey);
        encryptionKey = NULL;
    }
    if (key && keyLen > 0) {
        encryptionKey = (unsigned char*)malloc(keyLen);
        memcpy(encryptionKey, key, keyLen);
        encryptionKeyLen = keyLen;
    } else {
        encryptionKeyLen = 0;
    }
    encryptionKeyPos = 0;
}

/*
 * 内部辅助：对缓冲区进行 XOR 加密/解密
 * size: 缓冲区有效数据长度
 */
static void xorBuffer(unsigned char *buffer, int size) {
    if (!encryptionKey || encryptionKeyLen == 0) return;
    
    for (int i = 0; i < size; ++i) {
        buffer[i] ^= encryptionKey[encryptionKeyPos % encryptionKeyLen];
        encryptionKeyPos++;
    }
}

void initBitWriter(FILE *out) {
    (void)out; // 避免未使用参数警告，实际初始化只需重置变量
    writeBufferPos = 0;
    currentByte = 0;
    writeBitCount = 0;
    // 注意：不要在这里重置 encryptionKeyPos，因为可能在 initBitWriter 之前已经写入了其他加密数据
    // 或者我们约定 initBitWriter 是加密流的开始
    // 实际上，我们只对“压缩数据体”进行加密，文件头不加密（除了加密标志）
    // 为了简单，我们只在 flushBuffer 时加密
}

/*
 * 内部函数：将缓冲区写入文件
 */
static void flushBuffer(FILE *out) {
    if (writeBufferPos > 0) {
        // 在写入前加密
        xorBuffer(writeBuffer, writeBufferPos);
        
        fwrite(writeBuffer, 1, writeBufferPos, out);
        writeBufferPos = 0;
    }
}

void writeBit(FILE *out, int bit)
{
    if (bit)
    {
        currentByte |= (1 << (7 - writeBitCount));
    }
    writeBitCount++;

    if (writeBitCount == 8)
    {
        writeBuffer[writeBufferPos++] = currentByte;
        currentByte = 0;
        writeBitCount = 0;

        if (writeBufferPos == BUFFER_SIZE)
        {
            flushBuffer(out);
        }
    }
}

void flushBits(FILE *out)
{
    // 如果有未写满的字节，先写入缓冲区
    if (writeBitCount > 0)
    {
        writeBuffer[writeBufferPos++] = currentByte;
        currentByte = 0;
        writeBitCount = 0;
    }
    // 刷新缓冲区到文件
    flushBuffer(out);
}

/*
 * 初始化位读取缓冲区
 */
void initBitReader(FILE *in) {
    (void)in;
    readBufferPos = 0;
    readBufferEnd = 0;
    readBitCount = 0; // 强制 readBit 首次调用时读取新字节
    encryptionKeyPos = 0; // 解压开始，重置密钥流位置
}

int readBit(FILE *in) {
    // 如果当前字节的位读完了，或者还没开始读
    if (readBitCount == 0) {
        // 如果缓冲区读完了，或者还没开始读
        if (readBufferPos >= readBufferEnd) {
            readBufferEnd = fread(readBuffer, 1, BUFFER_SIZE, in);
            readBufferPos = 0;
            if (readBufferEnd == 0) {
                return -1; // 文件结束
            }
            
            // 解密缓冲区
            if (encryptionKey && encryptionKeyLen > 0) {
                // 注意：这里必须用与加密时完全相同的逻辑
                // 加密时是对 flushBuffer 里的数据 XOR
                // 解压时是对 readBuffer 里的数据 XOR
                for (int i = 0; i < readBufferEnd; ++i) {
                    readBuffer[i] ^= encryptionKey[encryptionKeyPos % encryptionKeyLen];
                    encryptionKeyPos++;
                }
            }
        }
        
        currentReadByte = readBuffer[readBufferPos++];
        readBitCount = 8;
    }
    
    int bit = (currentReadByte >> (readBitCount - 1)) & 1;
    readBitCount--;
    return bit;
}

void writeHeader(FILE *out, unsigned long freq[])
{
    // 写入魔数
    fwrite("HUFF", 1, 4, out);

    // 计算非零频率的字符数量
    unsigned short count = 0;
    unsigned long totalSize = 0;
    for (int i = 0; i < 256; i++)
    {
        if (freq[i] > 0)
        {
            count++;
            totalSize += freq[i];
        }
    }

    // 写入原始文件总大小
    fwrite(&totalSize, sizeof(unsigned long), 1, out);

    // 写入表的大小
    fwrite(&count, sizeof(unsigned short), 1, out);

    // 写入频率表条目
    for (int i = 0; i < 256; i++)
    {
        if (freq[i] > 0)
        {
            unsigned char ch = (unsigned char)i;
            fwrite(&ch, sizeof(unsigned char), 1, out);
            fwrite(&freq[i], sizeof(unsigned long), 1, out);
        }
    }
}

int readHeader(FILE *in, unsigned long freq[])
{
    char magic[4];
    if (fread(magic, 1, 4, in) != 4)
        return 0;
    if (memcmp(magic, "HUFF", 4) != 0)
        return 0;

    unsigned long totalSize;
    if (fread(&totalSize, sizeof(unsigned long), 1, in) != 1)
        return 0;

    unsigned short count;
    if (fread(&count, sizeof(unsigned short), 1, in) != 1)
        return 0;

    // 清空频率表
    for (int i = 0; i < 256; i++)
        freq[i] = 0;

    for (int i = 0; i < count; i++)
    {
        unsigned char ch;
        unsigned long f;
        if (fread(&ch, sizeof(unsigned char), 1, in) != 1)
            return 0;
        if (fread(&f, sizeof(unsigned long), 1, in) != 1)
            return 0;
        freq[ch] = f;
    }

    return 1;
}

/*
 * 显示进度条
 */
void printProgress(unsigned long current, unsigned long total)
{
    const int barWidth = 50;
    float progress = (float)current / total;
    if (progress > 1.0)
        progress = 1.0;

    int pos = (int)(barWidth * progress);

    printf("\r[");
    for (int i = 0; i < barWidth; ++i)
    {
        if (i < pos)
            printf("=");
        else if (i == pos)
            printf(">");
        else
            printf(" ");
    }
    printf("] %d%%", (int)(progress * 100.0));
    fflush(stdout);
}
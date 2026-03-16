#include <stdlib.h>
#include <string.h>
#include "../include/chunk.h"
#include "../include/huffman.h"
#include "../include/file_io.h"

/*
 * 内部辅助：位流写入到内存缓冲区
 */
typedef struct
{
    unsigned char *buffer;
    size_t capacity;
    size_t pos;
    unsigned char currentByte;
    int bitCount;
} MemoryBitWriter;

static void memWriteBit(MemoryBitWriter *writer, int bit) {
    if (bit)
        writer->currentByte |= (1 << (7 - writer->bitCount));
    writer->bitCount++;
    if (writer->bitCount == 8) {
        if (writer->pos < writer->capacity)
        {
            writer->buffer[writer->pos++] = writer->currentByte;
        }
        writer->currentByte = 0;
        writer->bitCount = 0;
    }
}

static void memFlushBits(MemoryBitWriter *writer)
{
    if (writer->bitCount > 0)
    {
        if (writer->pos < writer->capacity)
        {
            writer->buffer[writer->pos++] = writer->currentByte;
        }
        writer->bitCount = 0;
    }
}

/*
 * 内部辅助：从内存缓冲区读取位
 */
typedef struct
{
    const unsigned char *buffer;
    size_t size;
    size_t pos;
    unsigned char currentByte;
    int bitCount;
} MemoryBitReader;

static int memReadBit(MemoryBitReader *reader)
{
    if (reader->bitCount == 0)
    {
        if (reader->pos >= reader->size)
            return -1;
        reader->currentByte = reader->buffer[reader->pos++];
        reader->bitCount = 8;
    }
    int bit = (reader->currentByte >> (reader->bitCount - 1)) & 1;
    reader->bitCount--;
    return bit;
}

int compressChunk(const unsigned char *inputBuffer, size_t inputSize, unsigned char *outputBuffer, size_t *outputSize)
{
    if (inputSize == 0)
    {
        *outputSize = 0;
        return 1;
    }

    // 1. 统计频率
    unsigned long freq[256] = {0};
    for (size_t i = 0; i < inputSize; ++i)
    {
        freq[inputBuffer[i]]++;
    }

    // 2. 构建哈夫曼树
    unsigned char data[256];
    unsigned long validFreq[256];
    int size = 0;
    for (int i = 0; i < 256; ++i)
    {
        if (freq[i] > 0)
        {
            data[size] = (unsigned char)i;
            validFreq[size] = freq[i];
            size++;
        }
    }

    // 特殊情况处理
    if (size == 0)
    { // 空数据或异常
        *outputSize = 0;
        return 0;
    }
    if (size == 1)
    {
        data[size] = (data[0] == 0) ? 1 : 0;
        validFreq[size] = 0;
        size++;
    }
    struct HuffmanNode *root = buildHuffmanTree(data, validFreq, size);

    // 3. 生成编码
    char *codes[256] = {0};
    int arr[256], top = 0;
    storeCodes(root, arr, top, codes);

    // 4. 写入头部
    // 头部结构: [CompressedSize(4)][OriginalSize(4)][FreqTable(1024)]
    // CompressedSize 指的是随后的哈夫曼编码数据流大小
    size_t headerSize = sizeof(unsigned long) * 2 + sizeof(unsigned long) * 256;
    unsigned char *ptr = outputBuffer;

    // 预留 CompressedSize 的位置
    unsigned long *pCompressedSize = (unsigned long *)ptr;
    ptr += sizeof(unsigned long);

    // 写入 OriginalSize
    *(unsigned long *)ptr = (unsigned long)inputSize;
    ptr += sizeof(unsigned long);

    // 写入 FreqTable
    memcpy(ptr, freq, sizeof(freq));
    ptr += sizeof(freq);

    // 5. 写入压缩数据
    // 注意：MemoryBitWriter 会写入到 ptr 开始的位置
    // 我们必须确保 writer.buffer 足够大。
    // 在 compressChunk 入口我们并没有检查 outputSize 是否足够容纳 header。
    // 调用者通常分配 CHUNK_SIZE * 1.1 + HeaderSize。
    
    // 关键修正：MemoryBitWriter 的 capacity 应该是剩余空间
    size_t remainingCap = *outputSize - headerSize;
    MemoryBitWriter writer = {ptr, remainingCap, 0, 0, 0};
    
    for (size_t i = 0; i < inputSize; ++i) {
        char *code = codes[inputBuffer[i]];
        if (code)
        {
            for (int j = 0; code[j] != '\0'; ++j)
            {
                memWriteBit(&writer, code[j] - '0');
            }
        }
    }
    memFlushBits(&writer);

    // 回填压缩大小
    *pCompressedSize = (unsigned long)writer.pos;

    // 设置总输出大小
    *outputSize = headerSize + writer.pos;

    // 清理
    freeHuffmanTree(root);
    for (int i = 0; i < 256; ++i)
    {
        if (codes[i])
            free(codes[i]);
    }

    return 1;
}

int decompressChunk(const unsigned char *inputBuffer, size_t inputSize, unsigned char *outputBuffer, size_t *outputSize)
{
    size_t headerSize = sizeof(unsigned long) * 2 + sizeof(unsigned long) * 256;
    if (inputSize < headerSize)
        return 0;

    const unsigned char *ptr = inputBuffer;

    // 读取头部
    unsigned long compressedSize = *(unsigned long *)ptr;
    ptr += sizeof(unsigned long);
    unsigned long originalSize = *(unsigned long *)ptr;
    ptr += sizeof(unsigned long);

    if (inputSize < headerSize + compressedSize)
        return 0; // 数据不完整

    unsigned long freq[256];
    memcpy(freq, ptr, sizeof(freq));
    ptr += sizeof(freq);

    // 重建哈夫曼树
    unsigned char data[256];
    unsigned long validFreq[256];
    int size = 0;
    for (int i = 0; i < 256; ++i)
    {
        if (freq[i] > 0)
        {
            data[size] = (unsigned char)i;
            validFreq[size] = freq[i];
            size++;
        }
    }

    if (size == 0 && originalSize > 0)
        return 0; // 频率表为空但原始大小不为0，错误
    if (size == 0 && originalSize == 0)
    {
        *outputSize = 0;
        return 1;
    }

    if (size == 1)
    {
        data[size] = (data[0] == 0) ? 1 : 0;
        validFreq[size] = 0;
        size++;
    }
    struct HuffmanNode *root = buildHuffmanTree(data, validFreq, size);

    // 解压
    MemoryBitReader reader = {ptr, compressedSize, 0, 0, 0};
    struct HuffmanNode *current = root;
    size_t written = 0;

    // 如果只需要解压部分数据，或者 outputBuffer 较小
    size_t maxOutput = *outputSize;
    if (maxOutput < originalSize)
        return 0; // 缓冲区不足

    while (written < originalSize)
    {
        int bit = memReadBit(&reader);
        if (bit == -1)
            break;

        if (bit == 0)
            current = current->left;
        else
            current = current->right;

        if (isLeaf(current))
        {
            outputBuffer[written++] = current->data;
            current = root;
        }
    }

    *outputSize = written;
    freeHuffmanTree(root);

    return (written == originalSize);
}
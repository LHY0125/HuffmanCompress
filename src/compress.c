#include "../include/huffman.h"
#include "../include/file_io.h"
#include "../include/chunk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <windows.h>

// 线程池任务结构
typedef struct
{
    unsigned char *inputBuffer;
    size_t inputSize;
    unsigned char *outputBuffer;
    size_t outputSize; // 输出
    int chunkIndex;
    int isFinished;
} CompressionTask;

/*
 * 线程池回调
 */
DWORD WINAPI compressionWorker(LPVOID lpParam)
{
    CompressionTask *task = (CompressionTask *)lpParam;
    compressChunk(task->inputBuffer, task->inputSize, task->outputBuffer, &task->outputSize);
    task->isFinished = 1;
    return 0;
}

/*
 * 压缩文件
 * progressCallback: 进度回调函数，参数为当前进度(0.0-1.0)和状态描述
 */
void compressFile(const char *inputFile, const char *outputFile, void (*progressCallback)(float, const char *), const char *password)
{
    if (progressCallback)
        progressCallback(0.0, "Debug: compressFile 函数已进入");

    clock_t start = clock();
    FILE *in = fopen(inputFile, "rb");
    if (!in)
    {
        if (progressCallback) {
            char errMsg[512];
            snprintf(errMsg, sizeof(errMsg), "错误：无法打开输入文件 %s", inputFile);
            progressCallback(1.0, errMsg);
        } else {
            perror("无法打开输入文件");
        }
        return;
    }

    FILE *out = fopen(outputFile, "wb");
    if (!out)
    {
        if (progressCallback) {
            char errMsg[512];
            snprintf(errMsg, sizeof(errMsg), "错误：无法创建输出文件 %s", outputFile);
            progressCallback(1.0, errMsg);
        } else {
            perror("无法创建输出文件");
        }
        fclose(in);
        return;
    }

    // 设置加密
    if (password && strlen(password) > 0)
    {
        setEncryptionKey((const unsigned char *)password, strlen(password));
    }
    else
    {
        setEncryptionKey(NULL, 0);
    }

    // 写入文件头 (魔数)
    fwrite("HUFF", 1, 4, out);
    // 如果有加密，可以在这里写入标志，或者我们隐式约定

    if (progressCallback)
        progressCallback(0.0, "开始多线程压缩...");

    // 获取文件大小
    fseek(in, 0, SEEK_END);
    unsigned long long totalBytes = (unsigned long long)_ftelli64(in);
    rewind(in);

    if (totalBytes == 0)
    {
        if (progressCallback)
            progressCallback(1.0, "输入文件为空，无需压缩。");
        fclose(in);
        fclose(out);
        return;
    }

    // 并行配置
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    int numThreads = sysInfo.dwNumberOfProcessors; // 使用 CPU 核心数
    if (numThreads < 1)
        numThreads = 1;
    if (numThreads > 16)
        numThreads = 16; // 限制最大线程数

    CompressionTask *tasks = (CompressionTask *)calloc(numThreads, sizeof(CompressionTask));
    HANDLE *threads = (HANDLE *)calloc(numThreads, sizeof(HANDLE));

    // 缓冲区管理
    // 每个任务需要一个输入缓冲区和一个输出缓冲区
    // 输出缓冲区需要比输入大，以防压缩后变大 + 头部开销
    size_t maxOutputSize = CHUNK_SIZE + 2048; // CHUNK_SIZE + header + margin

    for (int i = 0; i < numThreads; ++i)
    {
        tasks[i].inputBuffer = (unsigned char *)malloc(CHUNK_SIZE);
        tasks[i].outputBuffer = (unsigned char *)malloc(maxOutputSize);
    }

    unsigned long long processedBytes = 0;
    int chunkIndex = 0;
    int activeThreads = 0;

    // 写入压缩后的块数占位符 (4 bytes)
    // 实际上流式压缩很难预知块数，除非我们先读一遍。
    // 为了支持流式，我们可以不写块数，而是靠文件结束或者特殊的结束块。
    // 这里简单起见，我们假设一直读到 EOF。
    // 但是解压时如何知道何时结束？
    // 方案：每个块都有 ChunkHeader，里面有 CompressedSize。
    // 读取时先读 ChunkHeader，根据 CompressedSize 跳到下一个块。
    // 文件末尾即结束。

    while (processedBytes < totalBytes)
    {
        // 启动线程处理块
        for (int i = 0; i < numThreads; ++i)
        {
            if (threads[i] == NULL && processedBytes < totalBytes)
            {
                // 读取数据块
                size_t bytesRead = fread(tasks[i].inputBuffer, 1, CHUNK_SIZE, in);
                if (bytesRead > 0)
                {
                    tasks[i].inputSize = bytesRead;
                    tasks[i].chunkIndex = chunkIndex++;
                    tasks[i].isFinished = 0;

                    // 加密原始数据 (简单 XOR)
                    // 注意：这里是对原始数据块加密，然后压缩。
                    // 之前的逻辑是压缩后加密。
                    // 为了保持一致性，我们应该在写入文件时加密。
                    // 但 chunk.c 里的 compressChunk 是纯内存操作。
                    // 所以我们需要在写入 outputBuffer 到文件时加密。

                    threads[i] = CreateThread(NULL, 0, compressionWorker, &tasks[i], 0, NULL);
                    processedBytes += bytesRead;
                    activeThreads++;
                }
            }
        }

        // 等待并收集结果
        // 这里为了简单，我们顺序等待第一个线程，保证写入顺序
        // 实际上可以用 WaitForMultipleObjects，但这要求我们维护一个有序队列
        // 简单策略：按顺序回收。这会退化流水线，但实现简单。
        // 优化策略：只要有线程完成，就检查是否是下一个要写入的块。
        // 鉴于我们这里线程 i 复用，且按顺序启动，我们只需要按顺序等待 i=0, i=1...
        // 不对，这样下一轮循环才能复用 i。

        // 让我们采用简单的“批次处理”：
        // 一次启动 N 个线程，等待所有 N 个线程完成，按顺序写入，然后下一批。
        // 这不是最高效的流水线，但比单线程快得多，且容易实现。

        WaitForMultipleObjects(activeThreads, threads, TRUE, INFINITE);

        // 写入结果
        for (int i = 0; i < activeThreads; ++i)
        {
            // Debug: 打印每个块的压缩情况
            if (progressCallback)
            {
                char debugMsg[256];
                // 读取 ChunkHeader 里的 compressedSize
                unsigned long cSize = *(unsigned long *)tasks[i].outputBuffer;
                unsigned long oSize = *(unsigned long *)(tasks[i].outputBuffer + 4);
                sprintf(debugMsg, "Debug: 写入块 Chunk[%d] 原大小=%lu 压缩后=%lu", tasks[i].chunkIndex, oSize, cSize);
                progressCallback((float)processedBytes / totalBytes, debugMsg);
            }

            // 加密输出数据 (Chunk 整体加密)
            // 注意：这包括了 ChunkHeader。解压时需要先解密 Header 才能知道大小。
            // 这与之前的 setEncryptionKey 逻辑（流式 XOR）一致。
            // 我们手动调用 xorBuffer? 不行，setEncryptionKey 是 file_io.c 的内部状态。
            // 我们应该调用带加密的 fwrite？
            // file_io.c 并没有暴露加密写入接口，只暴露了 initBitWriter。
            // 让我们 hack 一下：file_io.c 的 setEncryptionKey 会设置全局 key。
            // 我们在这里手动 XOR outputBuffer 即可，只要保证解压时也用同样的 key 流。
            // 但是 setEncryptionKey 是全局的，这里多线程乱序... 不行。
            // 加密必须在单线程写入时进行。

            // 既然现在是单线程写入（主线程），我们可以维护一个加密流状态。
            // 我们在 file_io.c 里暴露一个 encryptAndWrite 函数？
            // 或者直接用之前的 initBitWriter/writeBit? 不合适，这里已经是字节流。

            // 解决方案：在 file_io.c 增加 writeEncryptedBytes(buffer, size)
            // 这里我们暂时假设没有加密，或者只在 compressFile 入口设置一次 key，
            // 然后在这里手动 XOR。
            // 为了简单，我们暂时禁用多线程模式下的加密，或者要求 file_io.c 暴露 XOR 接口。

            // 鉴于之前的修改，file_io.c 的加密是耦合在 BitWriter 里的。
            // 我们需要一个新的 file_io 接口。

            // 临时方案：如果设置了密码，我们手动 XOR 缓冲区，然后 fwrite。
            // 需要复制一份 file_io.c 里的 xorBuffer 逻辑。
            // 实际上，只要我们在主线程按顺序调用一个维持状态的 XOR 函数即可。

            // 写入文件
            // 如果有密码，先加密
            if (password && strlen(password) > 0)
            {
                // 简单的流式 XOR
                static unsigned char *key = NULL;
                static int keyLen = 0;
                static int keyPos = 0;
                if (!key)
                {
                    keyLen = strlen(password);
                    key = (unsigned char *)malloc(keyLen);
                    memcpy(key, password, keyLen);
                    keyPos = 0;
                }

                for (size_t k = 0; k < tasks[i].outputSize; ++k)
                {
                    tasks[i].outputBuffer[k] ^= key[keyPos % keyLen];
                    keyPos++;
                }
            }

            fwrite(tasks[i].outputBuffer, 1, tasks[i].outputSize, out);

            CloseHandle(threads[i]);
            threads[i] = NULL;
        }

        // 更新进度
        if (progressCallback)
        {
            char msg[256];
            sprintf(msg, "正在压缩... %.1f%%", (float)processedBytes / totalBytes * 100.0);
            progressCallback((float)processedBytes / totalBytes, msg);
        }

        // 重置 activeThreads 准备下一批
        // 注意：这里如果最后一次循环不满 numThreads，需要处理
        // 上面的逻辑其实是：只要 processedBytes < totalBytes，就尝试填满线程槽
        // 但等待逻辑是等待所有 activeThreads。
        // 如果文件很大，我们会反复执行这个循环。
        // 问题是：threads[i] 被 CloseHandle 后置 NULL，下一轮循环会重新 CreateThread。
        // 这样是正确的。
        activeThreads = 0;
    }

    // 清理
    for (int i = 0; i < numThreads; ++i)
    {
        free(tasks[i].inputBuffer);
        free(tasks[i].outputBuffer);
    }
    free(tasks);
    free(threads);

    fclose(in);
    fclose(out);

    clock_t end = clock();
    double time_spent = (double)(end - start) / CLOCKS_PER_SEC;

    if (progressCallback)
    {
        char msg[256];
        // 获取输出大小
        FILE *f = fopen(outputFile, "rb");
        fseek(f, 0, SEEK_END);
        unsigned long long outSize = (unsigned long long)_ftelli64(f);
        fclose(f);

        sprintf(msg, "压缩完成！\n原始: %llu B -> 压缩: %llu B\n耗时: %.2f 秒",
                totalBytes, outSize, time_spent);
        progressCallback(1.0, msg);
    }
}
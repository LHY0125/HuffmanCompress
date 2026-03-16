#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <direct.h>
#include "../include/archive.h"

/*
 * 简单的归档格式设计：
 * 1. 文件头：文件数量 (4 bytes)
 * 2. 对于每个文件：
 *    - 文件名长度 (2 bytes)
 *    - 文件名 (UTF-8 string)
 *    - 文件大小 (8 bytes)
 *    - 文件内容 (binary)
 */

/*
 * 辅助函数：获取文件大小
 */
unsigned long long getFileSize(const char *filename)
{
    HANDLE hFile = CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return 0;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(hFile, &size))
    {
        CloseHandle(hFile);
        return 0;
    }

    CloseHandle(hFile);
    return (unsigned long long)size.QuadPart;
}

/*
 * 辅助函数：递归列出所有文件
 */
typedef struct
{
    char path[1024];     // 相对路径
    char fullPath[1024]; // 绝对路径
} FileInfo;

void listFiles(const char *basePath, const char *relPath, FileInfo **files, int *count, int *capacity)
{
    char searchPath[1024];
    sprintf(searchPath, "%s\\%s*", basePath, relPath);

    WIN32_FIND_DATAA findData;
    HANDLE hFind = FindFirstFileA(searchPath, &findData);

    if (hFind == INVALID_HANDLE_VALUE)
        return;

    do
    {
        if (strcmp(findData.cFileName, ".") == 0 || strcmp(findData.cFileName, "..") == 0)
            continue;

        char newRelPath[1024];
        if (strlen(relPath) > 0)
            sprintf(newRelPath, "%s\\%s", relPath, findData.cFileName);
        else
            strcpy(newRelPath, findData.cFileName);

        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            listFiles(basePath, newRelPath, files, count, capacity);
        }
        else
        {
            if (*count >= *capacity)
            {
                *capacity *= 2;
                *files = (FileInfo *)realloc(*files, sizeof(FileInfo) * (*capacity));
            }

            strcpy((*files)[*count].path, newRelPath);
            sprintf((*files)[*count].fullPath, "%s\\%s", basePath, newRelPath);
            (*count)++;
        }
    } while (FindNextFileA(hFind, &findData));

    FindClose(hFind);
}

int archiveFiles(const char *inputPath, const char *outputArchive, void (*progressCallback)(float, const char *))
{
    // 检查是文件还是文件夹
    DWORD attr = GetFileAttributesA(inputPath);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return 0;

    int isDir = (attr & FILE_ATTRIBUTE_DIRECTORY);

    // 收集文件列表
    int capacity = 10;
    int count = 0;
    FileInfo *files = (FileInfo *)malloc(sizeof(FileInfo) * capacity);

    if (isDir)
    {
        if (progressCallback)
            progressCallback(0.0, "正在扫描文件夹...");
        listFiles(inputPath, "", &files, &count, &capacity);
    }
    else
    {
        if (progressCallback)
            progressCallback(0.0, "正在准备单个文件...");
        // 单个文件，相对路径就是文件名本身
        const char *filename = strrchr(inputPath, '\\');
        if (!filename)
            filename = strrchr(inputPath, '/');
        if (!filename)
            filename = inputPath;
        else
            filename++; // 跳过分隔符

        strcpy(files[0].path, filename);
        strcpy(files[0].fullPath, inputPath);
        count = 1;
    }

    if (count == 0)
    {
        free(files);
        return 0;
    }

    FILE *out = fopen(outputArchive, "wb");
    if (!out)
    {
        free(files);
        return 0;
    }

    // 写入魔数 "ARCH"
    fwrite("ARCH", 1, 4, out);

    // 写入文件数量
    fwrite(&count, sizeof(int), 1, out);

    // 写入每个文件
    unsigned char buffer[4096];
    for (int i = 0; i < count; ++i)
    {
        if (progressCallback)
        {
            char msg[256];
            sprintf(msg, "正在归档: %s", files[i].path);
            progressCallback((float)i / count, msg);
        }

        // 1. 文件名长度
        unsigned short nameLen = (unsigned short)strlen(files[i].path);
        fwrite(&nameLen, sizeof(unsigned short), 1, out);

        // 2. 文件名
        fwrite(files[i].path, 1, nameLen, out);

        // 3. 文件大小
        unsigned long long size = getFileSize(files[i].fullPath);
        fwrite(&size, sizeof(unsigned long long), 1, out);

        // 4. 文件内容
        FILE *in = fopen(files[i].fullPath, "rb");
        if (in)
        {
            size_t bytesRead;
            while ((bytesRead = fread(buffer, 1, 4096, in)) > 0)
            {
                fwrite(buffer, 1, bytesRead, out);
            }
            fclose(in);
        }
    }

    fclose(out);
    free(files);
    return 1;
}

/*
 * 辅助函数：创建多级目录
 */
void mkdir_p(const char *dir)
{
    char tmp[1024];
    char *p = NULL;
    size_t len;

    snprintf(tmp, sizeof(tmp), "%s", dir);
    len = strlen(tmp);
    if (tmp[len - 1] == '/')
        tmp[len - 1] = 0;
    for (p = tmp + 1; *p; p++)
        if (*p == '/' || *p == '\\')
        {
            char save = *p; // 保存字符
            *p = 0;
            _mkdir(tmp);
            *p = save; // 恢复字符
        }
    _mkdir(tmp);
}

int extractArchive(const char *inputArchive, const char *outputDir, void (*progressCallback)(float, const char *))
{
    FILE *in = fopen(inputArchive, "rb");
    if (!in)
        return 0;

    // 检查魔数
    char magic[5] = {0};
    fread(magic, 1, 4, in);
    if (strcmp(magic, "ARCH") != 0)
    {
        // 不是归档文件，可能是单个压缩文件，或者非 TAR 格式
        fclose(in);
        return 0;
    }

    int count;
    fread(&count, sizeof(int), 1, in);

    // 创建输出目录
    _mkdir(outputDir);

    unsigned char buffer[4096];
    for (int i = 0; i < count; ++i)
    {
        // 1. 文件名长度
        unsigned short nameLen;
        fread(&nameLen, sizeof(unsigned short), 1, in);

        // 2. 文件名
        char relPath[1024] = {0};
        fread(relPath, 1, nameLen, in);

        if (progressCallback)
        {
            char msg[256];
            sprintf(msg, "正在释放: %s", relPath);
            progressCallback((float)i / count, msg);
        }

        // 3. 文件大小
        unsigned long long size;
        fread(&size, sizeof(unsigned long long), 1, in);

        // 构建完整输出路径
        char fullOutPath[1024];
        sprintf(fullOutPath, "%s\\%s", outputDir, relPath);

        // 创建父目录
        char *lastSlash = strrchr(fullOutPath, '\\');
        if (lastSlash)
        {
            *lastSlash = '\0';
            mkdir_p(fullOutPath);
            *lastSlash = '\\';
        }

        // 4. 文件内容
        FILE *out = fopen(fullOutPath, "wb");
        if (out)
        {
            unsigned long long remaining = size;
            while (remaining > 0)
            {
                size_t toRead = (remaining > 4096) ? 4096 : (size_t)remaining;
                size_t bytesRead = fread(buffer, 1, toRead, in);
                if (bytesRead == 0)
                    break; // Error
                fwrite(buffer, 1, bytesRead, out);
                remaining -= bytesRead;
            }
            fclose(out);
        }
        else
        {
            // 跳过该文件内容
            // fseek(in, (long)size, SEEK_CUR); // 注意：如果 size 很大，fseek 可能会有问题，但在 Windows 上 long 是 32 位...
            // 应该用 _fseeki64
            _fseeki64(in, size, SEEK_CUR);
        }
    }

    fclose(in);
    return 1;
}
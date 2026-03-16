#ifndef HUFFMAN_H
#define HUFFMAN_H

#include <stdio.h>
#include <stdlib.h>

// 哈夫曼树节点结构体
struct HuffmanNode {
    unsigned char data;             // 字符数据
    unsigned long frequency;        // 频率
    struct HuffmanNode *left, *right; // 左右子节点指针
};

// 最小堆结构体，用于优先队列
struct MinHeap {
    unsigned size;                  // 当前堆中元素的数量
    unsigned capacity;              // 堆的容量
    struct HuffmanNode **array;     // 存储节点指针的数组
};

// 函数声明

// 最小堆相关函数
struct MinHeap* createMinHeap(unsigned capacity);
void swapMinHeapNode(struct HuffmanNode** a, struct HuffmanNode** b);
void minHeapify(struct MinHeap* minHeap, int idx);
int isSizeOne(struct MinHeap* minHeap);
struct HuffmanNode* extractMin(struct MinHeap* minHeap);
void insertMinHeap(struct MinHeap* minHeap, struct HuffmanNode* minHeapNode);
void buildMinHeap(struct MinHeap* minHeap);
struct HuffmanNode* newNode(unsigned char data, unsigned frequency);
int isLeaf(struct HuffmanNode* root);

// 哈夫曼树构建函数
struct HuffmanNode* buildHuffmanTree(unsigned char data[], unsigned long freq[], int size);

// 编码生成与辅助函数
void printCodes(struct HuffmanNode* root, int arr[], int top);
void storeCodes(struct HuffmanNode* root, int arr[], int top, char **codes);
void freeHuffmanTree(struct HuffmanNode* root);

#endif // HUFFMAN_H

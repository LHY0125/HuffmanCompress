#include "../include/huffman.h"
#include <stdio.h>
#include <stdlib.h>

/*
 * 创建一个新的哈夫曼树节点
 */
struct HuffmanNode *newNode(unsigned char data, unsigned frequency)
{
    struct HuffmanNode *temp = (struct HuffmanNode *)malloc(sizeof(struct HuffmanNode));
    if (temp == NULL)
    {
        perror("内存分配失败 (newNode)");
        exit(EXIT_FAILURE);
    }
    temp->left = temp->right = NULL;
    temp->data = data;
    temp->frequency = frequency;
    return temp;
}

/*
 * 创建一个指定容量的最小堆
 */
struct MinHeap *createMinHeap(unsigned capacity)
{
    struct MinHeap *minHeap = (struct MinHeap *)malloc(sizeof(struct MinHeap));
    if (minHeap == NULL)
    {
        perror("内存分配失败 (createMinHeap)");
        exit(EXIT_FAILURE);
    }
    minHeap->size = 0;
    minHeap->capacity = capacity;
    minHeap->array = (struct HuffmanNode **)malloc(minHeap->capacity * sizeof(struct HuffmanNode *));
    if (minHeap->array == NULL)
    {
        perror("内存分配失败 (createMinHeap array)");
        free(minHeap);
        exit(EXIT_FAILURE);
    }
    return minHeap;
}

/*
 * 交换两个最小堆节点
 */
void swapMinHeapNode(struct HuffmanNode **a, struct HuffmanNode **b)
{
    struct HuffmanNode *t = *a;
    *a = *b;
    *b = t;
}

/*
 * 最小堆化函数
 */
void minHeapify(struct MinHeap *minHeap, int idx)
{
    int smallest = idx;
    int left = 2 * idx + 1;
    int right = 2 * idx + 2;

    if (left < minHeap->size && minHeap->array[left]->frequency < minHeap->array[smallest]->frequency)
        smallest = left;

    if (right < minHeap->size && minHeap->array[right]->frequency < minHeap->array[smallest]->frequency)
        smallest = right;

    if (smallest != idx)
    {
        swapMinHeapNode(&minHeap->array[smallest], &minHeap->array[idx]);
        minHeapify(minHeap, smallest);
    }
}

/*
 * 检查堆大小是否为1
 */
int isSizeOne(struct MinHeap *minHeap)
{
    return (minHeap->size == 1);
}

/*
 * 提取最小值的节点
 */
struct HuffmanNode *extractMin(struct MinHeap *minHeap)
{
    struct HuffmanNode *temp = minHeap->array[0];
    minHeap->array[0] = minHeap->array[minHeap->size - 1];
    --minHeap->size;
    minHeapify(minHeap, 0);
    return temp;
}

/*
 * 插入新节点到最小堆
 */
void insertMinHeap(struct MinHeap *minHeap, struct HuffmanNode *minHeapNode)
{
    ++minHeap->size;
    int i = minHeap->size - 1;

    while (i && minHeapNode->frequency < minHeap->array[(i - 1) / 2]->frequency)
    {
        minHeap->array[i] = minHeap->array[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    minHeap->array[i] = minHeapNode;
}

/*
 * 构建最小堆
 */
void buildMinHeap(struct MinHeap *minHeap)
{
    int n = minHeap->size - 1;
    int i;
    for (i = (n - 1) / 2; i >= 0; --i)
        minHeapify(minHeap, i);
}

/*
 * 检查节点是否为叶子节点
 */
int isLeaf(struct HuffmanNode *root)
{
    return !(root->left) && !(root->right);
}

/*
 * 构建哈夫曼树
 */
struct HuffmanNode *buildHuffmanTree(unsigned char data[], unsigned long freq[], int size)
{
    struct HuffmanNode *left, *right, *top;

    // 创建最小堆并插入所有字符
    struct MinHeap *minHeap = createMinHeap(size);
    for (int i = 0; i < size; ++i)
        minHeap->array[i] = newNode(data[i], freq[i]);

    minHeap->size = size;
    buildMinHeap(minHeap);

    // 迭代直到堆大小为1
    while (!isSizeOne(minHeap))
    {
        // 提取两个最小频率的节点
        left = extractMin(minHeap);
        right = extractMin(minHeap);

        // 创建一个新的内部节点，其频率等于两个最小节点频率之和
        // 这里的 '$' 是一个特殊的字符，用于内部节点，不代表实际字符
        top = newNode('$', left->frequency + right->frequency);
        top->left = left;
        top->right = right;

        insertMinHeap(minHeap, top);
    }

    // 剩下的节点即为哈夫曼树的根节点
    return extractMin(minHeap);
}

/*
 * 打印编码（用于调试）
 */
void printCodes(struct HuffmanNode *root, int arr[], int top)
{
    if (root->left)
    {
        arr[top] = 0;
        printCodes(root->left, arr, top + 1);
    }
    if (root->right)
    {
        arr[top] = 1;
        printCodes(root->right, arr, top + 1);
    }
    if (isLeaf(root))
    {
        printf("%c: ", root->data);
        for (int i = 0; i < top; ++i)
            printf("%d", arr[i]);
        printf("\n");
    }
}

/*
 * 存储编码到查找表
 */
void storeCodes(struct HuffmanNode *root, int arr[], int top, char **codes)
{
    if (root->left)
    {
        arr[top] = 0;
        storeCodes(root->left, arr, top + 1, codes);
    }
    if (root->right)
    {
        arr[top] = 1;
        storeCodes(root->right, arr, top + 1, codes);
    }
    if (isLeaf(root))
    {
        codes[root->data] = (char *)malloc((top + 1) * sizeof(char));
        if (codes[root->data] == NULL)
        {
            perror("内存分配失败 (storeCodes)");
            exit(EXIT_FAILURE);
        }
        for (int i = 0; i < top; ++i)
            codes[root->data][i] = arr[i] + '0'; // 存储为字符 '0' 或 '1'
        codes[root->data][top] = '\0';
    }
}

/*
 * 释放哈夫曼树内存
 */
void freeHuffmanTree(struct HuffmanNode *root)
{
    if (root == NULL)
        return;
    freeHuffmanTree(root->left);
    freeHuffmanTree(root->right);
    free(root);
}
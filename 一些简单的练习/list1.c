#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

typedef struct node
{
    int data;
    struct node *pNext;
} node; // 节点结构

// 创建一个链表
node *createList()
{
    return NULL;
}

// 创建一个新节点
node *createNode(int val)
{
    node *newNode = (node *)malloc(sizeof(node));
    if (newNode == NULL)
    {
        perror("malloc Failed");
        return NULL;
    }
    newNode->data = val;
    newNode->pNext = NULL;
    return newNode;
}

// 头部插入元素
node *insertHead(node *headNode, int val)
{
    node *newNode = createNode(val); // 新插入的节点
    newNode->pNext = headNode;       // 新节点的下一个当做头部
    return newNode;                  // 返回新头部
}

// 尾部插入元素
node *insertTail(node *headNode, int val)
{
    node *newNode = createNode(val);
    if (headNode == NULL)
        return newNode; // 头节点为空，则是空链表，即是头节点又是尾节点
    node *currNode = headNode;
    while (currNode->pNext != NULL)
        currNode = currNode->pNext; // 一直遍历到尾节点
    currNode->pNext = newNode;      // 新插入一个尾节点
    return headNode;
}

// 指定位置插入
node *insertPos(node *headNode, int pos, int val)
{
    if (pos < 0)
        return headNode;
    node *newNode = createNode(val);
    if (pos == 0)
        return insertHead(headNode, val);
    node *curr = headNode;
    int i = 0;
    while (curr != NULL && i < pos - 1)
    {
        curr = curr->pNext;
        i++;
    } // 遍历到当前位置
    if (curr == NULL) // 如果当前是尾部，则尾插
        return insertTail(headNode, val);
    else
    {
        newNode->pNext = curr->pNext;
        curr->pNext = newNode;
        return headNode;
    }
}

// 遍历链表
void traverseList(node *headNode)
{
    node *currNode = headNode;
    while (currNode != NULL) // 链表非空，链表的头部就是头节点指针
    {
        printf("[%d] -> ", currNode->data);
        currNode = currNode->pNext;
    }
    printf("NULL\n");
}

// 按值删除元素
node *deleteByValue(node *headNode, int val)
{
    if (headNode == NULL)
        return NULL;
    node *currNode = headNode;

    if (headNode->data == val)
    {
        node *tmpNode = headNode; // 如果不用tmp，那么原来的头节点内存无法被释放，造成内存泄露
        headNode = headNode->pNext;
        free(tmpNode);
        return headNode;
    }
    while (currNode->pNext != NULL && currNode->pNext->data != val)
        currNode = currNode->pNext; // 遍历直到要删除的节点的上一个节点

    if (currNode->pNext != NULL) // 要删除掉额节点不为空的话
    {
        node *tmpNode = currNode->pNext;
        currNode->pNext = tmpNode;
        free(tmpNode);
    }
    return headNode;
}
// 按位置删除元素
node *deleteByPosition(node *headNode, int pos)
{
    if (pos < 0)
        return NULL;
    if (pos == 0)
    {
        node *tmpNode = headNode;
        headNode = headNode->pNext;
        free(tmpNode);
        return headNode;
    }
    if (pos > 0)
    {
        node *currNode = headNode;
        int i = 0;
        while (currNode->pNext != NULL && i < pos - 1)
        {
            currNode = currNode->pNext;
            i++;
        } // 一直遍历到要删除的节点的上一个节点
        if (currNode->pNext != NULL)
        {
            node *tmpNode = currNode->pNext;
            currNode->pNext = tmpNode->pNext;
            free(tmpNode);
        }
        return headNode;
    }
}

// 释放整个链表
void freeList(node *headNode)
{
    node *currNode = headNode;
    while (currNode != NULL)
    {
        node *tmpNode = currNode;
        currNode = currNode->pNext;
        free(tmpNode);
    }
}

// 反转链表
node *reverseList(node *headNode)
{
    node *preV = NULL;
    node *currV = headNode;
    node *nextV = NULL;

    while (currV != NULL)
    {
        nextV = currV->pNext;
        currV->pNext = preV;
        preV = currV;
        currV = nextV;
    }
    return preV;
}
// 是否有环
bool hasCycle(node *headNode)
{
    if (headNode == NULL || headNode->pNext == NULL)
        return false;
    node *fastNode = headNode;
    node *slowNode = headNode;

    while (fastNode != NULL && fastNode->pNext != NULL)
    {
        slowNode = slowNode->pNext;
        fastNode = fastNode->pNext->pNext;
        if (slowNode == fastNode)
            return true;
    }
    return false;
}
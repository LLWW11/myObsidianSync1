#ifndef __LIST1_H
#define __LIST1_H
typedef struct node
{
    int data;
    struct node *pNext;
} node; // 节点结构

node *createList();
node *createNode(int val);
node *insertHead(node *headNode, int val);
node *insertTail(node *headNode, int val);
node *insertPos(node *headNode, int pos, int val);
void traverseList(node *headNode);
node *deleteByValue(node *headNode, int val);
node *deleteByPosition(node *headNode, int pos);
void freeList(node *headNode);
node *reverseList(node *headNode);
bool isRing(node *headNode);
#endif //__LIST1_H
       // 反转链表
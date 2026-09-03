# 单链表精简实现



## 代码

```c
/* ============================================================
 * 单链表（C 版）—— 精简实现
 *
 * 功能：头插 / 尾插 / 指定位置插入、按值删除 / 按位置删除、
 *       遍历、反转、环检测、整表释放
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

typedef struct Node
{
    int data;
    struct Node *next;
} Node;

/* 创建节点（失败直接退出） */
static Node *newNode(int val)
{
    Node *n = (Node *)malloc(sizeof(Node));
    if (n == NULL)
    {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    n->data = val;
    n->next = NULL;
    return n;
}

/* 头插：O(1)，返回新头 */
Node *pushFront(Node *head, int val)
{
    Node *n = newNode(val);
    n->next = head;
    return n;
}

/* 尾插：O(n) */
Node *pushBack(Node *head, int val)
{
    Node *n = newNode(val);
    if (head == NULL)
        return n;

    Node *cur = head;
    while (cur->next)
        cur = cur->next;
    cur->next = n;
    return head;
}

/* 指定位置插入：pos 从 0 开始，pos<=0 头插，超过长度则尾插 */
Node *insertAt(Node *head, int pos, int val)
{
    if (pos <= 0)
        return pushFront(head, val);

    Node *cur = head;
    for (int i = 0; cur != NULL && i < pos - 1; i++)
        cur = cur->next;

    if (cur == NULL) /* pos 超出链表长度 */
        return pushBack(head, val);

    Node *n = newNode(val);
    n->next = cur->next;
    cur->next = n;
    return head;
}

/* 按值删除第一个匹配节点：栈上哨兵节点，避免头节点特判 */
Node *removeByValue(Node *head, int val)
{
    Node dummy = {0, head};
    Node *cur = &dummy;
    while (cur->next && cur->next->data != val)
        cur = cur->next;

    if (cur->next)
    {
        Node *tmp = cur->next;
        cur->next = tmp->next;
        free(tmp);
    }
    return dummy.next;
}

/* 按位置删除：非法位置不做任何事 */
Node *removeAt(Node *head, int pos)
{
    if (pos < 0 || head == NULL)
        return head;

    Node dummy = {0, head};
    Node *cur = &dummy;
    for (int i = 0; cur->next != NULL && i < pos; i++)
        cur = cur->next;

    if (cur->next)
    {
        Node *tmp = cur->next;
        cur->next = tmp->next;
        free(tmp);
    }
    return dummy.next;
}

/* 遍历 */
void traverse(Node *head)
{
    for (Node *cur = head; cur; cur = cur->next)
        printf("[%d]->", cur->data);
    printf("NULL\n");
}

/* 反转：三指针迭代 */
Node *reverse(Node *head)
{
    Node *prev = NULL;
    Node *cur = head;
    while (cur)
    {
        Node *next = cur->next;
        cur->next = prev;
        prev = cur;
        cur = next;
    }
    return prev;
}

/* 环检测：快慢指针 */
bool hasCycle(Node *head)
{
    Node *slow = head, *fast = head;
    while (fast && fast->next)
    {
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast)
            return true;
    }
    return false;
}

/* 释放整个链表 */
void freeList(Node *head)
{
    while (head)
    {
        Node *tmp = head;
        head = head->next;
        free(tmp);
    }
}

int main(void)
{
    Node *list = NULL;
    list = pushBack(list, 1);       /* 1 */
    list = pushFront(list, 0);      /* 0->1 */
    list = insertAt(list, 2, 5);    /* 0->1->5 */
    list = insertAt(list, 0, 9);    /* 9->0->1->5 */
    list = insertAt(list, 99, 7);   /* pos 超长 -> 尾插: 9->0->1->5->7 */
    printf("insert: "); traverse(list);

    list = removeByValue(list, 9);  /* 0->1->5->7 */
    printf("rm 9:   "); traverse(list);
    list = removeAt(list, 2);       /* 0->1->7 */
    printf("rm[2]:  "); traverse(list);

    list = reverse(list);           /* 7->1->0 */
    printf("rev:    "); traverse(list);

    printf("hasCycle: %s\n", hasCycle(list) ? "yes" : "no");

    /* 构造环：1->2->3->2 */
    Node *ring = newNode(1);
    ring->next = newNode(2);
    ring->next->next = newNode(3);
    ring->next->next->next = ring->next;
    printf("ring hasCycle: %s\n", hasCycle(ring) ? "yes" : "no");
    /* 有环链表不能安全 freeList（会死循环），这里演示完直接退出 */

    freeList(list);
    return 0;
}
```

## 运行结果

```text
insert: [9]->[0]->[1]->[5]->[7]->NULL
rm 9:   [0]->[1]->[5]->[7]->NULL
rm[2]:  [0]->[1]->[7]->NULL
rev:    [7]->[1]->[0]->NULL
hasCycle: no
ring hasCycle: yes
```

## 设计要点

- 删除统一用**哨兵节点** `Node dummy`，免去头节点特判，也避免悬垂指针
- `insertAt` 越界自动转为尾插；`removeAt` 非法位置直接返回
- `hasCycle` 快慢指针；有环链表不能 `freeList`（会死循环）
- 每个函数返回新头节点，调用方 `list = xxx(list, ...)` 收返回值

---

## 相关笔记

- [[单链表Cpp]] — C++ 面向对象封装与 RAII 链表实现对比
- [[指针、数组、函数]] — 二级指针修改链表头与函数指针应用
- [[内存管理]] — `malloc`/`free` 节点内存生命周期与防内存泄漏
- [[STL容器对比]] — `std::list` 双向链表与单链表底层对比
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景

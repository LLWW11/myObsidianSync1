# 单链表精简实现（C++ 版）


## 代码

```cpp
/* ============================================================
 * 单链表（C++ 版）—— 精简实现
 *
 * 功能：头插 / 尾插 / 指定位置插入、按值删除 / 按位置删除、
 *       遍历、反转、环检测、拷贝构造、赋值、清空
 * ============================================================ */
#include <iostream>

struct Node
{
    int data;
    Node *next;
    Node(int v, Node *n = nullptr) : data(v), next(n) {}
};

/* 环检测（自由函数，裸指针即可用） */
static bool hasCycle(const Node *head)
{
    const Node *slow = head, *fast = head;
    while (fast && fast->next)
    {
        slow = slow->next;
        fast = fast->next->next;
        if (slow == fast)
            return true;
    }
    return false;
}

class LinkedList
{
public:
    LinkedList() : head(nullptr), size(0) {}
    ~LinkedList() { clear(); }

    /* 深拷贝 */
    LinkedList(const LinkedList &other) : head(nullptr), size(0)
    {
        if (other.head == nullptr)
            return;
        head = new Node(other.head->data);
        Node *dst = head;
        for (Node *src = other.head->next; src; src = src->next)
        {
            dst->next = new Node(src->data);
            dst = dst->next;
        }
        size = other.size;
    }

    /* copy-and-swap：tmp 析构时释放旧数据 */
    LinkedList &operator=(const LinkedList &other)
    {
        if (this != &other)
        {
            LinkedList tmp(other);
            swap(tmp);
        }
        return *this;
    }

    void pushFront(int val)
    {
        head = new Node(val, head);
        size++;
    }

    void pushBack(int val)
    {
        if (head == nullptr)
            head = new Node(val);
        else
        {
            Node *cur = head;
            while (cur->next)
                cur = cur->next;
            cur->next = new Node(val);
        }
        size++;
    }

    /* 指定位置插入：0 <= pos <= size */
    void insertAt(int val, int pos)
    {
        if (pos < 0 || pos > size)
            return;
        if (pos == 0)
        {
            pushFront(val);
            return;
        }
        Node *cur = head;
        for (int i = 0; i < pos - 1; i++)
            cur = cur->next;
        cur->next = new Node(val, cur->next);
        size++;
    }

    /* 按值删除第一个匹配节点：二级指针等效哨兵 */
    bool removeByValue(int val)
    {
        Node **pp = &head;
        while (*pp && (*pp)->data != val)
            pp = &(*pp)->next;
        if (*pp == nullptr)
            return false;
        Node *tmp = *pp;
        *pp = tmp->next;
        delete tmp;
        size--;
        return true;
    }

    /* 按位置删除：0 <= pos < size */
    bool removeAt(int pos)
    {
        if (pos < 0 || pos >= size)
            return false;
        Node **pp = &head;
        for (int i = 0; i < pos; i++)
            pp = &(*pp)->next;
        Node *tmp = *pp;
        *pp = tmp->next;
        delete tmp;
        size--;
        return true;
    }

    void traverse() const
    {
        if (head == nullptr)
        {
            std::cout << "NULL" << std::endl;
            return;
        }
        for (Node *cur = head; cur; cur = cur->next)
        {
            std::cout << "[" << cur->data << "]";
            if (cur->next)
                std::cout << "->";
        }
        std::cout << std::endl;
    }

    /* 反转：三指针迭代 */
    void reverse()
    {
        Node *prev = nullptr;
        Node *cur = head;
        while (cur)
        {
            Node *next = cur->next;
            cur->next = prev;
            prev = cur;
            cur = next;
        }
        head = prev;
    }

    bool hasCycle() const { return ::hasCycle(head); }

    int getSize() const { return size; }

    void clear()
    {
        while (head)
        {
            Node *tmp = head;
            head = head->next;
            delete tmp;
        }
        size = 0;
    }

private:
    void swap(LinkedList &other)
    {
        Node *h = head;   head = other.head;  other.head = h;
        int s = size;     size = other.size;  other.size = s;
    }

    Node *head;
    int size;
};

int main()
{
    LinkedList list;
    list.pushBack(1);
    list.pushBack(2);
    list.pushFront(0);          /* 0->1->2 */
    list.insertAt(99, 2);       /* 0->1->99->2 */
    std::cout << "insert: "; list.traverse();

    list.removeByValue(99);     /* 0->1->2 */
    std::cout << "rm 99:  "; list.traverse();

    list.removeAt(0);           /* 1->2 */
    std::cout << "rm[0]:  "; list.traverse();

    list.reverse();             /* 2->1 */
    std::cout << "rev:    "; list.traverse();

    /* 拷贝构造 / 赋值 */
    LinkedList copy(list);
    copy.pushBack(3);
    std::cout << "copy:   "; copy.traverse();
    std::cout << "origin: "; list.traverse();

    LinkedList assign;
    assign = copy;
    std::cout << "assign: "; assign.traverse();
    std::cout << "size = " << assign.getSize() << std::endl;

    /* 环检测：裸指针构造环 1->2->3->2 */
    Node *n1 = new Node(1);
    Node *n2 = new Node(2);
    Node *n3 = new Node(3);
    n1->next = n2;
    n2->next = n3;
    n3->next = n2;
    std::cout << "ring hasCycle: " << (hasCycle(n1) ? "yes" : "no") << std::endl;
    /* 有环链表不能安全 delete，这里直接退出 */

    return 0;
}
```

## 运行结果

```text
insert: [0]->[1]->[99]->[2]
rm 99:  [0]->[1]->[2]
rm[0]:  [1]->[2]
rev:    [2]->[1]
copy:   [2]->[1]->[3]
origin: [2]->[1]
assign: [2]->[1]->[3]
size = 3
ring hasCycle: yes
```

## 设计要点

- **深拷贝构造** + **copy-and-swap 赋值**：异常安全，旧数据由临时对象析构释放
- 删除用**二级指针** `Node **pp` 等效哨兵，免头节点特判
- `getSize() const` 直接返回成员 `size`，O(1)
- 环检测是自由函数（裸指针即可用），成员 `hasCycle()` 转调它
- 有环链表不能安全 delete，测试中直接退出

---

## 相关笔记

- [[单链表C]] — C 语言指针操作版本对比
- [[智能指针对比]] — 使用 `std::unique_ptr` 管理链表节点防止内存泄漏
- [[深浅拷贝]] — 链表拷贝构造函数中的深拷贝实现
- [[STL容器对比]] — `std::list` 与 `std::forward_list` 标准库实现对比
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景

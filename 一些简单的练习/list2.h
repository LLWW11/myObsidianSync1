#ifndef __LISint2_H
#define __LISint2_H

#include <iostream>
#include <iostream>
using namespace std;
struct Node
{
    int data;
    Node *next;
    Node(const int &value) : data(value), next(nullptr) {}
}; // 节点结构体
class LinkedList
{
private:
    Node *head; // 头指针
    int size;   // 链表长度

public:
    LinkedList();
    ~LinkedList();

    LinkedList(const LinkedList &list); // 拷贝构造和赋值运算符
    LinkedList &operator=(const LinkedList &list);

    int getSize();                            // 获取大小
    void pushFront(const int &value);         // 头插
    void pushBack(const int &value);          // 尾插
    void insertAt(const int &value, int pos); // 在指定位置插入（0 <= pos <= size）
    bool removeByValue(const int &value);     // 按值删除（删除第一个匹配的节点）
    bool removeAt(int pos);                   // 按位置删除
    void traverse() const;                    // 遍历打印（假设int支持<<运算符）
    void clear(void);                         // 清空链表
    void reverseList(void);                   // 反转链表
    bool hasCycle(void);                      // 是否有环
};
#endif
#include <iostream>
#include <iostream>
#include "list2.h"
using namespace std;

LinkedList::LinkedList()
{
    head = nullptr;
    size = 0;
}

LinkedList::~LinkedList()
{
    clear();
}

LinkedList::LinkedList(const LinkedList &list) : head(nullptr), size(0)
{
    if (list.head == nullptr)
        return;

    // 新链表的头节点
    head = new Node(list.head->data);
    size = list.size;

    Node *NewNode = head;            // 新链表的第i个节点
    Node *OldNode = list.head->next; // 原来链表的节点

    while (OldNode != nullptr)
    {
        NewNode->next = new Node(OldNode->data);
        NewNode = NewNode->next;
        OldNode = OldNode->next;
    }
}

LinkedList &LinkedList::operator=(const LinkedList &list)
{
    if (this != &list)
    {
        LinkedList tmp(list);
        std::swap(head, tmp.head);
        std::swap(size, tmp.size);
    }
}

int LinkedList::getSize()
{
    Node *currnode = this->head;
    int len = 0;
    while (currnode != nullptr)
    {
        len++;
        currnode = currnode->next;
    }
    return len;
}

void LinkedList::pushFront(const int &value)
{
    Node *tmpNode = new Node(value);
    tmpNode->next = this->head;
    this->head = tmpNode;
    this->size++;
}

void LinkedList::pushBack(const int &value)
{

    Node *tmpnode = new Node(value);
    if (this->getSize() == 0)
        head = tmpnode;
    else
    {
        Node *currNode = this->head;
        while (currNode->next != nullptr)
            currNode = currNode->next; // 遍历直到最后一个节点
        currNode->next = tmpnode;
    }
    this->size++;
}

void LinkedList::insertAt(const int &value, int pos)
{
    Node *tmpNode = new Node(value);
    if (pos < 0 || pos > this->getSize())
    {
        delete tmpNode;
        return;
    }
    else if (pos == 0)
    {
        tmpNode->next = this->head;
        this->head = tmpNode;
    }
    else
    {
        Node *currNode = this->head;
        int i = 0;
        while (currNode != nullptr && i < pos - 1) // （0 <= pos <= size）
        {
            currNode = currNode->next;
            i++;
        }
        tmpNode->next = currNode->next;
        currNode->next = tmpNode;
    }
    this->size++;
}

bool LinkedList::removeByValue(const int &value)
{
    if (this->head == nullptr)
        return false;
    Node *currNode = head;
    if (this->head->data == value)
    {
        this->head = head->next;
        delete currNode;
        this->size--;
        return true;
    }
    while (currNode->next != nullptr)
    {
        if (currNode->next->data != value)
            currNode = currNode->next;
        else
        {
            Node *tmpNode = currNode->next;
            currNode->next = tmpNode->next;
            delete tmpNode;
            this->size--;
            return true;
        }
    }
    return false;
}

bool LinkedList::removeAt(int pos)
{
    if (this->head == nullptr)
        return false;
    if (pos == 0)
    {
        Node *tmpNode = this->head;
        this->head = tmpNode->next;
        delete tmpNode;
        this->size--;
    }
    if (pos > this->getSize())
        return false; // 超出索引
    Node *currNode = this->head;
    for (int i = 0; i < pos - 1; i++)
        currNode = currNode->next;  // 一直遍历到前一个节点
    Node *tmpNode = currNode->next; // 暂存一下要删除的节点N_i
    currNode->next = tmpNode->next; // N_{i-1}  ->  N_{i+i}
    delete tmpNode;
    this->size--;
    return true;
}

void LinkedList::traverse() const
{
    if (this->head == nullptr)
        return;
    Node *currNode = this->head;
    while (currNode != nullptr)
    {
        if (currNode->next != nullptr)
            std::cout << "[" << currNode->data << "]" << "->";
        else
            std::cout << "[" << currNode->data << "]" << std::endl;
        currNode = currNode->next;
    }
}

void LinkedList::clear(void)
{
    if (this->size == 0)
        return;
    Node *currNode = this->head;

    while (currNode != nullptr)
    {
        Node *tmpNode = currNode;
        this->head = tmpNode->next;
        currNode = currNode->next;
        delete tmpNode;
        this->size--;
    }
}

void LinkedList::reverseList(void)
{
    if (this->head == nullptr || this->head->next == nullptr)
        return;
    Node *preV = nullptr;
    Node *currV = this->head;
    Node *nextV = nullptr;
    while (currV != nullptr)
    {
        nextV = currV->next;
        currV->next = preV;
        preV = currV;
        currV = nextV;
    }
    head = preV;
}

bool LinkedList::hasCycle(void)
{
    if (this->head == nullptr || this->head->next == nullptr)
        return false;
    Node *fastNode = this->head;
    Node *slowNode = this->head;
    while (fastNode != nullptr && fastNode->next != nullptr)
    {
        fastNode = fastNode->next->next;
        slowNode = slowNode->next;
        if (fastNode == slowNode)
            return true;
    }
    return false;
}
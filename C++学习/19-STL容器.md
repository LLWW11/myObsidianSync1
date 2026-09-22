
---

在 C++ 中，**STL（Standard Template Library，标准模板库）容器**是算法与工程中最核心的组成部分。容器本质上是管理一组元素生命周期与内存布局的**类模板**。

根据数据在内存中的组织方式以及访问特性的不同，STL 容器主要分为四大类：

```text
STL 容器体系
├── 1. 序列容器 (Sequence Containers)
│   ├── std::vector         (动态数组：连续内存，支持 O(1) 随机访问)
│   ├── std::deque          (双端队列：分段连续内存，两端 O(1) 增删)
│   ├── std::list           (双向循环链表：非连续内存，任意位置 O(1) 增删)
│   ├── std::forward_list   (单向链表：极低内存开销)
│   └── std::array          (固定大小数组：栈上分配，无扩容开销)
├── 2. 关联容器 (Associative Containers - 底层红黑树)
│   ├── std::set / std::multiset        (键集合：有序、唯一 / 可重复)
│   └── std::map / std::multimap        (键值对映射：有序、唯一 / 可重复)
├── 3. 无序关联容器 (Unordered Containers - 底层哈希表)
│   ├── std::unordered_set / std::unordered_multiset (无序键集合)
│   └── std::unordered_map / std::unordered_multimap (无序键值对映射)
└── 4. 容器适配器 (Container Adapters - 基于底层序列容器封装)
    ├── std::stack          (后进先出栈，默认基于 deque)
    ├── std::queue          (先进先出队列，默认基于 deque)
    └── std::priority_queue (优先队列/二叉堆，默认基于 vector)
```

---

## 一、序列容器（Sequence Containers）

序列容器中的元素按照线性的顺序存储，元素的相对位置与元素的值无关，完全由插入顺序和位置决定。

### 1. `std::vector`（动态数组）
#### 底层原理
- **内存布局**：连续的一维内存空间。
- **内部状态**：在 GCC libstdc++ 中，`std::vector` 通常由三个指针维护：
  - `_M_start`：指向已分配内存的首地址。
  - `_M_finish`：指向最后一个有效元素的下一个位置（即 `end()`）。
  - `_M_end_of_storage`：指向整个已分配内存块的末尾。
- **扩容机制**：
  - 当 `size() == capacity()` 时再次插入元素，会触发扩容：
    1. 申请一段更大的新内存（GCC/Clang 通常翻倍扩容即 $2\times$，MSVC 通常为 $1.5\times$）。
    2. 将原容器中的元素**移动**（若移动构造函数是 `noexcept`）或**拷贝**到新内存中。
    3. 析构原内存中的对象，并释放旧内存空间。
  - 为什么通常采用 $1.5\times$ 或 $2\times$？若扩容因子过大容易浪费内存，若扩容因子 $\le 2$（如 $1.5$），后续扩容申请的内存有可能复用之前释放的内存碎片。
- **时间复杂度**：
  - 随机访问 `operator[]` / `at()`：$O(1)$
  - 尾部插入/删除 `push_back()` / `pop_back()`：均摊 $O(1)$，最坏扩容 $O(n)$
  - 中间/头部插入/删除 `insert()` / `erase()`：$O(n)$（需要内存搬移）

#### 关键注意点
- **`reserve()` vs `resize()`**：
  - `reserve(n)`：只预分配容量（改变 `capacity`），不构造对象，不改变 `size`。
  - `resize(n)`：改变容器大小（改变 `size`），超出部分会默认构造或值初始化对象。
- **`vector<bool>` 特化坑**：`vector<bool>` 不是标准容器，它为了节省内存做了位压缩（每个 bool 占 1 bit），其 `operator[]` 返回的是代理对象（`std::vector<bool>::reference`），无法直接绑定到普通的 `bool&` 上。

---

### 2. `std::deque`（双端队列）
#### 底层原理
- **内存布局**：分段连续内存，采用**“中控器（Map）+ 缓冲区（Buffer）”**的二级架构。
  ```text
  中控器 (Map: 连续的指针数组)
  [ ptr0 | ptr1 | ptr2 | ptr3 ]
     │      │      │
     │      │      └──> [ 缓冲区2: Node 8 | Node 9 | ... ]
     │      └─────────> [ 缓冲区1: Node 4 | Node 5 | ... ]
     └────────────────> [ 缓冲区0: Node 0 | Node 1 | ... ]
  ```
- **寻址方式**：迭代器内部保存了 `cur`（当前元素指针）、`first`（缓冲区起始）、`last`（缓冲区末尾）和 `node`（指向中控器的指针）。随机访问 `deque[i]` 时，先通过除法/位移定位中控器节点，再通过取模定位缓冲区偏移，两次指针解引用，速度略逊于 `vector`。
- **时间复杂度**：
  - 头尾插入/删除 `push_front` / `pop_front` / `push_back` / `pop_back`：$O(1)$
  - 随机访问 `operator[]`：$O(1)$
  - 中间插入/删除：$O(n)$

#### 与 `vector` 对比
- `deque` 在头尾操作时**不需要整体移动内存**，扩容中控器比整体扩容数据廉价得多。
- 缺点是内存非全局连续，无法利用 CPU 缓存预取，且有指针维护的额外开销。

---

### 3. `std::list`（双向循环链表）
#### 底层原理
- **内存布局**：非连续内存，每个节点由三部分组成：`prev` 指针、`next` 指针、数据域 `data`。
- **时间复杂度**：
  - 任意已知位置插入/删除：$O(1)$（只需改变指针指向）
  - 随机访问：不支持，仅支持双向顺序遍历（双向迭代器 `BidirectionalIterator`），查找耗时 $O(n)$。

#### 优缺点
- 优势：插入、删除极快，且任何插入操作**绝不导致已有迭代器或引用失效**；删除操作仅导致被删节点的迭代器失效。
- 劣势：每个元素都需要额外的两个指针开销（64位系统下额外 16 字节），缓存局部性极差。

---

### 4. `std::forward_list` 与 `std::array`
- **`std::forward_list`**：单向链表，只维护 `next` 指针。插入和删除函数为 `insert_after` / `erase_after`。适用于内存极度敏感且只需单向遍历的场景。
- **`std::array`**：固定大小数组 `std::array<T, N>`，内存分配在栈上（或跟随外层对象），大小编译期确定，没有动态内存分配和扩容开销，比原生 C 数组更安全（具备 STL 容器接口，如 `size()`、`begin()`、`end()`、`at()` 越界检查）。

---

## 二、关联容器（Associative Containers）

关联容器以键值对（Key-Value）或纯键（Key）方式组织数据。底层基于**自平衡二叉搜索树——红黑树（Red-Black Tree）**实现。

### 容器种类
1. **`std::set`**：唯一 Key，自动升序排序。
2. **`std::multiset`**：允许重复 Key，自动排序。
3. **`std::map`**：`std::pair<const Key, Value>`，Key 唯一，按 Key 排序。
4. **`std::multimap`**：允许重复 Key 的键值对映射。

### 核心特性
- **时间复杂度**：查找 `find`、插入 `insert`、删除 `erase` 均为稳定 $O(\log n)$。
- **严格弱序**：存入的 Key 必须定义比较操作（默认使用 `std::less<Key>`，即需要重载 `<` 运算符）。
- **Key 的不可变性**：为了维护树的自平衡结构，迭代器指向的 Key 是只读的（`set` 的迭代器直接是 const 迭代器，`map` 的迭代器指向 `pair<const Key, T>`），不能通过迭代器修改 Key。
- **`std::map` 的 `operator[]` 陷阱**：
  ```cpp
  std::map<int, int> mp;
  int val = mp[10]; // 注意：如果 key=10 不存在，operator[] 会自动插入一个默认构造的元素 {10, 0}
  ```
  若只做查询，建议使用 `mp.find(10)`，C++20 起可使用 `mp.contains(10)`。

---

## 三、无序关联容器（Unordered Containers）

C++11 引入，底层基于**哈希表（Hash Table）**，采用**开链法/拉链法（Separate Chaining）**处理哈希冲突。

```text
Bucket 数组 (连续内存指针数组)
[ bucket 0 ] ──> Node(keyA, val) ──> Node(keyB, val) ──> nullptr
[ bucket 1 ] ──> nullptr
[ bucket 2 ] ──> Node(keyC, val) ──> nullptr
```

### 容器种类
1. **`std::unordered_set`** / **`std::unordered_multiset`**
2. **`std::unordered_map`** / **`std::unordered_multimap`**

### 核心特性
- **时间复杂度**：
  - 平均情况：插入、查找、删除均为 $O(1)$。
  - 最坏情况：大量 Hash 碰撞导致所有元素退化在同一链表，降级为 $O(n)$。
- **依赖要素**：自定义类型作为 Key 时，必须提供两样东西：
  1. **哈希函数**：特化 `std::hash<Key>` 或传入仿函数。
  2. **判等运算符**：重载 `operator==` 或传入判等仿函数。
- **扩容与 Rehash**：
  - **负载因子（Load Factor）**：$\alpha = \frac{\text{size}}{\text{bucket\_count}}$。
  - 默认 `max_load_factor()` 通常为 $1.0$。当实际负载因子超过阈值时，会触发 Rehash：申请更多桶数组，重新计算所有元素的 Hash 并分配到新桶中。

---

## 四、容器适配器（Container Adapters）

容器适配器并不是从零实现的数据结构，而是通过**组合/封装底层序列容器**并限制对外暴露的接口来实现特定的数据结构语义。

| 适配器 | 默认底层容器 | 支持的可选底层容器 | 核心操作 |
| :--- | :--- | :--- | :--- |
| **`std::stack`** | `std::deque` | `vector`, `list`, `deque` | `push`, `pop`, `top` (LIFO) |
| **`std::queue`** | `std::deque` | `list`, `deque` (不可用 `vector`) | `push`, `pop`, `front`, `back` (FIFO) |
| **`std::priority_queue`** | `std::vector` | `vector`, `deque` | `push`, `pop`, `top` (堆序) |

### 关键解析
1. **为什么 `std::queue` 不能用 `std::vector` 作为底层？**
   - 队列需要在头部弹出元素（`pop()` 对应 `pop_front()`），而 `vector` 没有提供 `pop_front()` 接口（因为其头部删除复杂度为 $O(n)$）。
2. **`std::priority_queue`（优先队列）**：
   - 内部由 STL 算法（`std::make_heap`、`std::push_heap`、`std::pop_heap`）直接在连续内存（`vector`）上维护完全二叉树结构。
   - **大顶堆 vs 小顶堆**：
     ```cpp
     // 默认为大顶堆（使用 std::less，堆顶是最大值）
     std::priority_queue<int> max_heap;

     // 小顶堆（使用 std::greater，堆顶是最小值）
     std::priority_queue<int, std::vector<int>, std::greater<int>> min_heap;
     ```

---

## 五、面试与实战高频核心考点

### 1. 迭代器失效（Iterator Invalidation）规则总结

| 容器 | 插入操作对迭代器的影响 | 删除操作对迭代器的影响 |
| :--- | :--- | :--- |
| **`vector`** | 若引起扩容，**全部失效**；若未扩容，插入点之后的迭代器失效。 | 被删元素及之后的所有迭代器**全部失效**。 |
| **`deque`** | 插入任何位置（除头尾）会导致**全部失效**；头尾插入会导致迭代器失效，但引用通常保持有效。 | 删除头尾仅头尾失效；删除中间会导致**全部失效**。 |
| **`list` / `forward_list`** | **全部不失效**。 | 仅**被删除元素**的迭代器失效，其他不受影响。 |
| **`map` / `set` / `unordered_*`** | **全部不失效**（无序容器若触发 rehash 则失效）。 | 仅**被删除元素**的迭代器失效。 |

> **安全删除模式**：
> ```cpp
> // 传统循环删除特定元素
> for (auto it = vec.begin(); it != vec.end(); ) {
>     if (*it == target) {
>         it = vec.erase(it); // erase 会返回下一个有效迭代器
>     } else {
>         ++it;
>     }
> }
> // C++20 推荐直接使用 std::erase / std::erase_if
> std::erase(vec, target);
> ```

---

### 2. `emplace_back` vs `push_back`

- **`push_back`**：接收对象的引用（左值或右值），若传入构造实参，会先在调用处构造一个临时对象，再通过拷贝或移动构造函数转移到容器内存中，最后析构临时对象。
- **`emplace_back`**：基于 C++11 可变参数模板（Variadic Templates）与完美转发（`std::forward`），直接在容器分配好的未初始化内存上调用 `placement new` 进行原地构造，避免了一次额外的拷贝/移动与析构开销。

```cpp
struct Person {
    std::string name;
    int age;
    Person(std::string n, int a) : name(std::move(n)), age(a) {}
};

std::vector<Person> v;
v.push_back(Person("Alice", 20)); // 构造临时对象 -> 移动到容器 -> 析构临时对象
v.emplace_back("Alice", 20);       // 在容器内存中就地构造，零多余开销
```

---

### 3. `map` 与 `unordered_map` 如何选型？

| 对比维度         | `std::map`            | `std::unordered_map`    |
| :----------- | :-------------------- | :---------------------- |
| **底层实现**     | 红黑树（自平衡二叉查找树）         | 哈希表（开链法）                |
| **查找/增删复杂度** | 稳定 $O(\log n)$        | 平均 $O(1)$，最坏 $O(n)$     |
| **有序性**      | 严格有序（支持按区间范围查询）       | 无序                      |
| **Key 的要求**  | 仅需重载 `<`（提供严格弱序）      | 需提供 `hash` 函数和 `==` 运算符 |
| **空间开销**     | 每个节点额外存左右子节点及父指针与颜色   | 连续的桶数组 + 单向链表指针开销       |
| **选型建议**     | 需要按顺序输出、求前驱后继、区间遍历时选用 | 纯高频单点查找/更新、追求极端性能时选用    |

---

## 六、相关链接与知识图谱贯通

### 1. C++ 语言进阶体系
- [[18-链表与容器]]：`std::list`、`std::forward_list` 与 `std::queue` 深入剖析及选型决策树
- [[17-数组与动态数组]]：连续内存排布、动态数组分配与 `vector`/`array` 内存基石
- [[12-类模板]]：STL 容器的泛型设计、模板特化与空间配置器（Allocator）基础
- [[09-运算符重载]]：为自定义类型重载 `<` 与 `==`，支持 `map` 严格弱序与 `unordered_map` 判等
- [[05-深浅拷贝与const]]：容器扩容搬移、对象拷贝构造、移动语义与 const 迭代器保护

### 2. 嵌入式八股核心联动
- [[STL容器对比]]：面试高频题——四大容器族底层对比、迭代器失效防范及工程选型总结
- [[智能指针对比]]：在容器中管理裸指针 vs 智能指针（`unique_ptr`/`shared_ptr`）的生命周期与内存安全
- [[二叉树概念]]：`std::map` / `std::set` 底层依赖的自平衡二叉搜索树（红黑树）与二叉堆结构
- [[内存管理]]：堆内存申请释放、C++ 空间配置器与内存碎片化治理

### 3. 算法刷题实战联动（Hot100）
- [[哈希表]]：`unordered_map` / `unordered_set` 的算法层底层机制（拉链法、开放寻址、装载因子与 Rehash）
- [[哈希表用法]]：力扣算法高频模板（计数器、两数之和差值匹配、数组模拟哈希优化）
- [[Hot100 15天学习TodoList]]：算法与数据结构 15 天高频通关训练计划
- [[八股文知识图谱]]：嵌入式与系统开发全景知识图谱总览
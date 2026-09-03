
---
### 1. 普通成员函数与隐藏 `this` 指针

**所有非静态成员函数都有一个隐藏的 `this` 指针参数。**
即使该成员函数**没有用到任何成员变量**，编译器在生成代码时依然会将 `this` 指针作为第一个隐式参数传入。

```cpp
class A {
    int x;
public:
    // 虽然没用到 x，但 this 指针依然存在
    void foo() { 
        std::cout << "hello"; 
    }
};

// 编译器内部大致等价于：
// void A::foo(A* const this) { std::cout << "hello"; }
```

**为什么不用到也要传？**

- **ABI（应用二进制接口）一致性**：编译器在编译调用点时，可能并不知道函数体内部是否使用了成员变量（尤其是在分离编译、头文件声明的情况下）。为了保证统一的调用约定，`this` 必须始终传递。
- **虚函数机制**：如果 `foo` 是虚函数或被继承重写，子类版本可能需要访问自己的成员变量，基类的调用框架必须预留 `this`。
- **优化例外**：虽然 ABI 层面 `this` 一定存在，但在开启高级优化（如 `-O2`）且函数被内联或链接器能证明 `this` 未被使用时，编译器**可能**在最终机器码中消除对 `this` 的实际使用，但这属于优化行为，不改变语言语义。

---

### 2. `static` 修饰的成员函数

**`static` 成员函数没有隐藏的 `this` 指针。**

```cpp
class A {
    static int count; //包括被继承的类，所有继承体系只有一个count
public:
    static void bar() {
        // 这里没有 this 指针
        // 不能访问非静态成员变量
        count++; // ✅ 只能访问静态成员
        // x++;   // ❌ 编译错误，没有 this
    }
};

// 编译器内部等价于一个普通的自由函数：
// void A_bar() { ... }
```

- `static` 成员函数本质上就是作用域限定在类命名空间内的普通函数。
- 可以通过类名直接调用 `A::bar()`，无需对象实例。
- 正因为没有 `this`，所以 `static` 成员函数**不能声明为 `const`/`volatile`**（这些修饰符修饰的是 `this` 指向的对象）。

---

### 3. `const` 修饰的成员函数

**`const` 成员函数仍然有 `this` 指针，但类型变了。**

```cpp
class A {
    int x;
public:
	 // foo方法不会修改当前对象的任何非静态成员变量（除非该变量被标记为mutable）。
    void foo() const //这里const修饰的是隐藏的 this 指针
    {
        // this 的类型是 const A* const，而非 A* const
        // x = 10; // ❌ 编译错误
    }
};

// 编译器内部大致等价于：
// void A::foo(const A* const this) { ... }
```

关键区别：

|修饰|`this` 的类型|含义|
|---|---|---|
|无|`A* const this`|指针本身不可变，指向的对象可修改|
|`const`|`const A* const this`|指针本身不可变，指向的对象也不可修改|
|`volatile`|`volatile A* const this`|每次访问成员都必须从内存重新读取|
|`const volatile`|`const volatile A* const this`|两者兼具|

> ⚠️ 注意：`const` 修饰的是 **`this` 所指向的对象**，不是 `this` 指针本身（`this` 指针本身永远是 `const` 的，即你不能让 `this` 指向别的地址）。

---

### 4. 类对象大小的计算规则

`sizeof(A)` 的计算遵循以下核心原则：

#### ① 只与非静态数据成员有关

- **成员函数**（包括虚函数表指针除外）不占对象大小
- **`static` 数据成员**不占对象大小（它们存储在全局/静态区）
- **typedef / using / enum** 等类型别名不占大小

#### ② 内存对齐（Alignment）

每个成员的偏移量必须是其 `alignof` 的整数倍，结构体总大小必须是**最大对齐值**的整数倍。

```cpp
class A {
    char a;      // offset 0, size 1
    int b;       // offset 4 (对齐到4), size 4
    char c;      // offset 8, size 1
};
// sizeof(A) = 12（不是6！尾部填充3字节使总大小为4的倍数）
```

#### ③ 虚函数表指针（vptr）

只要类中有**虚函数**（包括继承来的），对象就会多出一个 vptr：

- 64位系统：**+8 字节**
- 32位系统：**+4 字节**
- 无论有多少个虚函数，通常只有**一个** vptr（多重继承除外）

```cpp
class B {
    virtual void foo();
    char x;
};
// 64位: sizeof(B) = 16 (8 vptr + 1 char + 7 padding)
```

#### ④ 空类大小不为零

```cpp
class Empty {};
// sizeof(Empty) == 1
```

保证每个对象都有唯一地址，避免两个不同对象拥有相同指针。但如果空类作为**基类**被继承，编译器会执行 **EBO（Empty Base Optimization）**，基类部分可以不占额外空间：

```cpp
class Derived : public Empty {
    int x;
};
// sizeof(Derived) == 4（EBO生效，Empty不占空间）
```

#### ⑤ 快速计算公式总结

```
sizeof(Class) = 
    Σ(各非静态成员大小 + 对齐填充) 
  + vptr大小(若有虚函数)
  + 尾部对齐填充
  ≥ 1（空类保底）
```

> 💡 **实践建议**：实际开发中不要靠心算，直接用 `sizeof()` 和 `offsetof()` 验证。不同编译器、平台、`#pragma pack` 设置都会影响结果。可以用 `static_assert(sizeof(A) == expected)` 在编译期做检查。

---

## 相关笔记

- [[变量与修饰]] — `static`/`const`/`volatile` 成员函数与 this 指针
- [[内存对齐]] — 类对象 sizeof 计算中的对齐规则与 vptr
- [[深浅拷贝]] — 拷贝构造函数与 Rule of Three/Five
- [[内存管理]] — RAII、析构函数与智能指针
- [[八股文知识图谱]] — 嵌入式八股文知识脉络全景

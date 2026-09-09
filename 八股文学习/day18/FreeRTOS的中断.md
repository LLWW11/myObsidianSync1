
---

## 整体协作心智图（全局视角）

```
[硬件中断发生]
       │
       ▼
[NVIC 硬件仲裁] ── 数值越小优先级越高 (0 最高, 15 最低)
       │
       ├─ 优先级 0 ~ 4 (高于 MAX_SYSCALL) ──▶ 绝对不被 RTOS 屏蔽 (零延迟中断，严禁调用任何 RTOS API)
       │
       └─ 优先级 5 ~ 15 (低于等于 MAX_SYSCALL) ──▶ 受 BASEPRI 临界区管理
              │
              ▼ 进入 ISR
       [执行 ISR: 快进快出]
              │
              ├─ 调用 xQueueSendFromISR(..., &xHigherPriorityTaskWoken)
              │    └─ 若唤醒了更高优先级任务，将 xHigherPriorityTaskWoken 置为 pdTRUE
              │
              ▼
       [调用 portYIELD_FROM_ISR(xHigherPriorityTaskWoken)]
              │
              └─ 若为 pdTRUE ──▶ 写入 SCB->ICSR 寄存器，悬起 PendSV 中断 (挂起调度请求)
                     │
                     ▼
       [ISR 执行完毕，硬件退栈]
              │
              ▼ (当没有更高优先级中断嵌套时)
       [硬件自动响应最低优先级的 PendSV_Handler]
              │
              ├─ 保存旧任务现场 (软件压栈 R4-R11 到旧任务 PSP)
              ├─ 调用 vTaskSwitchContext() 选出最高优先级就绪任务
              └─ 恢复新任务现场 (从新任务 PSP 软件弹出 R4-R11)
                     │
                     ▼ 异常返回 (EXC_RETURN，硬件自动恢复 R0-R3, R12, LR, PC, xPSR)
             [直接运行被唤醒的高优先级任务]
```

---

## 一、Cortex-M 中断优先级与 NVIC 机制

### 1. 优先级数值规则：数值越小，优先级越高
- **Cortex-M NVIC 硬件中断**：**0 为最高优先级，数值越大优先级越低**。
- **与 FreeRTOS 任务优先级的核心冲突**：

| 对比维度 | Cortex-M 中断优先级 | FreeRTOS 任务优先级 |
|---|---|---|
| **数值与优先级关系** | **数字越小，优先级越高**（0 为最高硬件优先级） | **数字越大，优先级越高**（0 为最低优先级 `Idle Task`） |
| **调度仲裁实体** | Cortex-M NVIC 硬件逻辑仲裁 | FreeRTOS 软件调度器（就绪列表位图 / 链表） |
| **执行上下文** | 中断上下文（运行于 Handler 模式，使用 MSP 主栈） | 任务上下文（运行于 Thread 模式，使用 PSP 进程栈） |
| **抢占规则** | 抢占优先级高的中断可立即打断低优先级中断（中断嵌套） | 高优先级就绪任务在调度点抢占低优先级任务 |

### 2. 抢占优先级（Preemption Priority） vs 子优先级（Sub-priority）
Cortex-M 的 NVIC 允许将中断优先级拆分为两个层级：
- **抢占优先级**：决定中断是否能够相互嵌套。高抢占优先级的中断可以打断正在执行的低抢占优先级中断。
- **子优先级（响应优先级 / 迎手优先级）**：当两个中断同时到达且**抢占优先级相同**时，子优先级高的先被响应；**但抢占优先级相同的中断之间绝不能相互打断嵌套**。
- 若两者都相同：按中断向量表中的硬件编号（IRQ Number）排序，编号越小越先响应。

### 3. 寄存器高位对齐原则（MSB-aligned）
- ARM Cortex-M 架构规范将中断优先级寄存器（`IPR`）定义为 8 位宽（支持 0~255 级）。
- 绝大多数芯片厂商（如 ST、NXP）为了降低芯片功耗与硅片成本，硬件上只实现高 3~4 位。
- **以 STM32（Cortex-M3/M4/M7）为例**：只实现了**高 4 位（[7:4]）**，低 4 位（[3:0]）固定读为 0。

```
  Bit:   [7]   [6]   [5]   [4]   [3]   [2]   [1]   [0]
       ┌─────┬─────┬─────┬─────┬─────┬─────┬─────┬─────┐
       │     有效的 4 位优先级      │ 0(硬件未实现，固定读出为0)  │
       └─────┴─────┴─────┴─────┴─────┴─────┴─────┴─────┘
```

> **注意**：往寄存器写入优先级数值时，必须将逻辑值左移 4 位（即 `priority << (8 - 4)`）。例如逻辑优先级 5，写入硬件寄存器的真实值是 `0x50`。

### 4. 为什么 FreeRTOS 强烈要求 NVIC 分组必须为 Group 4？
- 在 STM32 启动时，必须显式调用库函数设置分组：
  ```c
  HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
  ```
- **Group 4 含义**：分配 **4 位全为抢占优先级（0~15 级），0 位子优先级**。
- **底层原因**：
  1. FreeRTOS 内核的临界区管理依靠 Cortex-M 的 `BASEPRI` 寄存器。
  2. `BASEPRI` 是一个简单的硬件阈值掩码，它只做单向的**高位数值比对**（$\ge$ 阈值即屏蔽）。
  3. 如果配置了子优先级位，抢占优先级与子优先级的位边界会变得错综复杂，`BASEPRI` 无法只屏蔽某一部分子优先级，会导致优先级过滤逻辑错乱，临界区保护失效。
  4. 因此 FreeRTOS 在开启调试断言（`configASSERT`）时，会在 `vPortValidateInterruptPriority()` 中校验优先级分组，若不是 Group 4 会直接触发断言死循环。

---

## 二、BASEPRI 寄存器与 FreeRTOS 临界区管理

### 1. Cortex-M 三大中断屏蔽寄存器对比

| 寄存器 | 宽度 | 屏蔽行为 | 汇编操作指令 | 影响范围与特点 |
|---|---|---|---|---|
| **PRIMASK** | 1 bit | 置 1 时屏蔽除 NMI 和 HardFault 之外的所有异常与中断 | `CPSID I` / `CPSIE I` | 全局暴力关中断，会产生不可预测的中断延迟 |
| **FAULTMASK** | 1 bit | 置 1 时屏蔽除 NMI 外的所有异常与中断（包括 HardFault） | `CPSID F` / `CPSIE F` | 相当于把执行优先级提升到 -1，常用于致命错误恢复 |
| **BASEPRI** | 8 bit | 写入数值 $N$ 时，**屏蔽所有优先级数值 $\ge N$ 的中断**；数值 $< N$ 的中断**不受任何影响** | `MSR BASEPRI, R0` | **精细化分水岭管理**，实现零延迟中断的核心机制 |

### 2. FreeRTOS 基于 BASEPRI 的分水岭设计
在 `FreeRTOSConfig.h` 中，有两个决定中断体系结构的关键宏：

```c
// 1. 逻辑优先级阈值（提供给库函数 HAL_NVIC_SetPriority 使用，范围 0 ~ 15）
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY   5

// 2. 写入 BASEPRI 寄存器的真实对齐值（逻辑值左移 4 位）
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - 4) ) // 0x50
```

这把整个系统的中断划分为泾渭分明的两个阵营：

```
中断优先级数值:  0    1    2    3    4    5    6    7 ... 14   15
优先级高低:   [======= 最高 =======]   [======= 最低 =======]
                                     ▲
                                     │ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY = 5
                                     │ (BASEPRI 阈值 0x50)
┌────────────────────────────────────┴─────────────────────────────────────┐
│ 优先级 0 ~ 4 (高于 MAX_SYSCALL):                                         │
│ - 绝对不受 BASEPRI 屏蔽 (零中断延迟 Zero Interrupt Latency)               │
│ - 严禁调用任何 FreeRTOS API (包括 FromISR 版本)                          │
│ - 典型用途: 硬实时场景 (高频电机 FOC 矢量控制、PWM 刹车急停、高频采样)       │
├──────────────────────────────────────────────────────────────────────────┤
│ 优先级 5 ~ 15 (低于等于 MAX_SYSCALL):                                    │
│ - 在系统临界区内会被 BASEPRI 屏蔽 (向 BASEPRI 写入 0x50)                   │
│ - 可以安全调用 FreeRTOS 的 `...FromISR` 系列 API                          │
│ - SysTick 和 PendSV 属于此类，通常直接配置为最低优先级 15 (0xF0)            │
└──────────────────────────────────────────────────────────────────────────┘
```

### 3. 为什么不使用 PRIMASK 关全局中断？
- 若使用 `PRIMASK`，内核每次进入临界区都会全局禁用中断。如果临界区执行时间较长（如遍历任务就绪链表），会导致电机控制、高频采样等关键硬件事件丢失或延迟抖动（Jitter）。
- 采用 `BASEPRI` 进行分水岭管理，可以让优先级 0~4 的紧急硬件中断做到**零中断延迟（Zero Interrupt Latency）**，即便操作系统调度器正在深度修改内部数据结构，硬实时中断依然能够以确定性的纳秒级延迟立即响应。

---

## 三、FreeRTOS 中 ISR 的设计规范与红线

### 1. 绝对禁止阻塞等待（No Blocking in ISR）
- **深层原理**：
  - **任务（Task）**：拥有独立的任务控制块（TCB）和专属的任务栈（PSP）。当任务调用阻塞 API（如 `vTaskDelay()` 或带超时的 `xQueueReceive()`）时，内核将该任务状态改为 Blocked，存入延时列表，并将 CPU 调度权转交给其他就绪任务。
  - **中断（ISR）**：**没有 TCB**，它借用的是全局的主栈（MSP，Main Stack Pointer）。当中断被响应时，CPU 处于 Handler 模式。若在 ISR 中尝试阻塞，内核既没有实体对象可以挂起，也没有独立的上下文可供保留，**系统将直接崩溃或触发 HardFault**。
- **红线规则**：
  - 严禁在 ISR 中调用普通任务 API（如 `vTaskDelay()`、`xQueueSend()`）。
  - 严禁在 ISR 中调用带有阻塞超时参数 `xTicksToWait` 的函数。
  - 严禁在 ISR 中使用互斥锁（Mutex），因为互斥锁涉及任务所有权和优先级继承，中断不属于任何任务。

### 2. 黄金原则：快进快出（前后台分离机制）
- **前台（ISR 顶半部）**：只做最紧急的硬件操作——清除外设中断标志位、读取数据寄存器到 RAM 缓冲区、调用 `FromISR` API 投递消息或释放信号量通知后台任务、触发任务切换后立即退出。
- **后台（Task 底半部）**：耗时的数据解包、复杂协议栈解析、算法滤波计算全部放在普通任务中异步处理。

---

## 四、FromISR API 的底层机制

所有能够在中断中调用的 FreeRTOS API 均带有 `FromISR` 后缀，如 `xQueueSendFromISR()`、`xSemaphoreGiveFromISR()`、`vTaskNotifyGiveFromISR()` 等。

### 1. 普通 API 与 `FromISR` API 的三大本质差异
| 对比项          | 普通 API           | FromISR API                                                  |
| ------------ | ---------------- | ------------------------------------------------------------ |
| 运行环境         | 任务上下文            | 中断上下文                                                        |
| 是否使用临界区（关中断） | 使用               | 不使用，用极短的状态保护代替                                               |
| 是否可以阻塞       | 可以（带 timeout 参数） | 禁止阻塞，无 timeout                                               |
| 唤醒高优先级任务后    | 立即调度切换           | 只设置 `xHigherPriorityTaskWoken`，由你决定何时 `portYIELD_FROM_ISR()` |
| 链表操作         | 完整、立即            | 精简版（有些更新推迟到 PendSV / 任务层）                                    |
| 典型函数         | `xQueueSend()`   | `xQueueSendFromISR()`                                        |


### 2. 核心出参参数：`BaseType_t *pxHigherPriorityTaskWoken`
- **定义与作用**：该参数是一个出参指针。调用前通常初始化为 `pdFALSE`。
- **状态流转逻辑**：
  1. 当 `FromISR` API 将数据放入队列或释放信号量时，内核会检查是否有任务正在等待该资源。
  2. 若解除阻塞的任务优先级**高于当前正在被中断打断的任务优先级**，内核将 `*pxHigherPriorityTaskWoken` 显式赋值为 `pdTRUE`。
  3. 若被唤醒任务的优先级**低于或等于**当前被打断的任务，该变量**保持原值不变**。
- **为什么不覆盖写回 `pdFALSE`？**
  - 便于一个 ISR 内级联调用多个 API，共用同一个标记变量。例如：
  ```c
  void USART1_IRQHandler(void)
  {
      BaseType_t xHigherPriorityTaskWoken = pdFALSE;

      // 连续调用两个 FromISR API，共享一个标记变量
      xQueueSendFromISR(xRxQueue, &data1, &xHigherPriorityTaskWoken);
      xSemaphoreGiveFromISR(xRxSem, &xHigherPriorityTaskWoken);

      // 只要其中任意一个 API 唤醒了更高优先级任务，最终变量都为 pdTRUE
      portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
  }
  ```

---

## 五、`portYIELD_FROM_ISR()` 与 PendSV 延迟调度机制

### 1. 为什么不在 ISR 内部直接做任务上下文切换？
- **中断嵌套安全性**：
  假设低优先级中断 A 正在运行，突然被高优先级中断 B 打断（嵌套）。若高优先级中断 B 在执行完毕前直接切走任务的进程栈指针（PSP），会导致中断 A 悬空无法按正确的压栈顺序干净退栈，中断栈帧彻底错乱破坏。
- **硬件设计规范**：
  Cortex-M 架构要求，任务上下文切换必须在**没有任何中断嵌套、即将从 Handler 模式返回 Thread 模式的安全边界**上进行。

### 2. PendSV（可挂起的系统服务调用）的妙用
- FreeRTOS 将 **PendSV 的异常优先级配置为硬件最低（15 / 0xF0）**。
- `portYIELD_FROM_ISR(xHigherPriorityTaskWoken)` 宏底层剖析：

```c
// portYIELD_FROM_ISR 宏展开
#define portYIELD_FROM_ISR( xHigherPriorityTaskWoken ) \
    if( ( xHigherPriorityTaskWoken ) != pdFALSE )      \
    {                                                  \
        portYIELD();                                   \
    }

// portYIELD() 在 Cortex-M 上的底层实现：
#define portYIELD()                                    \
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;                \
    __DSB();                                           \
    __ISB();
```

- 当 `xHigherPriorityTaskWoken == pdTRUE` 时，向 Cortex-M 的系统控制寄存器 `SCB->ICSR` 写入 `PENDSVSET` 位，**悬起（Pending）PendSV 异常**。
- 因为 PendSV 优先级最低，只要还有任何硬件中断在执行，PendSV 就绝不会被响应；只有当所有的硬件中断全部执行完毕、退栈到最外层时，硬件才会自动响应挂起的 PendSV。

### 3. 完整上下文切换时序（ASCII 时序流程）

```
时间轴 ─────────────────────────────────────────────────────────────────────────▶
 
[Task A (优先级 1)] 正在运行 (Thread 模式, 使用 PSP)
       │
       │ (硬件中断到来: 如 USART 接收完成)
       │ ── 硬件自动将 R0~R3, R12, LR, PC, xPSR 压入 Task A 的栈 (PSP)
       ▼
 ┌─ [USART_IRQHandler] (优先级 6, Handler 模式, 使用 MSP) ────────────────────────────┐
 │  1. xQueueSendFromISR(q, data, &xHigherPriorityTaskWoken);                       │
 │     └─ 唤醒了 Task B (优先级 3, 高于 Task A) ──▶ xHigherPriorityTaskWoken = pdTRUE │
 │  2. portYIELD_FROM_ISR(xHigherPriorityTaskWoken);                                │
 │     └─ 检测到 pdTRUE，向 SCB->ICSR 写位，挂起最低优先级的 PendSV 中断                  │
 └──────────────────────────────────────────────────────────────────────────────────┘
       │
       │ (USART 中断服务函数执行完毕，准备退栈)
       ▼
 [检查是否有其他更高优先级硬件中断处于挂起态？] ── 否 ──▶
       │
       ▼ (所有硬件中断执行完毕，CPU 响应优先级最低的 PendSV)
 ┌─ [PendSV_Handler] (优先级 15, Handler 模式, 使用 MSP) ─────────────────────┐
 │  1. 手动将 Task A 的 R4~R11 寄存器压入 Task A 的栈 (PSP)                    │
 │  2. 将当前的 PSP 栈顶保存到 Task A 的 TCB->pxTopOfStack                     │
 │  3. 调用 vTaskSwitchContext() 选出最高就绪任务 (Task B)                     │
 │  4. 从 Task B 的 TCB->pxTopOfStack 恢复栈顶指针到 PSP                       │
 │  5. 手动从 Task B 的栈中弹出 R4~R11 寄存器                                   │
 │  6. 执行异常返回指令 (BX LR，EXC_RETURN: 0xFFFFFFFD)                        │
 └──────────────────────────────────────────────────────────────────────────┘
       │
       │ ── 硬件自动从 Task B 的 PSP 栈中恢复 R0~R3, R12, LR, PC, xPSR
       ▼
 [Task B (优先级 3)] 立即投入运行！(实现了中断后纳秒级的确定性抢占)
```

---

## 六、高频面试坑点与避坑 Checklist

### 坑点 1：忘记在 ISR 退出前调用 `portYIELD_FROM_ISR()`
- **故障现象**：ISR 已经成功把数据送入队列或释放信号量，但等待的高优先级任务并没有立刻执行，系统出现明显的周期性卡顿或毫秒级延时。
- **底层原因**：没有悬起 PendSV，调度器不会立即切换上下文。被唤醒的高优先级任务只能干等下一次系统滴答定时器（SysTick 中断，通常为 1ms 一次）触发时才被调度执行，系统实时性急剧恶化。

### 坑点 2：在优先级 0~4 的中断里调用了 `FromISR` API
- **故障现象**：偶发系统卡死在 `HardFault_Handler`，或内核出现就绪链表指针损坏（Memory Corruption）。
- **底层原因**：优先级 0~4 的中断高于 `configMAX_SYSCALL_INTERRUPT_PRIORITY`，不受 `BASEPRI` 保护。当内核正在执行任务调度临界区修改全局就绪链表（`pxReadyTasksLists`）时，若被 0~4 级中断打断并在其中调用 `FromISR` 修改了同一个链表，将破坏原子性。
- **调试排查**：FreeRTOS 开启 `configASSERT` 后，会在 `vPortValidateInterruptPriority()` 中拦截此非法调用并进入断言死循环。

### 坑点 3：中断优先级与任务优先级概念混淆
- **典型误区**：开发者误以为 NVIC 优先级 6 比 5 高，错误地把需要调 API 的中断设成了 4。
- **纠错**：在 Cortex-M 中，优先级数值 6 是**低于** 5 的；因此优先级数值 6 可以安全调用 `FromISR` API，而优先级数值 4 属于不可调用的零延迟中断。

### 坑点 4：STM32 HAL 库初始化漏配 `NVIC_PriorityGroup_4`
- **规范要求**：在使用 FreeRTOS 时，主函数初始化阶段必须第一步显式调用 `HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);`。如果保留默认分组或配错，`BASEPRI` 无法按预期屏蔽中断，系统运行一段时间后容易异常卡死。

---

> **面试一句话速记口诀**：
> - **优先级反向记**：硬件中断数小先跑，系统任务数大先跑；
> - **BASEPRI 分水岭**：小数值零延迟不调 API，大数值受管理调 FromISR；
> - **快进快出两部曲**：ISR 唤醒置 flag，portYIELD 挂 PendSV 换任务。

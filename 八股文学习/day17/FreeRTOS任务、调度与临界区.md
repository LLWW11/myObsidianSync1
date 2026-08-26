

---

## 一、任务控制块和任务栈

### 1. 任务栈（Task Stack）

每个任务 = 独立函数 + 独立栈。任务栈用于保存：

- 局部变量、函数参数、返回地址
- **上下文切换时的 CPU 寄存器现场**（R0-R12、LR、PC、xPSR；Cortex-M 上 R4-R11 由软件压栈）
- 函数调用链嵌套信息

要点：

- `xTaskCreate()` 的 `usStackDepth` 单位是**字（StackType_t）不是字节**，STM32 上 1 字 = 4 字节
- 栈溢出是最常见 bug，`configCHECK_FOR_STACK_OVERFLOW = 2` 开启检测：
	- 方式 1：检查栈指针是否越界
	- 方式 2：检查栈底填充图案（0xA5）是否被破坏

### 2. 任务控制块 TCB

**从所有权（生命周期管理）的角度：TCB归内核所有**

- **创建与销毁**：TCB 是由内核函数（如 `xTaskCreate()`）动态分配（或静态预分配）出来的。当任务被删除时，也是由内核负责回收这块内存。
- **调度控制**：内核的调度器通过操作 TCB 内部的链表节点（`xStateListItem`），把任务挂到就绪列表、阻塞列表等全局列表上。任务本身**无法**随意修改自己 TCB 中的关键字段（如优先级、栈顶指针），这些都是由内核代码在上下文切换时修改的。
- **数据隔离**：从内存地址看，TCB 属于内核的“数据区”或堆内存，并不属于任务的栈空间。任务的控制流完全由内核主宰。

**从逻辑归属（对象关系）的角度：归任务所有**

- **身份证明**：TCB 是任务的“身份证”。每个任务有且仅有一个 TCB，它记录了该任务的全部运行属性，核心成员如下：
- **句柄（Handle）**：当你在应用程序中调用 `xTaskCreate()` 返回的 `TaskHandle_t`，本质上就是指向这个 TCB 的指针。通过这个指针，**任务自己或外部程序**可以查询或修改该任务的状态（例如通过 `vTaskPrioritySet()` 修改优先级）。从这个视角看，TCB 代表了任务这个对象。

| 成员                              | 作用                                 |
| ------------------------------- | ---------------------------------- |
| `pxTopOfStack`                  | **栈顶指针，最关键成员，必须是第一个成员**，任务切换靠它恢复现场 |
| `xStateListItem`                | 链表节点，把任务挂到就绪/阻塞等状态链表               |
| `uxPriority` / `uxBasePriority` | 当前优先级 / 基础优先级（互斥锁优先级继承时临时提升）       |
| `pxStack`                       | 栈起始地址（溢出检查、删除任务释放内存用）              |
| `pcTaskName`                    | 任务名                                |

一句话总结：**TCB 记录元信息（状态、优先级、链表节点），任务栈保存运行现场，两者合起来才构成一个任务。**

加分点：
- `xTaskCreate`：动态内存一次性分配 TCB+栈
- `xTaskCreateStatic`：用户静态提供内存，避免运行时 malloc 失败，安全性更高

---

## 二、四种任务状态

```
        xTaskCreate
            │
            ▼
        ┌───────┐   调度器选中    ┌───────┐
        │ 就绪   │ ───────────▶ │ 运行    │
        │Ready  │ ◀─────────── │Running │
        └───────┘ 被高优先级抢占 └───────┘
         ▲    │                  │    │
         │    │ vTaskDelay/      │    │ vTaskSuspend()
         │    │ 等事件超时        │    ▼
         │    ▼              ┌─────────┐
         │  ┌───────┐        │ 挂起     │──vTaskResume──▶ 就绪
         │  │ 阻塞   │◀──────│Suspended│
         │  │Blocked│ 等待事件└─────────┘
         │  └───────┘
         │       ▲
         └───────┘ 延时到期/事件到达 → 回到就绪（不是直接运行！）
```

| 状态 | 含义 | 进入方式 | 退出方式 |
|---|---|---|---|
| Running 运行 | 正占用 CPU（单核仅一个） | 调度器选中 | 被抢占、主动阻塞/挂起 |
| Ready 就绪 | 只差 CPU | 创建成功、阻塞解除、延时到期 | 被调度器选中 |
| Blocked 阻塞 | 等待事件，**有超时时间** | `vTaskDelay()`、`xQueueReceive()` 等 | 事件到来或超时 → 进就绪态 |
| Suspended 挂起 | 被"冻结"，无超时概念 | `vTaskSuspend()` | 只能被 `vTaskResume()` 显式唤醒 |

高频考点——阻塞 vs 挂起：
- 阻塞：主动等事件，**自动超时退出**
- 挂起：被别的代码强制叫停，**不会自己醒来**

另有隐藏状态 Deleted（删除后由空闲任务回收内存）。

---

## 三、抢占式调度、时间片和优先级

三种策略由 `FreeRTOSConfig.h` 宏控制：

1. **抢占式调度**（`configUSE_PREEMPTION = 1`）
	高优先级任务一就绪就立即剥夺低优先级任务的 CPU，保证实时性。
2. **时间片轮转**（`configUSE_TIME_SLICING = 1`）
	**相同优先级**的就绪任务轮流执行，每任务跑一个 SysTick 周期切换一次。
3. **优先级**（0 ~ configMAX_PRIORITIES-1）
	- 数字越大优先级越高（与 Linux 相反）
	- 就绪表为数组 `pxReadyTasksLists[configMAX_PRIORITIES]` + 位图记录非空优先级
	- 用 **CLZ 前导零指令一条指令找出最高优先级**，查找 O(1)

调度规则一句话：**不同优先级看抢占，相同优先级看时间片。**
关闭时间片后，同优先级只有当前任务主动让出 CPU 才切换。

---

## 四、任务切换的触发条件

本质：保存当前任务现场到它的栈 → 更新 TCB → 从下一个任务的栈恢复现场。
Cortex-M 上由 **PendSV 异常**完成（必须设为最低优先级，防止打断其他中断处理）。

触发条件：

1. **SysTick 时钟节拍中断**：检查延时到期 / 时间片用完 → 触发 PendSV
2. **更高优先级任务就绪（抢占）**：
	- 中断中调用 FromISR API 使高优任务就绪，退出中断时 `portYIELD_FROM_ISR()`
	- 任务中创建/恢复了更高优先级任务
3. **任务主动放弃 CPU**：
	- `taskYIELD()`
	- 阻塞类 API：`vTaskDelay()`、拿不到数据的 `xQueueReceive()` / `xSemaphoreTake()` 等
4. `vTaskDelete` / `vTaskSuspend` 删除或挂起自己

PendSV 切换流程简述：
进入异常硬件自动压栈 R0-R3,R12,LR,PC,xPSR → PendSV handler 软件压栈 R4-R11 → 保存 pxTopOfStack 到当前 TCB → Ready List中取最高优先级任务的 TCB → 恢复其寄存器 → 异常返回。
流程图：
```
                     TaskA正在运行
                           │
                           ▼
                  出现任务切换条件
                           │
          ┌────────────────┼────────────────┐
          │                │                │
        SysTick         ISR唤醒任务       TaskA阻塞
          │                │                │
          └────────────────┼────────────────┘
                           ▼
                    请求 PendSV
                           │
                           ▼
                  ┌─────────────────┐
                  │ PendSV Handler  │
                  └─────────────────┘│
                           ▼
             CPU自动保存 R0-R3,R12,LR,PC,xPSR
                           │
                           ▼
              FreeRTOS保存 R4-R11
                           │
                           ▼
             保存PSP到TaskA的TCB
                           │
                           ▼
                 vTaskSwitchContext()
                           │
                           ▼
                找最高优先级Ready任务
                           │
                           ▼
               pxCurrentTCB = TaskB
                           │
                           ▼
               读取TaskB->pxTopOfStack
                           │
                           ▼
                恢复TaskB R4-R11
                           │
                           ▼
                     更新PSP
                           │
                           ▼
                     退出PendSV
                           │
                           ▼
              CPU自动恢复其余寄存器
                           │
                           ▼
                     恢复PC
                           │
                           ▼
                   TaskB继续执行
```


---

## 五、临界区 vs 关中断

| 对比项 | 临界区 `taskENTER_CRITICAL()/EXIT` | 关中断 `taskDISABLE_INTERRUPTS` |
|---|---|---|
| 本质 | 关中断 + 调度器挂起锁（带**嵌套计数**） | 仅屏蔽中断 |
| 屏蔽范围 | 只屏蔽优先级低于 `configMAX_SYSCALL_INTERRUPT_PRIORITY` 的中断（SysTick/PendSV 被屏蔽→不能调度） | 同受 BASEPRI 控制范围 |
| 保护对象 | 任务间、任务与中断间共享的资源 | 任何需屏蔽中断的场景 |
| 使用位置 | 任务代码 | 任务或 ISR（ISR 用 `..._FROM_ISR` 版本） |
| 开销/时长 | 要求极短，禁止调用阻塞 API | 最快，适合保护几条指令 |
| 典型场景 | 修改共享链表、复合更新多个全局变量 | 操作硬件寄存器 |

重要细节：
- 临界区支持**嵌套**：ENTER 计数 +1，EXIT -1，减到 0 才真正开中断
- Cortex-M3/M4 通过 **BASEPRI 屏蔽中断而非 PRIMASK 硬关**，数值更小（优先级更高）的中断仍可响应，兼顾实时性
- 临界区内**禁止调用任何可能阻塞的 API**

区别总结：**关中断是手段，临界区是基于关中断封装的、带嵌套计数和调度器保护的代码区域；关中断更快更底层，临界区更适合保护共享数据。**

---

## 六、中断服务函数（ISR）中的操作限制

### 1. 必须用 FromISR 版本 API

```c
void USART_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(xSem, &xHigherPriorityTaskWoken);
    /* 或 xQueueSendFromISR / vTaskNotifyGiveFromISR */
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken); /* 唤醒了高优任务则触发切换 */
}
```

原因：普通版本可能阻塞等待，而中断不能阻塞；FromISR 不做阻塞判断、开销更小，通过出参告知是否需要任务切换。

### 2. 不能做的事

- ❌ 任何**带阻塞时间**的 API（不能 portMAX_DELAY）
- ❌ `vTaskDelay()`、`vTaskSuspend()` 等针对自身的操作
- ❌ 非 FromISR 的队列/信号量接口
- ❌ printf 等不可重入库函数、耗时长的动态内存分配

原则：ISR 只做"取数据 + 发通知"，复杂处理交给任务（上半部/下半部思想）。

### 3. 中断优先级配置陷阱（STM32 高频坑）

- 只有**抢占优先级数值 ≥ configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY（通常为 5）**的中断才能调用 FromISR API
- 抢占优先级 0~4 的超高优中断**绝不允许**调用任何 FreeRTOS API，否则内核数据结构损坏
- 这也是临界区用 BASEPRI 而不用 PRIMASK 的原因——给这类超高优中断留活路

### 4. 共享变量

ISR 与任务共享的全局标志加 `volatile`，最好改用队列/任务通知传递。

---


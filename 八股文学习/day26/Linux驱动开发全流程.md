# Linux 驱动开发全流程

## 〇、全流程路线图

```text
① 修改设备树 .dts（描述硬件）
        ↓  make dtbs 编译生成 .dtb
② 内核启动解析 DTB → 每个带 compatible 的节点生成一个 platform_device
        ↓  挂入 platform 总线的 device_list
③ 编写驱动 .c（platform_driver，声明 of_match_table）
        ↓  insmod 注册驱动，挂入 driver_list
④ 总线匹配：compatible 相等 → 回调 probe()
        ↓
⑤ probe(): ioremap / 申请中断 / 开时钟 / 注册字符设备
        ↓  class_create + device_create → 自动生成 /dev/xxx
⑥ 用户态 open/read/write/ioctl（file_operations）
        ↓
⑦ rmmod → exit() 反向清理
```

驱动的所有工作都发生在 **Kernel 阶段**（总线匹配自动 probe），用户态只是通过 `open/read/write` 与就绪设备交互：

```text
BootROM → SPL → U-Boot ──加载──> zImage + DTB ──> 内核自解压初始化
                                                  ├─ 解析 DTB（early 阶段）
                                                  ├─ of_platform_populate 生成设备
                                                  ├─ 驱动匹配 → probe()
                                                  └─ 挂根文件系统 → init(PID 1) → 应用
```

---

## 一、第一步：修改设备树 (Device Tree)

### 1. 设备树是什么、为什么要有它

- **作用**：把"板子上有啥硬件、参数是什么"从驱动代码中剥离出来，实现 **硬件描述与驱动逻辑分离**。一套内核 + 多个 .dtb 就能适配多块板子（不用每块板改一次内核源码重编译）。
- **三个后缀**：

| 后缀 | 角色 | 说明 |
| :--- | :--- | :--- |
| `.dts` | 板级源文件 | 一块板一个，描述板子外设 |
| `.dtsi` | SoC 公共源文件 | 芯片厂商写好（CPU、控制器、地址映射），被 `#include` |
| `.dtb` | 编译产物二进制 | 由 U-Boot 传给内核 |

源码位置：32 位 `arch/arm/boot/dts/`，64 位 `arch/arm64/boot/dts/<厂商>/`。

### 2. 操作节奏：改 dtsi 还是改 dts？

```text
SoC.dtsi（芯片厂商，一般不动）
   └── 包含：所有外设控制器节点（I2C、GPIO 控制器...，默认 status = "disabled"）
          ↓
板级 Board.dts（我们改这里）
   ├─ ① 引用控制器节点补属性：&i2c1 { status = "okay"; ... }
   ├─ ② 挂外设子节点：i2c1 下加传感器/触摸屏节点
   └─ ③ pinctrl 引脚复用（板子没在 dtsi 里配好时补）
```

- **常见修改场景**：使能某个外设（改 `status`）、给 I2C/SPI 总线挂新设备（加子节点）、改中断/引脚/时钟参数、添加自定义虚拟设备（驱动学习练手）。

### 3. 核心语法规则

```text
/dts-v1/;
/ {                              ← 根节点
    node-name@unit-address {     ← 节点名@寄存器首地址（reg 子节点的 key）
        属性 = 值;               ← string / cell(32位数,< >) / 引用
    };
};
```

- `#address-cells` / `#size-cells`：决定**子节点 reg 里地址和长度各占几个 cell**（如都是 1，则 `reg = <addr size>;`；64 位平台常用 2/2）。
- `label: node` + `&label` 引用：`&uart1` 即"往已有节点里追加属性"，等价于就地修改。
- `status`：`"okay"` 使能 / `"disabled"` 禁用。**不写默认使能**；被 disabled 的节点不会生成设备。

### 4. 添加一个自定义设备节点示例

```dts
/dts-v1/;

/ {
    model = "My Board";

    #address-cells = <1>;      /* reg 里地址占 1 个 cell */
    #size-cells  = <1>;        /* reg 里长度占 1 个 cell */

    /* —— 标准节点（内核自动用） —— */
    chosen {                   /* 存放运行时参数 */
        bootargs = "console=ttymxc0,115200 root=/dev/nfs rw nfsroot=192.168.1.100:/nfs/rootfs";
    };
    aliases {                  /* 给节点起稳定别名，影响编号 */
        serial0 = &uart1;
    };

    /* —— 标准外设使能：引用 SoC 已有节点，补属性 —— */
    &uart1 {
        pinctrl-names = "default";
        pinctrl-0 = <&pinctrl_uart1>;
        status = "okay";
    };

    /* —— 新增设备节点（挂在根下，实测常用练手模板） —— */
    mydev: mydev-node@20ac000 {
        compatible = "mycompany,mydev";                /* 驱动匹配的钥匙 */
        reg = <0x20ac000 0x100>;                       /* ① 寄存器物理地址 + 长度 */
        interrupts = <GIC_SPI 45 IRQ_TYPE_EDGE_RISING>;/* ② 共享外设中断 45 号，上升沿触发 */
        interrupt-parent = <&gic>;                     /* 挂在 GIC 上 */
        clocks = <&clks 100>;                          /* ③ 用的哪个时钟源 */
        clock-names = "periph";
        enable-gpios = <&gpio1 5 GPIO_ACTIVE_LOW>;     /* ④ GPIO 引脚 */
        baudrate   = <115200>;                         /* ⑤ 自定义属性(u32) */
        device-name = "mydev-demo";                    /* ⑥ 自定义属性(字符串) */
        pinctrl-names = "default";
        pinctrl-0 = <&pinctrl_mydev>;
        status = "okay";
    };
};
```

> **口诀**：compatible（身份）+ 资源类属性（reg/interrupts/clock/gpio）+ 自定义属性（任意）+ status（开关）。

### 5. 常用属性速查

| 属性 | 含义 | 示例 |
| :--- | :--- | :--- |
| `compatible` | 驱动匹配钥匙 | `"fsl,imx6ul-uart", "fsl,imx21-uart"` 可带 fallback 链 |
| `reg` | 物理地址/长度对 | `<0x020ac000 0x100>` |
| `interrupts` + `interrupt-parent` | 中断号与所属中断控制器 | `<GIC_SPI 45 IRQ_TYPE_EDGE_RISING>` |
| `clocks` / `clock-names` | 时钟引用 | `<&clks 100>` |
| `xxx-gpios` | GPIO 引脚 | `<&gpio1 5 GPIO_ACTIVE_LOW>` |
| `pinctrl-0/-names` | 引脚复用组 | `<&pinctrl_mydev>` |
| `status` | 开关 | `"okay"` / `"disabled"` |

### 6. 编译与部署

```bash
# 内核源码树内整体编译（推荐）
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- dtbs

# 单文件互转（调试利器）
dtc -I dts -O dtb -o my.dtb my.dts       # dts → dtb
dtc -I dtb -O dts my.dtb > check.dts     # dtb → dts（反编译检查）

# 部署：U-Boot tftp 加载 → bootz 指定 dtb 地址
tftp ${fdt_addr} my.dtb
bootz ${loadaddr} - ${fdt_addr}          # 内核 - ramdisk占位 - dtb

# 开机后验证（重要！）
ls /proc/device-tree/                    # 就是 dtb 的文件夹化视图
cat /proc/device-tree/mydev-node@20ac000/compatible
```

> 验证 compatible 出现 `\0` 结尾是正常的（内核把字符串按含 \0 的 blob 读出来）。

---

## 二、第二步：内核如何把 DTB 变成 platform_device

```text
start_kernel
   └─ setup_arch()
        └─ unflatten_device_tree()      ① 把 FDT(扁平二进制)展开成一棵 device_node 树(page 分配,运行期常驻)
   └─ 内核后期 initcall 阶段
        └─ of_platform_populate()       ② 遍历 device_node 树
             ├─ 节点含 compatible 且 status=okay → 分配 platform_device
             ├─ 以 compatible 为 key 拷贝 reg/irq 等资源到 platform_device->resource
             ├─ 遇到 compatible="simple-bus" 等总线节点 → 递归处理其子节点
             └─ platform_device_register() → 挂入 platform bus 的 device_list
```

**关键规则（面试点）**：
1. **只有带 `compatible` 属性的且 status 非 disabled 的节点**才会生成 platform_device；`chosen`/`aliases`/`memory`/根节点自身不会。
2. 生成设备**早于**驱动注册 → 后面 `insmod` 时驱动一注册，马上就能和设备对上号执行 probe。
3. `compatible` 含 fallback 链（`"厂商,设备"`）→ 驱动匹配表里任何一个命中即视为匹配成功，越靠前越具体。

---

## 三、第三步：总线匹配 (platform_match)

### 1. Bus-Device-Driver 三要素

- **Bus（platform 总线）**：维护 `device_list` 和 `driver_list`，"红娘"负责双向匹配。
- **Device（设备端）**：来自设备树，纯硬件描述（无逻辑）。
- **Driver（驱动端）**：写在 .c 里，纯逻辑（无硬件地址）。

### 2. 匹配优先级（4 层，逐级 fallback）

```c
// drivers/base/platform.c: platform_match()
1. driver_override 指定 → 强制绑定（调试用）
2. of_driver_match_device()      → of_match_table 里的 compatible（设备树模型，首选）
3. acpi_driver_match_device()    → ACPI（PC 平台）
4. pdev->id_table                → platform_device_id 表匹配 name（老式非 DT 板）
5. strcmp(pdev->name, drv->name) → 都没有 id_table 时的最后兜底
```

> 记忆：**of > acpi > id_table > name**。设备树模式下 compatible 命中即成功。

### 3. 驱动侧注册代码

```c
static const struct of_device_id my_match_table[] = {
    { .compatible = "mycompany,mydev" },   /* 对应 dts 里 compatible */
    { /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, my_match_table);   /* 用户态自动加载辅助 */

static const struct platform_device_id my_id_table[] = {
    { .name = "mydev" },   /* 老式兜底，配合 pdev->name 匹配 */
    { }
};

static struct platform_driver my_platform_drv = {
    .probe  = my_probe,
    .remove = my_remove,
    .driver = {
        .name           = "mydev",
        .of_match_table = my_match_table,
    },
    .id_table = my_id_table,
};
module_platform_driver(my_platform_drv);
/* 宏展开：module_init → platform_driver_register(&my_platform_drv)
          module_exit → platform_driver_unregister(...) */
```

### 4. 双向匹配 → probe 的触发时机

```text
设备先注册（内核启动时就绪）  →  insmod 驱动注册瞬间 → 遍历 device_list → 命中 → probe()
驱动先注册（内建内核里）     →  设备树节点生成 device 注册瞬间 → 遍历 driver_list → 命中 → probe()
```

- 匹配成功 → `driver_probe_device()` → 回调 `drv->probe(pdev)`。
- probe 返回负值 → 设备绑定失败，资源回滚；返回 0 → 绑定成功，`/sys/bus/platform/devices/xxx/driver` 出现 symlink。

---

## 四、第四步：probe() 里拿资源

设备树属性 → 驱动 API 对照表（背这个就够了）：

| 设备树属性 | 驱动端 API |
| :--- | :--- |
| `reg` | `devm_platform_ioremap_resource(pdev, 0)` *一步到位取+映射*；或 `platform_get_resource()` + `devm_ioremap_resource()` |
| `interrupts` | `platform_get_irq(pdev, 0)` + `devm_request_irq()` |
| 自定义 u32 | `of_property_read_u32(np, "baudrate", &val)` |
| 自定义 string | `of_property_read_string(np, "device-name", &str)` |
| 自定义 bool | `of_property_read_bool(np, "auto-start")` |
| `clocks` | `devm_clk_get(dev, "periph")` + `clk_prepare_enable()` |
| `xxx-gpios` | `of_get_named_gpio()` / `devm_gpiod_get()` |

### probe 完整示例

```c
struct mydev {
    struct cdev cdev;           /* 字符设备 */
    struct class *cls;
    dev_t devno;
    void __iomem *regs;         /* 寄存器虚拟地址 */
    int irq;
    spinlock_t lock;
    char kern_buf[128];
};
static struct mydev *gdev;      /* 简化：单设备用全局指针（多设备应挂在 pdev 或 file 里） */

static int my_probe(struct platform_device *pdev)
{
    struct device *dev = &pdev->dev;
    struct device_node *np = dev->of_node;
    u32 baud;
    int ret;

    gdev = devm_kzalloc(dev, sizeof(*gdev), GFP_KERNEL);

    /* ① reg → ioremap：不能直接解引用物理地址！必须先映射到内核虚拟地址 */
    gdev->regs = devm_platform_ioremap_resource(pdev, 0);
    if (IS_ERR(gdev->regs))
        return PTR_ERR(gdev->regs);

    /* ② interrupts → 申请中断 */
    gdev->irq = platform_get_irq(pdev, 0);
    if (gdev->irq < 0)
        return gdev->irq;
    ret = devm_request_irq(dev, gdev->irq, my_isr, 0, "mydev", gdev);

    /* ③ 自定义属性 */
    of_property_read_u32(np, "baudrate", &baud);
    /* ④ 时钟 */
    clk = devm_clk_get(dev, "periph");
    clk_prepare_enable(clk);

    /* ⑤ 注册字符设备（devm 家族：设备 remove 时自动释放，防泄漏） */
    ret = alloc_chrdev_region(&gdev->devno, 0, 1, "mydev");
    cdev_init(&gdev->cdev, &my_fops);
    gdev->cdev.owner = THIS_MODULE;
    cdev_add(&gdev->cdev, gdev->devno, 1);
    gdev->cls = class_create(CLASS_NAME);
    device_create(gdev->cls, NULL, gdev->devno, NULL, "mydev");

    dev_info(dev, "mydev probe ok\n");
    return 0;
}

static int my_remove(struct platform_device *pdev)
{
    device_destroy(gdev->cls, gdev->devno);
    class_destroy(gdev->cls);
    cdev_del(&gdev->cdev);
    unregister_chrdev_region(gdev->devno, 1);
    /* devm_ 申请的资源（ioremap/irq/clk）platform 框架自动释放 */
    return 0;
}
```

> **记忆点**：`整个现代驱动的关键套路 = probe 里只用 devm_xxx 申请资源 + remove 只做非 devm 的清理`。

---

## 五、字符设备核心数据结构

```text
【物理层面 / 全局唯一】
磁盘上的 /dev/mydev → struct inode (静态属性：设备号 i_rdev, 权限 i_mode)
     │
     └──> i_cdev ──► struct cdev (内核管理字符设备的结构体)

【打开层面 / 每次 open() 一个】
用户态 open() → struct file (动态上下文：偏移 f_pos, 私有指针 private_data)
     │
     └──> f_op ──────► struct file_operations (驱动函数集合：open/read/write/ioctl/release)
```

**重点区别（面试常考）**：
- `inode` = 物理文件节点，全系统对 `/dev/xxx` 只有 **1 个**。
- `file` = 打开的句柄，A/B/C 三进程同时打开就有 **3 个**。

## 六、file_operations 实现

```c
/* open: 通过 container_of 反推私有结构体 */
static int my_open(struct inode *inode, struct file *filp)
{
    struct mydev *dev = container_of(inode->i_cdev, struct mydev, cdev);
    filp->private_data = dev;                 /* 后续 read/write 直接取 */
    return 0;
}

/* read: 内核 → 用户 必须用 copy_to_user，绝不能直接 memcpy（用户指针不可信） */
static ssize_t my_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
    struct mydev *dev = filp->private_data;
    if (copy_to_user(buf, dev->kern_buf, count))
        return -EFAULT;
    return count;
}

/* write: 用户 → 内核 */
static ssize_t my_write(struct file *filp, const char __user *buf, size_t count, loff_t *ppos)
{
    struct mydev *dev = filp->private_data;
    if (copy_from_user(dev->kern_buf, buf, count))
        return -EFAULT;
    writel(0x1, dev->regs + REG_CMD);         /* 触发硬件动作 */
    return count;
}

static int my_release(struct inode *inode, struct file *filp) { return 0; }

static const struct file_operations my_fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .read    = my_read,
    .write   = my_write,
    .release = my_release,
};
```

> `class_create` + `device_create` 会触发 uevent，**udev 自动生成 /dev 节点**，无需手动 mknod。

---

## 七、面试真题：open() 后的内核执行流

```text
用户态 syscall(open)
   │
   ▼ VFS: path_lookup → 拿到 inode
   ├─ 检查 S_ISCHR(inode->i_mode) 确认字符设备
   ├─ 分配 struct file，file->f_op = def_chr_fops (默认占位符)
   │
   ▼ chrdev_open()
   ├─ 从 inode->i_rdev 提取 (主, 次) 设备号
   ├─ 查 cdev_map 哈希表 → 找到注册的 struct cdev
   ├─ ★ 热替换：file->f_op = cdev->ops  (指向驱动自己的 fops)
   └─ file->f_op->open() → 真正进入驱动的 my_open()
```

> 后续 `read/write` 直接走 `file->f_op->xxx`，不再查表，性能高。

---

## 八、中断处理规范

### 1. 顶半部 (HardIRQ)
- **上下文**：中断上下文，**不可睡眠**（没有 task_struct，调度器找不到它）。
- **职责**：最快最紧迫 → 读状态、清标志、ack、唤醒底半部。
- **工具**：`request_irq()` / `devm_request_threaded_irq()`。

### 2. 底半部选型

| 机制 | 上下文 | 能否休眠 | 场景 |
| :--- | :--- | :--- | :--- |
| SoftIRQ | 中断上下文 | ❌ | 网络/定时器（性能极致，防重入） |
| Tasklet | 中断上下文 | ❌ | 轻量延迟任务 |
| Workqueue | 进程上下文 (kworker) | ✅ | 耗时长、可能睡眠的操作 |
| Threaded IRQ | 独立内核线程 | ✅ | **现代驱动首选** |

### 3. 禁忌清单
1. 中断上下文不能 `msleep` / `mutex_lock`（会触发调度，但中断没有 task_struct → 死锁）。
2. 不能 `GFP_KERNEL` 分配（要用 `GFP_ATOMIC` 防缺页睡眠）。
3. 不能 `copy_to_user`（用户指针不可在中断上下文解引用）。

---

## 九、编译、部署、调试

### 1. Makefile（外置模块）

```makefile
obj-m := my_driver.o

KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	make -C $(KDIR) M=$(PWD) ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules

clean:
	make -C $(KDIR) M=$(PWD) clean
```

### 2. 板端操作

```bash
insmod my_driver.ko       # 加载（需指定路径）
modprobe my_driver        # 按依赖+路径搜索，自动处理依赖
lsmod | grep my_driver    # 查看加载
cat /proc/devices         # 看设备号
ls -l /dev/mydev          # 节点是否生成
dmesg | tail -20          # probe 打印 / ioremap 地址 / irq
ls /proc/device-tree/     # 设备树节点视图
ls /sys/bus/platform/devices/   # platform 设备列表(带地址命名)
rmmod my_driver           # 卸载（有进程 open 着会报 busy）
```

### 3. 出问题排查顺序
1. `dmesg` 没打 probe → 看 `/sys/bus/platform/devices/` 有没有你的节点（没有=设备树没写得 Bye，没生成 device）。
2. 节点在但没绑定 → 比对 compatible 字符串是否一字不差（中间有空格/大小写）。
3. probe 报错 → 看返回值对应的 errno。

---

## 十、高频追问速答

- **设备树的作用？** 硬件描述与驱动分离，一内核多板适配，重点："compatible 拉线"。
- **compatible 命名规范？** `"厂商,设备"`，内核到 `Documentation/devicetree/bindings/` 找绑定文档。
- **匹配优先级？** of > acpi > id_table > name。
- **为什么 reg 的内容在驱动里要 ioremap？** 设备树给的是物理地址（MMIO），内核空间不能直接访问，必须经 `ioremap` 建立虚拟映射，访问用 `readl/writel`。
- **devm_ 家族好处？** 资源随设备生命周期自动释放，防 remove/失败回滚遗漏泄漏。
- **copy_to_user 为什么不能换 memcpy？** 用户指针未经验证，需要 `access_ok` + 缺页处理，异常时返回 EFAULT。
- **insmod vs modprobe？** modprobe 走 depmod 数据库自动加载依赖。
- **主/次设备号分工？** 主号定位 cdev，"次号"由驱动解释（区分同类设备实例），open 时通过 `inode->i_rdev` 传入。

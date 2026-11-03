
## 一、Linux 驱动介入的启动链环境

Linux 驱动不是孤立运行的，它嵌入在完整的 **Boot → Kernel → Userspace** 启动链路中：

```text
+---------------------------------------------------------+
| 1. BootROM (固化引导 Stage 0)                            |
| 硬件上电 → 检测引脚 → 将 SPL 加载到片内 SRAM                 |
+--------------------------+------------------------------+
                           ↓
+---------------------------------------------------------+
| 2. SPL (二级引导 Stage 1)                                |
| 初始化 DDR 控制器 → 将完整版 U-Boot 搬入外部内存             |
+--------------------------+------------------------------+
                           ↓
+---------------------------------------------------------+
| 3. U-Boot (通用引导 Loader)                              |
| 初始化外设 → 加载 zImage/DTB → 组装 bootargs → 跳转内核     |
+--------------------------+------------------------------+
                           ↓
+---------------------------------------------------------+
| 4. Linux Kernel 初始化                                   |
| 解压自举 → 解析 DTB(设备树) → 初始化 MMU/调度/中断           |
| → 【总线扫描】匹配设备树节点与驱动 → 执行 probe()             |
| → 挂载根文件系统 rootfs                                   |
+--------------------------+------------------------------+
                           ↓
+---------------------------------------------------------+
| 5. Init 进程 (PID 1)                                     |
| /sbin/init → 拉起应用层 → open("/dev/xxx") 交互            |
+---------------------------------------------------------+
```

> **核心结论**：驱动是在 **Kernel 阶段通过总线匹配 Device Tree** 自动挂载的。用户态只是通过 `open/read/write` 与已就绪的设备进行数据交互。

---

## 二、现代驱动模型：Platform Bus + Device Tree

### 1. 三要素架构 (Bus-Device-Driver)
* **Bus (平台总线)**：维护 `device_list` 和 `driver_list`，充当红娘负责匹配。
* **Device (设备端)**：纯硬件描述（寄存器地址、中断号、引脚配置等），写在 `.dts` (设备树) 中。
* **Driver (驱动端)**：实现行为逻辑（探测函数、中断响应、文件操作等）。

### 2. 匹配机制
```c
// 1. 驱动定义兼容字符串表
static const struct of_device_id my_match_table[] = {
    { .compatible = "mycompany,my-driver", },
    {},
};
MODULE_DEVICE_TABLE(of, my_match_table);

// 2. 绑定到 platform_driver
static struct platform_driver my_platform_drv = {
    .probe  = my_probe,
    .driver = {
        .name           = "my_driver_name",
        .of_match_table = my_match_table,
    },
};
module_platform_driver(my_platform_drv);
```
*当内核解析设备树发现 `compatible = "mycompany,my-driver"` 时，自动调用 `my_probe()`。*

---

## 三、四大核心数据结构（驱动的灵魂）

理解这四个结构体是手写驱动的基础，它们的关联关系如下：

```text
【物理层面 / 全局唯一】
磁盘上的 /dev/my_dev → struct inode (记录静态属性：设备号 i_rdev, 权限 i_mode)
     │
     └──-> i_cdev ──► struct cdev (内核管理字符设备的核心结构体)

【打开层面 / 每个 open() 产生一个实例】
用户态 open() → struct file (记录动态上下文：当前读写偏移 pos, 私有指针 private_data)
     │
     └──-> f_op ──────► struct file_operations (你的驱动函数集合：open/read/write/ioctl/release)
          │
          └──-> drv_funcs(...)
```

**重点区别：**
* `struct inode` 对应 **物理文件节点**。全系统对同一个 `/dev/xxx` 只有 **唯一一个 inode**。
* `struct file` 对应 **打开的文件句柄**。同一个设备被 A/B/C 三个进程打开，就会产生 **3 个独立的 file 结构体**。

---

## 四、字符设备驱动开发完整生命周期与代码骨架

### 1. 模块加载期 (`module_init`) — “建档落户”
```c
static int __init my_driver_init(void)
{
    // ① 注册字符设备 cdev (动态申请主设备号)
    alloc_chrdev_region(&dev_no, 0, 1, DEVICE_NAME);
    cdev_init(&my_cdev, &fops);
    my_cdev.owner = THIS_MODULE;
    cdev_add(&my_cdev, dev_no, 1);

    // ② 创建 sysfs/class 信息，触发 udev 自动生成 /dev 节点
    my_class = class_create(CLASS_NAME);
    device_create(my_class, NULL, dev_no, NULL, DEVICE_NAME);

    // ③ 硬件资源初始化 (必须在最后或独立步骤完成)
    regs = ioremap(PHY_ADDR, REG_SIZE); // 建立虚拟地址映射
    
    return 0;
}
```

### 2. 运行交互期 (`file_operations`) — “收发指令”
```c
// 1. open: 建立连接并挂钩私有数据
static int my_open(struct inode *inode, struct file *filp)
{
    // container_of 宏精髓：通过成员指针反推父结构体基地址
    struct my_dev_t *dev = container_of(inode->i_cdev, struct my_dev_t, cdev);
    filp->private_data = dev;
    return 0;
}

// 2. read: 内核空间 -> 用户空间
static ssize_t my_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
    struct my_dev_t *dev = filp->private_data;
    // 必须用 copy_to_user，绝对不能直接 memcpy！
    if (copy_to_user(buf, dev->kernel_buf, count))
        return -EFAULT;
    return count;
}

// 3. write: 用户空间 -> 内核空间
static ssize_t my_write(struct file *filp, const char __user *buf, size_t count, loff_t *ppos)
{
    struct my_dev_t *dev = filp->private_data;
    // 同样受限于地址空间隔离，使用 copy_from_user
    if (copy_from_user(dev->kernel_buf, buf, count))
        return -EFAULT;
    dev->update_hw(); // 写入后触发硬件动作
    return count;
}

// 4. release: 关闭断开
static int my_release(struct inode *inode, struct file *filp) { return 0; }

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .read    = my_read,
    .write   = my_write,
    .release = my_release,
};
```

### 3. 模块卸载期 (`module_exit`) — “严格逆序清理”
```c
static void __exit my_driver_exit(void)
{
    // ⚠️ 必须严格反向执行！先清理上层依赖再释放底层资源
    iounmap(regs);                // 4. 取消硬件映射
    device_destroy(my_class, dev_no); // 3. 销毁设备节点
    class_destroy(my_class);      // 2. 销毁类
    cdev_del(&my_cdev);           // 1. 注销字符设备
    unregister_chrdev_region(dev_no, 1);
}
```

---

## 五、经典面试真题：`open()` 后的内核执行流

> **题目**：当用户态执行 `open("/dev/my_char_dev", O_RDWR)`，内核是如何一步不落地找到并调用你的 `my_open()` 函数的？

```text
用户态 syscall(open)
   │
   ▼ sys_open (VFS 层)
   ├─ 解析路径 "/dev/..." 找到对应的 inode 结构体
   ├─ 检查 inode->i_mode == S_ISCHR (确认是字符设备)
   │
   ▼ VFS 分配 struct file
   └─ 初始化 file->f_op = def_chr_fops (默认字符设备操作集)
   
   │ 准备调用 file->f_op->open()
   ▼
chrdev_open(inode, file) 
   ├─ 从 inode->i_rdev 提取主次设备号
   ├─ 查内核哈希表 cdev_map → 锁定对应的 struct cdev
   ├─ 替换操作接口：file->f_op = cdev->ops; (关键！指向你的驱动 fops)
   └─ 调用 file->f_op->open(inode, file) → 真正进入你的 my_open()
```
*后续进程若再次 `read/write`，直接走 `file->f_op` 指向的回调，跳过查找过程，性能极高。*

---

## 六、中断处理规范（驱动必备硬技能）

硬件产生中断，CPU 暂停当前任务去处理。**为保实时性，采用“顶半部+底半部”机制。**

### 1. 顶半部 (Top Half / HardIRQ)
* **运行环境**：中断上下文 (关本地中断)，绝对不可睡眠！
* **职责**：仅做最快最紧急的事 —— **读状态、清标志位、唤醒底半部**。
* **工具**：`request_irq()` / `devm_request_threaded_irq()`。

### 2. 底半部 (Bottom Half) 选型对比
| 机制 | 运行上下文 | 能否休眠/阻塞 | 适用场景 |
| :--- | :--- | :--- | :--- |
| **SoftIRQ** | 中断上下文 | ❌ 绝不能 | 网络收包、软定时器 (性能极致，但要防重入) |
| **Tasklet** | 中断上下文 | ❌ 绝不能 | 传统的块存储/网卡驱动轻量级延迟任务 |
| **Workqueue** | 进程上下文 (kworker线程) | ✅ 可以 (允许 mutex_lock/wait_event) | 耗时较长、可能引起内存置换的批量数据搬运 |
| **Threaded IRQ** | 独立内核线程 (进程上下文) | ✅ 可以 | 现代驱动首选方案！(`request_threaded_irq`) |

### 3. 核心禁忌清单 (写驱动踩雷区)
1. **中断上下文中不能调用 `msleep()`、`mutex_lock()`**（会触发 `schedule()` 让出 CPU，但中断没有独立的 `task_struct`，调度器找不到它，必死锁）。
2. **不能使用 `GFP_KERNEL` 分配内存**（应使用 `GFP_ATOMIC`，防止缺页异常引发睡眠）。
3. **绝不允许解引用用户空间指针**（即不可在中断里用 `copy_to_user`）。

---

## 七、驱动编译与部署调试命令

### 1. 编译 Makefile
```makefile
obj-m := my_driver.o

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
```

### 2. 常用操作命令
```bash
# 编译出 .ko 内核模块文件

# 安装模块 (insmod 需指定路径，modprobe 会搜索 depmod 数据库)
sudo insmod my_driver.ko 
# 或使用 sudo modprobe my_driver

# 查看模块是否加载成功
lsmod | grep my_driver

# 验证设备号和设备节点生成
cat /proc/devices
ls -l /dev/

# 硬件寄存器映射与中断号查询 (分析内核打印)
dmesg | tail -n 20

# 卸载模块 (确保没有任何应用程序正在打开该设备，否则会报 Busy 失败)
sudo rmmod my_driver
```

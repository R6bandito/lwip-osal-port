# lwip-osal-port

一套基于轻量 OSAL 的 lwIP 跨 OS 移植中间件。

平时做嵌入式项目，换一个 RTOS（比如 RT-Thread 换 FreeRTOS 或 ThreadX）就得重新写一遍 lwIP 的 `sys_arch.c`。这个仓库把 lwIP 的 `sys_arch` 统一架在了 `mw_osal.h` 上，以后换 OS 只需要实现一份对应的 OSAL 适配文件，`lwip_port/` 里的代码不用动；同时附带一套在真机上跑通的 STM32F407 + YT8512C 寄存器级网卡驱动示例。

## 目录结构

```text
lwip-osal-port/
├── include/
│   ├── mw_types.h                  # 基础错误码定义
│   └── mw_osal.h                   # 统一的 OS 抽象接口（线程/互斥锁/信号量/消息队列/临界区/时钟）
├── lwip_port/
│   ├── lwipopts.h.example          # lwIP 2.1.x 参考配置模板
│   ├── sys_arch.c                  # 基于 mw_osal.h 实现的 lwIP sys_arch
│   └── arch/
│       ├── cc.h                    # ARM-GCC 小端配置与 packed 宏
│       └── sys_arch.h              # lwIP 系统对象类型定义
├── adapters/
│   ├── stub/
│   │   └── port_osal_stub.c        # 空实现占位模板（带 #error 提示，接入新 OS 从这里改）
│   └── rtthread_nano/
│       └── rtt_osal.c              # RT-Thread Nano 适配实现
└── netif_drivers/
    └── stm32f407_yt8512c/          # STM32F407 + YT8512C 网卡驱动（已真机 Ping 实测通过）
        ├── eth_driver.h            # RMII 引脚、Scatter-Gather 段表与底层接口
        ├── eth_driver.c            # 寄存器级 MDIO/MAC/DMA 收发（零中转缓冲，省 3KB RAM）
        ├── ethernetif.h
        └── ethernetif.c            # 基于 mw_osal.h 与 eth_driver 的 lwIP netif 桥接层
```

## 怎么用

1. 把 `include/` 和 `lwip_port/` 加入工程的头文件搜索路径，将 `lwip_port/sys_arch.c` 加入编译。
2. 复制一份 `lwip_port/lwipopts.h.example` 重命名为 `lwipopts.h`，按自己板子的 RAM 大小调整 `MEM_SIZE`、`PBUF_POOL_SIZE` 等参数。
3. 选择底层 OS 适配文件加入编译：
   - 如果用 **RT-Thread Nano**：直接编译 `adapters/rtthread_nano/rtt_osal.c`（记得在 `rtconfig.h` 中打开 `RT_USING_SEMAPHORE`、`RT_USING_MUTEX`、`RT_USING_MESSAGEQUEUE`、`RT_USING_HEAP`）。
   - 如果用 **其他 RTOS（FreeRTOS / ThreadX / Zephyr 等）**：拷贝 `adapters/stub/port_osal_stub.c`，按目标 OS 的 API 填完里面的空实现，删掉顶部的 `#error` 即可。
4. 接入网卡驱动：
   - 如果是 **STM32F407 + YT8512C（RMII）**：可直接将 `netif_drivers/stm32f407_yt8512c/` 加入编译，按原理图核对 `eth_driver.h` 中的引脚宏即可使用（注意将 DMA 描述符与缓冲放在主 SRAM，不要放进 CCM RAM）。
   - 其他芯片/PHY：参照 `ethernetif.c` 对接你自己的 MAC/PHY 底层收发接口。

## 几点说明

- 已在 **STM32F407 + YT8512C + RT-Thread Nano + lwIP 2.1.3 + ARM-GCC** 上完成真机 ARP / ICMP Ping 实测验证；其他编译器（如 AC6/IAR）只需按需微调 `lwip_port/arch/cc.h` 中的 `PACK_STRUCT_*` 宏。
- `netif_drivers/stm32f407_yt8512c/` 中的 `eth_driver.c` 不包含任何 lwIP 头文件，通过 `eth_buf_seg_t` 分散段数组直接与 `pbuf` 链表对接，省去收发两侧 3KB 中转缓冲。

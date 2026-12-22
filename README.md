# CH559sdccUSBHost — USB Host ↔ UART1 双向透传桥

基于 atc1441 的 CH559 SDCC USB Host 工程改造。原来只支持 HID 键鼠、把事件打成 `0xFE` 协议帧从 UART0 输出；现在改为 **USB 转串口设备 ↔ UART1 全双工透明桥**。

## 功能

| 项 | 规格 |
|---|---|
| UART 侧 | **UART1**，**115200 8N1**，无流控，RXD1=P2.6 / TXD1=P2.7 |
| USB 侧 | CH559 USB Host，Full-Speed，自动枚举 + 自动识别芯片 |
| 支持芯片 | **CH340 / CH340K / CH341 / CH330**（WCH vendor 协议）<br>**CH343 / CH342 / CH910x**（CDC-ACM）<br>**FT232 / FT232R / FT-X**（FTDI vendor 协议）<br>**CP2102 / CP2102N / CP2103/4/5/8**（Silicon Labs AN571，PID 白名单 + IFC_ENABLE）<br>**标准 CDC ACM** |
| 设备端串口 | 自动设成 115200 8N1，DTR/RTS 拉起 |
| 数据 | USB bulk IN → UART1 TX；UART1 RX → USB bulk OUT，**原始字节，无任何封包** |
| 异步模型 | **UART1 中断后台 + 协作式非阻塞状态机前台**（非 RTOS）；双无锁环形缓冲 256B/128B，上行优先 + 配额 + 背压，面向 Grbl 的 `ok` 流控不丢字节 |

> 115200 下一个字节仅 86.8 µs、RX FIFO 只有 8 字节（≈0.69 ms 溢出）。所以 UART1 RX/TX 由中断直接搬进/搬出软件 ring，主循环的每个步骤都有界、绝不等待 UART FIFO；USB 枚举节流到 1/32 循环。详见 `USB_UART_BRIDGE.md` 第 2 节。

插入设备后自动完成：`GET_DESCRIPTOR` → `SET_ADDRESS` → `SET_CONFIGURATION` → 解析 bulk IN/OUT 端点 → 按芯片发 line coding / modem 控制请求 → 进入透传。拔掉自动清空状态。

## 硬件连接

```
CH559              外部 MCU / 串口
------------------------------------
P2.7 (TXD1)   -->  RX
P2.6 (RXD1)   <--  TX
GND           ---   GND
USB D+/D-     ---   USB-A 母座（接 CH340/CH343/FT232 等）
```

> 电平 3.3V；P4.6 拉低仍可进入 bootloader（`runBootloader()` 保留）。

## 编译

Windows（仓库自带 SDCC，无需额外安装）：

```
compile.bat
```

会自动编译、链接、生成 `CH559USB.hex` / `CH559USB.bin`，并调用 `chflasher.exe` 烧录（需要 Zadig 装 libusb-win32 驱动）。

Linux / macOS（SDCC >= 4.0）：

```
make
```

产物：`CH559USB.hex`、`CH559USB.bin`。已用 SDCC 4.2.0 验证通过，代码 12012 B，XRAM 1851/2048 字节（剩 197 B）。`make clean` 不会删除源文件。

> 构建注意：UART1 的 ISR 入口刻意放在 `main.c` —— SDCC 4.2 只在含 `main()` 的编译单元生成完整中断向量表，若把 `__interrupt(10)` 放进单独编译的模块，`0x0053` 向量会是空 `reti`（甚至指向普通代码），中断不生效。

## 模拟验证

`sim/` 用 gcc 把工程里的**真实** `cdc_bridge.c`（原样）和 `uart.c`（仅 7 处 SFR 访问替换为桩）编译成 native 程序，配一个按 AN571 / Linux `cp210x.c` 建模的虚拟 CP2102 设备：

```
cd sim && make clean && make run
# 断言 44 项，失败 0 项 -> ALL PASS
```

覆盖：5 条配置请求逐字段核对、未发 `IFC_ENABLE` 时 bulk 全 NAK、556B 下行 + 466B 上行的双向逐字节环回、注入 NAK 的无损重试、上行优先/防饥饿/背压、VID/PID 白名单回归。详见 `CP2102_驱动模拟验证报告.md` 与 `USB_UART_BRIDGE.md` 第 9 节。

## 与原版的差异

| 文件 | 改动 |
|---|---|
| `uart.c` / `uart.h` | UART0/协议帧输出 → **UART1 中断驱动 + 双无锁 ring（up 256B / dn 128B）+ FIFO 字节层**；旧 `sendProtocolMSG` 等改为空实现 |
| `cdc_bridge.c` / `.h` | **新增**：芯片识别（含 CP2102 PID 白名单）、各厂商 line coding、`cp2102Init()`（IFC_ENABLE/PURGE/SET_BAUDRATE/SET_LINE_CTL/SET_MHS）、`cdcScratch[64]`、协作式调度（上行优先/配额/背压/无损重试） |
| `USBHost.c` | 修复控制 OUT 数据阶段（原来没把数据拷进 TxBuffer，且有 `SET_PORT` hack）；新增通用控制/批量传输 API；描述符解析收集 bulk 端点；枚举末尾配置 CDC |
| `USBHost.h` | 暴露通用传输 API |
| `main.c` | **UART1 ISR 入口**（保证 SDCC 生成 `0x0053` 向量）；初始化后主循环 `cdcBridgePoll()` 优先 + 枚举 1/32 节流 |
| `compile.bat` / `Makefile` | 加入 `cdc_bridge.c` |
| `sim/` | **新增**：CP2102 虚拟设备 + 真实固件逻辑的 native 模拟器，6 组场景 / 44 项断言，`make run` 一键运行 |

原工程的 HID 枚举代码保留但 `pollHIDdevice()` 不再调用；协议帧函数全部置空，避免污染透传数据流。`ArdionoHostToSerial/` 与 `USBhostDisplayDemo/` 是旧协议帧的配套示例，本模式不适用。

## 已知限制 / 待真机验证

- 一次只接一个串口设备（CH559 两个 root hub 端口共享同一主机控制器，桥状态为单份）。
- UART1 实际 115384.6 bps（除数 52，误差 0.16%，在 ±2% 容差内）；FT232/CDC 端 115200 同理。
- CP2102 的 AN205 离散分频：Linux 会把 115200 映射成 117028；本固件默认直接发 115200 由设备自行映射，若真机误差偏大可置 `CP2102_AN205_COMPAT=1`（详见 `USB_UART_BRIDGE.md` 第 3 节）。
- 无硬件流控；靠 256B/128B 双 ring + 水位背压吸收突发，正常 Grbl 流量足够；诊断计数器 `uart1GetOverflow()` / `uart1GetLineErr()` 可查是否发生溢出或帧错误。
- USB 侧事务仍为寄存器轮询（有界），UART 侧为中断；USB 断开/重枚举期间不做透传，但 UART RX 仍进 ring。
- 一次 ISR 只处理一个 FIFO 深度（8 字节）；`bIER_THR_EMPTY` 按需开关以避免中断风暴。
- 各芯片 vendor 请求序列按 WCH / FTDI / Silicon Labs 官方驱动实现，**尚未在真机上验证**，建议先接 CH340 与 CH343 各测一次双向环回。

## 历史资料

原项目说明视频：[YouTube](https://www.youtube.com/watch?v=Th88RiSmj2w)；`chflasher.exe` 可直接烧录 bin（需 Zadig 装 libusb-win32 驱动）。详见 `USB_UART_BRIDGE.md` 了解协议细节与改动清单。

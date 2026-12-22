# USB ↔ UART1 桥改造技术说明

针对 `JoeHo8051/CH559sdccUSBHost`（atc1441 原始工程）的改造记录。目标：UART1 @ 115200、USB Host 驱动 CH340/CH341/CH343/FT232/CDC、双向透明传输，**面向 Grbl 设备控制场景不丢字节**。

## 1. 架构

```
                     CH559 (48MHz, SDCC large model, 单线程)
  ┌──────────────────────────────────────────────────────────────────┐
  │  BACKGROUND: UART1 ISR (main.c 入口 -> uart.c uart1ISRPoll)       │
  │    RX FIFO -> upRing[256]   /   dnRing[128] -> TX FIFO            │
  │    高优先级 IP_EX.bIP_UART1，无 USB 操作、无阻塞、无函数调用        │
  ├──────────────────────────────────────────────────────────────────┤
  │  FOREGROUND: main loop (协作式非阻塞状态机)                        │
  │    cdcBridgePoll()  <- 有界步骤，上行优先 + 配额 + 背压             │
  │    checkRootHubConnections()  <- 1/32 循环节流                     │
  ├────────────────────────┬─────────────────────────────────────────┤
  │  USBHost.c (原有底层)   │  cdc_bridge.c (新增)                     │
  │   hostTransfer()        │   芯片识别 / line coding                  │
  │   hostCtrlTransfer()    │   cdcScratch[64] / cdcBridgePoll()       │
  │   usbHostCtrlRequest() *│                                          │
  │   usbHostBulkTransfer()*│  uart.c: 双 ring + 中断 FIFO 字节层       │
  └────────────┬───────────┴──────────────┬───────────────────────────┘
               │ USB bulk IN/OUT          │ UART1 TX/RX (P2.7/P2.6)
        USB 转串口设备              Grbl 控制器 / 外部 MCU
        (CH340/CH343/FT232…)        115200 8N1
```
`*` 为新增通用传输 API，放在 USBHost.c 里是因为 `RxBuffer`/`TxBuffer` 是 `__at()` 绝对定位的 DMA 缓冲区，由它独占最安全。

**数据流**：
- `USB bulk IN` → `cdcScratch` → **`uart1DnPut()` 入 dnRing** → UART1 TX 中断逐批写 FIFO（FT232 跳过前 2 字节状态）
- UART1 RX 中断 → **upRing** → `uart1UpPeek()` → `usbHostBulkTransfer(OUT)` → **成功后** `uart1UpConsume()`

DATA0/DATA1 toggle 只在传输成功时翻转。

## 2. 异步模型：为什么必须改成「中断后台 + 协作式前台」

CH559 是 8051 单线程、无 RTOS。全双工 115200 下**一个字节 86.8 µs，RX FIFO 只有 8 字节 ≈ 0.69 ms 就溢出**。原轮询实现有 4 个会真实丢字节的缺口：

| # | 缺口 | 后果 |
|---|---|---|
| 1 | `cdcBridgePoll()` 每轮开头才轮询一次 RX FIFO | `hostTransfer()` 最长 200 µs 忙等、枚举毫秒级延时，硬件 FIFO 先溢出，**软件 ring 救不了** |
| 2 | `uart1TxBytes()` 等 `bLSR_T_FIFO_EMP` 逐字节写 | 64 字节 ≈ **5.6 ms 纯阻塞**，期间完全不收 RX，也不跑上行 |
| 3 | `ringPut()` 满即静默 `return` | 128 字节 ring 无水位、无背压、无告警，丢数据无痕 |
| 4 | 固定「先 IN 后 OUT」+ IN 数据直接打 UART | 下行连续时上行 `ok` / 状态报告饥饿；**Grbl 的 `ok` 是上位机 `pendingOk` 流控凭据，收不到就停发 G-code，双向一起死锁** |

**采用的模式**（不是多线程，也不引入 RTOS）：

- **后台 = UART1 中断**：唯一真正异步的部分。ISR 只做 FIFO ↔ ring 的字节搬运，无 `lcall`、无 USB 操作、无等待；FIFO 触发阈值设为 **1 字节**（中断约 87 µs 一次，48MHz 下几 µs 开销）。
- **前台 = 协作式非阻塞状态机**：每个 `cdcBridgePoll()` 最多 2 次 bulk OUT + 1 次 bulk IN + 1 次 ring 拷贝，**任何一步都不等 UART TX FIFO**。USB Host 事务仍是寄存器轮询，但不持有长临界区。
- **无锁单生产者/单消费者 ring**：索引是 `unsigned char`，8051 的 `MOVX` 单字节访问天然原子，数据路径**不需要关中断**；仅 `uart1TxKick()` 里对 `SER1_IER` 的读-改-写短暂 `EA=0`。

### 调度策略（Grbl 特化）

| 策略 | 实现 | 保护的量 |
|---|---|---|
| **上行优先** | `upRing → bulk OUT` 排在最前 | `ok` / `error:n` / `<...>` / `[JOBSTATE:...]` 断点查询回应；这些是上位机唯一的发送凭据 |
| **高水位加权配额** | `up >= 192` 时 OUT 配额 1→2 | 拥塞时先泄洪，避免上行 ring 溢出 |
| **下行背压** | `uart1DnFree() >= 65` 才允许一次 64B IN | 一次 IN 永远能整包入队，**绝不丢剩余字节** |
| **拥塞抑制 + 防饥饿** | 上行高水位时跳过 IN，连续 16 轮强制放行一次 | 不让 G-code 下行被长期饿死 |
| **无损重试** | `UpPeek` 只拷贝不推进 tail，bulk OUT 成功后才 `Consume` | NAK/STALL/超时原样重发，无 tail 回滚竞态 |
| **枚举节流** | `checkRootHubConnections()` 每 32 轮一次 | 枚举的毫秒级延时不独占前台 |

> 注：Grbl 协议自身已有 `pendingOk` 流控，桥**不需要解析 G-code、不做仿真、不改字节**，只要保证 `ok` 不丢、不过度延迟，闭环就成立。这也与掉电续雕规格中「上位机只依附录 A 数语句号、从 RESUME 行开始送」的要求兼容。

### SDCC 中断向量坑（已修）

SDCC 4.2 (mcs51) **只在含 `main()` 的编译单元生成完整中断向量表**（一串 `reti` + `.ds 7`），并只为它能看到的 ISR 填 `LJMP`。把 `__interrupt(INT_NO_UART1)` 写在单独编译的 `uart.c` 里，`0x0053` 处会是普通 CSEG 代码，中断一触发就跑飞。

因此 **ISR 入口放在 `main.c`**，仅一行 `lcall _uart1ISRPoll`；处理主体在 `uart.c`。已核对产物 `0x0053: 02 00 BD` → `LJMP 0x00BD`（`_uart1ISR` 地址），其余向量为 `reti`。

## 3. 芯片协议（按 VID/PID + 接口类自动分派）

| 芯片 | VID/PID | 类 | 关键控制请求 |
|---|---|---|---|
| CH340 / CH340K / CH341 / CH330 | `1A86:7523 / 7522 / 5523 / E523`，`4348:5523` | 0xFF | `0x40,0xA1` SERIAL_INIT；`0x40,0x9A` WRITE_REG；`0x40,0xA4` MODEM_CTRL |
| CH343 / CH342 / CH910x | `1A86:55D3` 等 | CDC-ACM | 标准 `0x21,0x20` SET_LINE_CODING + `0x21,0x22` |
| FT232 / FT-X | `0403:*` | 0xFF | `0x40,0x00` SIO_RESET、`0x03` 波特率、`0x04` 数据格式、`0x01` modem |
| **CP2102 / CP2102N / CP2103/4/5/8** | `10C4:EA60/EA61/EA63/EA70/EA71/EA7A/EA7B`；重标 VID `11CA:0212`、`1901:019x`、`2626:EA60` | 0xFF | `0x41,0x00` IFC_ENABLE → `0x12` PURGE_ALL → `0x1E` SET_BAUDRATE(LE32) → `0x03` SET_LINE_CTL `0x0800` → `0x07` SET_MHS `0x0303` |
| 其它 | — | 0x02 / 0x0A | 标准 CDC ACM |

**CH340/CH341 115200 的具体字段**（来自 WCH `ch341ser_linux` V1.9 `ch341_get()`）：
- `ch341_get(115200)` → factor=`0xCC`，divisor=`3`
- `wValue = 0xC39C`（reg_count `0x9C` | 8N1 LCR `0xC3`<<8），`wIndex = 0xCC83`（`0x80|divisor` | factor<<8）
- 发 `CMD_C1 (0xA1)` 一条同时设波特率+格式，再补 `CMD_W (0x9A)` `wValue=0x1312` 同 `wIndex`（兼容 WCH USB HOST 例程），`0x0F2C` 设上传超时，`CMD_C2 (0xA4)` `wValue=0x9F` 拉起 DTR/RTS。
- 初始化序列：`0xA1,0,0` → `0x9A,0x1312,0xD982` → `0x9A,0x0F2C,0x0007` → `0x9A,0x2727,0`（关硬件流控），错误一律容错继续。

**CH343 说明**：WCH 官方明确第三代芯片（CH342/CH343/CH344/CH346/CH347/CH910x）符合 CDC-ACM 标准，Linux 内置 `cdc-acm` 即可驱动，因此走标准 SET_LINE_CODING，不需要 vendor 私有协议。

### CP2102 专属驱动（`cp2102Init()`，依据 AN571 + Linux `cp210x.c`）

之前只是泛化的 `0x10C4:*` 分支，存在两个致命缺陷，本次修正：

| 项 | 旧值 | 正确值 | 依据 |
|---|---|---|---|
| 接口启用 | **缺失** | `IFC_ENABLE (0x00), wValue=UART_ENABLE=0x0001`，且必须是第一条 | `cp210x_open()` 首先 `cp210x_write_u16_reg(CP210X_IFC_ENABLE, UART_ENABLE)`；未启用时 bulk 端点始终 NAK，一个字节都不流 |
| 8N1 | `SET_LINE_CTL wValue=0x0008` | **`0x0800`** | `BITS_DATA_8(0x0800) | BITS_PARITY_NONE(0) | BITS_STOP_1(0)`；`0x0008` 是无效的 stop-bits 编码 |
| 队列清理 | 无 | `PURGE (0x12), wValue=PURGE_ALL=0x000F` | `cp210x_close()` 用它避免偶发挂起；启动时清一次更干净 |

完整序列（全部 `REQTYPE_HOST_TO_INTERFACE=0x41`，`wIndex=接口号=0`）：

```
IFC_ENABLE  0x00  wValue=0x0001
PURGE_ALL   0x12  wValue=0x000F
SET_BAUDRATE 0x1E wValue=0  wIndex=0  4字节小端: 00 C2 01 00 (115200)
SET_LINE_CTL 0x03  wValue=0x0800          (8 data, no parity, 1 stop)
SET_MHS     0x07  wValue=0x0303          (DTR+RTS on)
```
`SET_MHS` 编码 = `CONTROL_WRITE_DTR(0x0100)|CONTROL_DTR(0x0001)|CONTROL_WRITE_RTS(0x0200)|CONTROL_RTS(0x0002)`。

**PID 白名单**：`0x10C4` 下还有大量非串口设备（调试器、GPS、仪表），因此用 `cp2102IsDevice()` 按 Linux `cp210x.c` 的 `id_table` 白名单识别，未命中的回退标准 ACM；同时收录常见重标 VID。CP2102 的 `bDeviceClass=0x00`、接口类 `0xFF`，端点仅 bulk IN `0x81`/64B 与 bulk OUT `0x01`/64B，现有 `cdcCollectEndpoint()`（只收 bulk、忽略 interrupt）天然适配。

**AN205 波特率偏差（需真机确认）**：CP2101/2/3 内部按离散速率分频，Linux `cp210x` 对 `use_actual_rate=false` 的芯片会把 115200 映射成 **117028**（`cp210x_an205_table1`）再下发。默认直接发 115200 由设备自行映射；若真机实测累计误差偏大，可置 `CP2102_AN205_COMPAT=1` 做 A/B 对比。UART1 侧误差 0.16%，即使叠加 1.6% 仍在 ±2% 容差内但接近边界。

**CDC ACM SET_LINE_CODING 数据**（7 字节，小端）：`00 C2 01 00` (115200) + `00`(1 stop) + `00`(no parity) + `08`(8 data bits)。

**FT232 注意**：每个 bulk IN 包前 2 字节是 modem/line status，必须剥离，否则透传流里会插入垃圾字节；115200 的 divisor = round(3000000/115200) = 26 (0x001A)。

## 4. 关键修复：控制 OUT 数据阶段

原 `USBHost.c` 的 `hostCtrlTransfer()` 里 `memcpy(TxBuffer, pBuf, UH_TX_LEN);` 被注释掉，且有一段 `SetPort` hack 会改写 `pBuf`，导致**带数据的控制 OUT 请求（如 SET_LINE_CODING）根本没有把数据送出去**。已改为：

```c
UH_TX_LEN = RemLen >= endpoint0Size ? endpoint0Size : RemLen;
for (i = 0; i < UH_TX_LEN; i++)
    TxBuffer[i] = pBuf[i];      /* SETUP 已发完，TxBuffer 可复用 */
pBuf += UH_TX_LEN;
s = hostTransfer(USB_PID_OUT << 4, UH_TX_CTRL, 10000);
```

没有这一步，CDC/CH343 的 line coding 无法生效，只能靠设备默认波特率。

## 5. 端点与枚举改动

- `cdcIdentifyChip()`：`getDeviceDescriptor()` 后按 VID/PID 判定芯片类型。
- `cdcCollectEndpoint()`：遍历配置描述符时只收 **bulk**（`bmAttributes & 0x03 == 0x02`）端点，按方向记入 `cdcInEp`/`cdcOutEp` 及 `wMaxPacketSizeL`；CDC 的 interrupt 通知端点被忽略，CDC data 接口（class `0x0A`）优先。
- `cdcDeviceConfig()`：在 `setUsbConfig(cfg)` 与描述符遍历之后调用，按芯片发 line coding / modem 请求，置 `cdcReady=1`。
- `resetHubDevices()` 内调用 `cdcDeviceReset()`，插拔/重枚举时清空端点与 toggle；**ring 不重置**（ISR 仍可能在处理上一帧尾部）。
- `checkRootHubConnections()` 与 `initializeRootHubConnection()` 主体流程未改，保留原有 HID 枚举代码但主循环不再 `pollHIDdevice()`。

## 6. UART1 参数（CH559 datasheet 13.3）

```
divisor = Fsys / 8 / SER1_DIV / baud
```
`Fsys=48MHz, SER1_DIV=1, baud=115200` → divisor = 52 (0x34) → 实际 **115384.6 bps，误差 0.16%**（规格允许 ±2%）。

初始化序列：`P2_DIR/P2_PU` 配引脚 → `SER1_LCR=bLCR_DLAB` → `SER1_DIV=1` → `SER1_DLL/DLM=52/0` → `SER1_LCR=0x03`(8N1) → `SER1_FCR=0x07`(FIFO 使能 + 清收发 FIFO，**RX 触发 1 字节**) → `SER1_MCR=0` → `SER1_IER=0x21`(模式 010 即 RXD1=P2.6 / TXD1=P2.7 + `bIER_RECV_RDY`) → `IP_EX |= bIP_UART1` → `IE_UART1=1` → `EA=1`。

TX 中断 `bIER_THR_EMPTY` 按需开：`uart1TxKick()` 在 dnRing 由空变非空时置位，ISR 发现 ring 再空时 `anl SER1_IER,#0xFD` 清位，避免电平触发中断风暴。

## 7. 验证记录

| 项 | 结果 |
|---|---|
| SDCC 4.2.0 编译/链接 | 通过，仅原有 6 条 optimizer/unreferenced warning |
| 代码 / XRAM | **12012 B** / 61439 B；**1851 B** / 2048 B（剩 197 B） |
| 产物 | `CH559USB.hex` (33088 B)、`CH559USB.bin` (12012 B) |
| **CP2102 模拟** | **44 项断言全部通过**（详见第 9 节与 `CP2102_驱动模拟验证报告.md`） |
| 中断向量 | `0x0053: 02 00 BD` → `LJMP _uart1ISR`，其余 `reti`；已在 ihx 逐条核对 |
| ISR 汇编 | `_uart1ISR` 仅 `lcall _uart1ISRPoll` + push/pop + `reti`；`uart1ISRPoll` 内 **0 个 lcall** |
| 参数核算 | CH34X `wIndex=0xCC83`；UART1 DLL=52；FT232 divisor=26 |
| 寄存器抽查 | `SER1_IER=0x21`、`SER1_FCR=0x07`、`orl IP_EX,#0x10`、`setb IE_UART1`、`setb EA` |
| 独立目录重编译 | 交付目录单独 `make`，产物 bin 逐字节一致 |
| **真机** | **未验证** —— 需按下面清单上板测试 |

### 真机验证清单

0. **接 CP2102（`10C4:EA60`）**：确认枚举后控制请求序列为 5 条、bulk 有数据流；若完全不通，先查 `IFC_ENABLE` 是否被设备 ACK。
1. 接 CH340（如 `1A86:7523`），双向环回确认 115200 8N1 收发一致、无多余字节。
2. 接 CH343（CDC 模式），确认 SET_LINE_CODING 生效（若设备默认波特率不是 115200，此处最容易暴露控制 OUT 修复是否到位）。
3. 接 FT232，确认透传流里没有 2 字节状态前缀。
4. **Grbl 联调（关键）**：ESP32 上位机连续送 G-code，同时周期发 `?` 查询，跑 10 分钟以上；核对上位机收到的 `ok` 数与发送行数一致、状态报告无截断、`[JOBSTATE:...]` 等长回应完整。
5. **双向压力**：上位机满速下行 + Grbl 高频状态报告上行，观察 `uart1GetOverflow()` / `uart1GetLineErr()`（XRAM 诊断计数器，可用调试器读）是否保持 0。
6. 突发 >256 字节上行 / >128 字节下行、热插拔、断电重启、两个 root hub 端口分别插入。

> 正常 Grbl 流量下 256 B 上行 ring 足够（`ok\r\n` 4 B、`<...>` 约 50~80 B、alarm/MSG 几十 B）。若诊断计数非零，先查是否对端在桥未就绪（`cdcReady=0`）时灌了数据，再考虑加大 ring 或启用硬件流控。

## 8. 可调参数

| 参数 | 位置 | 默认 | 说明 |
|---|---|---|---|
| `UART1_BAUD` / `CDC_BAUD` | `cdc_bridge.h` | 115200 | 可分别调整；注意 UART1 除数公式 ±2% 容差 |
| `CP2102_AN205_COMPAT` | `cdc_bridge.h` | 0 | 置 1 则对 CP2102 下发 AN205 映射值 117028 而非 115200 |
| `UP_RING_SIZE` | `uart.h` | 256 | **必须为 256**（索引用 8 位自然回绕） |
| `DN_RING_SIZE` | `uart.h` | 128 | 2 的幂 |
| `UP_HIGH_WATER` | `uart.h` | 192 | 上行拥塞阈值，触发额外 OUT 配额并抑制 IN |
| `OUT_QUOTA_BUSY` / `IN_STARVE_LIMIT` / `IN_MIN_FREE` | `cdc_bridge.c` | 2 / 16 / 65 | 调度配额与背压阈值 |

若改波特率，需同步复核 CH34X 的 `ch34xGetBaud()`、FT232 整数分频、CP2102/CDC ACM 的 32 位值。

## 9. 模拟器（`sim/`）

不是"纸上推演"：模拟器用 gcc 把**工程里的真实源码**编译进 native 程序来验证，配一个按 AN571/Linux `cp210x.c` 建模的虚拟 CP2102 设备。

```
sim/Makefile        gcc 构建，make run 一键跑全部场景
sim/CH559.h         把 __xdata / __interrupt 等 SDCC 修饰抹为空
sim/util.h          DEBUG_OUT 桩
sim/USBHost.h       usbHostCtrlRequest / usbHostBulkTransfer / selectHubPort 声明
sim/patch_uart.py   把 _build/uart.c 的 7 处 SFR 访问替换为 sim_hw_*() 桩
                    （业务逻辑与工程源码逐字节一致；任一处未命中即构建失败）
sim/virtual_cp2102.c 虚拟设备：控制请求语义、IFC_ENABLE 前 bulk NAK、
                    DATA0/DATA1 toggle 校验、UART1 8 字节 FIFO 模型、数据队列
sim/sim_main.c      6 组场景、44 项断言
```

被模拟的真实代码：`_build/cdc_bridge.c`（原样复制）+ `_build/uart.c`（仅 7 处硬件访问点替换）。`sim_tick()` 模拟一个「中断 + 主循环」时间步：Grbl 字节进 RX FIFO → 真实 `uart1ISRPoll()` → 真实 `cdcBridgePoll()` → UART1 TX FIFO 发给 Grbl。

| 场景 | 验证内容 |
|---|---|
| T1 | 枚举/配置序列 5 条请求的 reqType/req/wValue/wIndex/数据逐字段正确，虚拟设备状态 enabled/baud/lineCtl/mhs |
| T2 | 未发 `IFC_ENABLE` 时 bulk IN/OUT 全部 NAK，启用后才通（复现旧实现根因） |
| T3 | 下行 556 B G-code + 上行 466 B ok/状态报告（均超 ring 容量），双向逐字节一致、无溢出、toggle 无误 |
| T4 | 注入 6 次 bulk OUT NAK，`Peek/Consume` 无损重试、toggle 不误翻 |
| T5 | 上行优先（首个事务为 OUT）+ 16 轮防饥饿 + 背压，事务序列可观测 |
| T6 | VID/PID 白名单：5 个 CP2102 家族命中、调试器不误判、CH340/FT232/CH343 不回归 |

```
cd sim && make clean && make run
# 断言 44 项，失败 0 项 -> ALL PASS
```

> 调试过程中模拟器先跑过一次旧版 `cdc_bridge.c`：直接报出「只有 3 条请求、`SET_LINE_CTL=0x0008`、设备 enabled=0、双向 0 字节」，与第 3 节的两个协议缺陷完全吻合 —— 这是模拟可用于回归验证的直接证据。

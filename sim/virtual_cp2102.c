/*
 * virtual_cp2102.c - 虚拟 CP2102 设备 + CH559 硬件/USB Host 桩
 *
 * 被模拟的真实代码：_build/cdc_bridge.c（100% 原样）、_build/uart.c
 * （仅 7 处 SFR 访问点被 patch_uart.py 替换为 sim_hw_*）。
 *
 * 设备模型依据 Silicon Labs AN571 + Linux drivers/usb/serial/cp210x.c：
 *   - IFC_ENABLE(0x00,wValue=1) 之前所有 bulk 事务 NAK；
 *   - SET_BAUDRATE(0x1E) 收 4 字节小端；SET_LINE_CTL(0x03) 收 wValue；
 *   - SET_MHS(0x07) 收 wValue；PURGE(0x12) 清设备侧待上传队列；
 *   - bulk IN/OUT 校验 DATA0/DATA1 toggle。
 *
 * 数据流方向（与固件一致）：
 *   ESP32 --(CP2102 UART RX)--> bulk IN --(dnRing/UART1 TX)--> Grbl
 *   Grbl  --(UART1 RX/upRing)--> bulk OUT --(CP2102 UART TX)--> ESP32
 */
#include <string.h>
#include "sim_platform.h"

/* ---- 公共状态 ---- */
CtrlReq   g_ctrlLog[CTRL_LOG_MAX];
int       g_ctrlLogN = 0;
Cp2102Dev g_dev;
int       g_fail = 0, g_checks = 0;

/* ---- 数据队列 ---- */
#define QMAX 16384
static unsigned char devBuf[QMAX];   static int devHead = 0, devLen = 0;
static unsigned char grblTx[QMAX];   static int gtxHead = 0, gtxLen = 0;
static unsigned char grblRx[QMAX];   static int grxLen = 0;
static unsigned char espRx[QMAX];    static int espLen = 0;

/* ---- UART1 硬件 FIFO 模型 ---- */
static unsigned char rxFifo[16];     static int rxHead = 0, rxLen = 0;
static unsigned char txFifo[16];     static int txLen = 0;
static unsigned char txIrqEnabled = 0;

static int forceOutNak = 0;
static int bulkInCalls = 0, bulkOutCalls = 0, toggleErrors = 0, selectCalls = 0;

#define TRACE_MAX 4096
static char txnTrace[TRACE_MAX];
static int  txnTraceN = 0;
static void sim_trace(char c)
{
    if (txnTraceN < TRACE_MAX) txnTrace[txnTraceN++] = c;
}

/* ---- uart.c 暴露的全局（ISR 与前台共享） ---- */
extern volatile unsigned char upHead, upTail, dnHead, dnTail;
extern volatile unsigned int  upOverflow, lineErr;
extern void uart1ISRPoll(void);
/* ---- cdc_bridge.c 暴露的 ---- */
extern void cdcDeviceReset(unsigned char rootHubIndex);
extern void cdcBridgePoll(void);

/* ---- CH559 SFR 桩变量（initUART1 未调用，仅为链接完整） ---- */
volatile unsigned char SER1_LCR, SER1_DIV, SER1_DLL, SER1_DLM;
volatile unsigned char SER1_FCR, SER1_MCR, SER1_IER;
volatile unsigned char P2_DIR, P2_PU, IP_EX, IE_UART1, EA;

/* ==================== 硬件访问桩 ==================== */
unsigned char sim_hw_iir(void)
{
    if (rxLen > 0)                          return 0x04; /* U1_INT_RECV_RDY   */
    if (txIrqEnabled && txLen < 8)          return 0x02; /* U1_INT_THR_EMPTY  */
    return 0x01;                                         /* U1_INT_NO_INTER   */
}
unsigned char sim_hw_lsr(void)      { return 0; }
unsigned char sim_hw_rx_ready(void) { return rxLen > 0; }
unsigned char sim_hw_rx_pop(void)
{
    unsigned char b = rxFifo[rxHead++];
    rxLen--;
    if (rxLen == 0) rxHead = 0;
    return b;
}
void sim_hw_tx_push(unsigned char b) { if (txLen < 16) txFifo[txLen++] = b; }
void sim_hw_tx_irq_enable(void)      { txIrqEnabled = 1; }
void sim_hw_tx_irq_disable(void)     { txIrqEnabled = 0; }

/* ==================== USB Host API 桩 ==================== */
void selectHubPort(unsigned char rootHubIndex, unsigned char HubPortIndex)
{
    rootHubIndex; HubPortIndex;
    selectCalls++;
}

unsigned char usbHostCtrlRequest(unsigned char reqType, unsigned char req,
                                 unsigned short wValue, unsigned short wIndex,
                                 unsigned char *buf, unsigned short len)
{
    CtrlReq *p;
    unsigned char i;

    if (g_ctrlLogN < CTRL_LOG_MAX)
    {
        p = &g_ctrlLog[g_ctrlLogN++];
        memset(p, 0, sizeof(*p));
        p->reqType = reqType;
        p->req     = req;
        p->wValue  = wValue;
        p->wIndex  = wIndex;
        p->len     = len;
        for (i = 0; i < len && i < 8; i++) p->data[i] = buf[i];
    }

    /* 只接受 AN571 的 HOST_TO_INTERFACE 请求 */
    if (reqType != 0x41) return 0xFF;

    switch (req)
    {
    case 0x00:  /* IFC_ENABLE */
        g_dev.enabled = (wValue == 0x0001) ? 1 : 0;
        break;
    case 0x12:  /* PURGE_ALL */
        g_dev.purged++;
        devHead = devLen = 0;
        break;
    case 0x1E:  /* SET_BAUDRATE, 4-byte little endian */
        if (len == 4)
            g_dev.baud = (unsigned long)buf[0] | ((unsigned long)buf[1] << 8) |
                         ((unsigned long)buf[2] << 16) | ((unsigned long)buf[3] << 24);
        break;
    case 0x03:  /* SET_LINE_CTL */
        g_dev.lineCtl = wValue;
        break;
    case 0x07:  /* SET_MHS */
        g_dev.mhs = wValue;
        break;
    default:
        break;
    }
    return 0;
}

unsigned char usbHostBulkTransfer(unsigned char ep, unsigned char dirIn,
                                  unsigned char tog,
                                  unsigned char *buf, unsigned char len)
{
    unsigned char i, n;
    ep;

    if (dirIn)
    {
        bulkInCalls++;
        sim_trace('I');
        if (!g_dev.enabled) return 0xFF;             /* NAK: IFC 未启用 */
        if (devLen == 0)    return 0xFF;             /* NAK: 无数据     */
        if (tog != g_dev.inTog) toggleErrors++;
        n = devLen < len ? devLen : len;
        if (n > 64) n = 64;
        for (i = 0; i < n; i++) buf[i] = devBuf[devHead++];
        devLen -= n;
        if (devLen == 0) devHead = 0;
        g_dev.inTog ^= 1;
        return n;
    }

    bulkOutCalls++;
    sim_trace('O');
    if (!g_dev.enabled) return 0xFF;
    if (forceOutNak > 0) { forceOutNak--; return 0xFF; }
    if (tog != g_dev.outTog) toggleErrors++;
    for (i = 0; i < len; i++)
        if (espLen < QMAX) espRx[espLen++] = buf[i];
    g_dev.outTog ^= 1;
    return 0;
}

/* ==================== 场景控制 ==================== */
void sim_dev_feed(const unsigned char *buf, int n)
{
    int i;
    for (i = 0; i < n && devLen < QMAX; i++) devBuf[devHead + devLen++] = buf[i];
}
void sim_grbl_feed(const unsigned char *buf, int n)
{
    int i;
    for (i = 0; i < n && gtxLen < QMAX; i++) grblTx[gtxHead + gtxLen++] = buf[i];
}
const unsigned char *sim_grbl_rx(int *n) { *n = grxLen; return grblRx; }
const unsigned char *sim_esp_rx(int *n)  { *n = espLen; return espRx; }
int  sim_dev_pending(void)     { return devLen; }
int  sim_grbl_pending(void)    { return gtxLen; }
void sim_force_out_nak(int n)  { forceOutNak = n; }
int  sim_bulk_in_calls(void)   { return bulkInCalls; }
int  sim_bulk_out_calls(void)  { return bulkOutCalls; }
int  sim_toggle_errors(void)   { return toggleErrors; }
const char *sim_txn_trace(int *n) { *n = txnTraceN; return txnTrace; }

void sim_reset(void)
{
    memset(&g_dev, 0, sizeof(g_dev));
    memset(txnTrace, 0, sizeof(txnTrace));
    txnTraceN = 0;
    memset(g_ctrlLog, 0, sizeof(g_ctrlLog));
    g_ctrlLogN = 0;
    devHead = devLen = gtxHead = gtxLen = 0;
    grxLen = espLen = 0;
    rxHead = rxLen = txLen = 0;
    txIrqEnabled = 0;
    forceOutNak = 0;
    bulkInCalls = bulkOutCalls = toggleErrors = selectCalls = 0;
    upHead = upTail = dnHead = dnTail = 0;
    upOverflow = 0; lineErr = 0;
    cdcDeviceReset(0);
}

/* 一个"主循环 + 中断"时间步：先灌硬件字节，再跑真实 ISR 与前台状态机 */
void sim_tick(void)
{
    int i;

    if (rxHead && rxLen)
    {
        memmove(rxFifo, rxFifo + rxHead, (size_t)rxLen);
        rxHead = 0;
    }
    /* Grbl 以每步最多 2 字节的节奏喂进 UART1 RX FIFO（8 字节深） */
    for (i = 0; i < 2 && gtxLen > 0 && rxLen < 8; i++)
    {
        rxFifo[rxLen++] = grblTx[gtxHead++];
        gtxLen--;
    }
    if (gtxLen == 0) gtxHead = 0;

    uart1ISRPoll();     /* 真实中断处理主体 */
    cdcBridgePoll();    /* 真实前台协作式状态机 */

    for (i = 0; i < txLen; i++)
        if (grxLen < QMAX) grblRx[grxLen++] = txFifo[i];
    txLen = 0;
}

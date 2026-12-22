/*
 * cdc_bridge.c - USB CDC / CH340 / CH341 / CH343 / FT232 / CP210x host side
 *                of a transparent USB <-> UART1 bridge on CH559.
 *
 * Protocol references (verified against upstream sources):
 *   CH340/CH341 : WCH ch341ser_linux V1.9 driver/ch341.c + ch341.h
 *                 (CMD_C1=0xA1 SERIAL_INIT, CMD_W=0x9A WRITE_REG,
 *                  CMD_C2=0xA4 MODEM_CTRL, CMD_C3=0x5F VERSION)
 *                 ch341_get() factor/divisor algorithm; 8N1 => 0xC39C.
 *   CH343/CH910x: WCH states these are CDC-ACM compliant (ch343ser_linux).
 *   FT232       : FTDI D2XX guide (0x03 baud, 0x04 data, 0x01 modem ctrl),
 *                 every bulk IN packet starts with 2 modem/status bytes.
 *   CP210x      : Silicon Labs AN571 (0x1E baud, 0x03 line ctl, 0x07 MHS).
 *   CDC ACM     : PSTN subclass, SET_LINE_CODING=0x20,
 *                 SET_CONTROL_LINE_STATE=0x22.
 *
 * All control/bulk transfers go through usbHostCtrlRequest() /
 * usbHostBulkTransfer() implemented in USBHost.c, which own the DMA buffers.
 */

#include <stdint.h>
#include "CH559.h"
#include "USBHost.h"
#include "cdc_bridge.h"
#include "uart.h"
#include "util.h"

/* ---------------- device state ---------------- */
__xdata unsigned char cdcChip      = CDC_CHIP_ACM;
__xdata unsigned char cdcRootHub   = 0;
__xdata unsigned char cdcInEp      = 0;
__xdata unsigned char cdcOutEp     = 0;
__xdata unsigned char cdcInMaxPkt  = 64;
__xdata unsigned char cdcOutMaxPkt = 64;
__xdata unsigned char cdcInTog     = 0;
__xdata unsigned char cdcOutTog    = 0;
__xdata unsigned char cdcReady     = 0;

/* ---------------- foreground scratch ---------------- */
/* One 64-byte buffer shared by bulk IN and bulk OUT: they never overlap
 * within a single poll() iteration (IN data is queued into dnRing before
 * any later OUT uses the scratch again). Saves 64 bytes of scarce XRAM.
 * The two data rings live in uart.c (ISR-owned side of the bridge). */
__xdata unsigned char cdcScratch[64];

/* ---- cooperative scheduler policy ------------------------------------- */
#define OUT_QUOTA_NORMAL   1      /* bulk OUT transactions per poll        */
#define OUT_QUOTA_BUSY     2      /* when upstream is near the high water   */
#define IN_STARVE_LIMIT    16     /* force one IN after N skipped polls     */
#define IN_MIN_FREE        65     /* dnRing room required for a 64B IN pkt  */
static unsigned char inStarve = 0;

/* ---------------- helpers ---------------- */
static unsigned char ctrlOut(unsigned char reqType, unsigned char req,
                             unsigned short wValue, unsigned short wIndex,
                             unsigned char __xdata *buf, unsigned short len)
{
    return usbHostCtrlRequest(reqType, req, wValue, wIndex, buf, len);
}

unsigned char cdcIsReady(void) { return cdcReady; }

void cdcDeviceReset(unsigned char rootHubIndex)
{
    cdcRootHub   = rootHubIndex;
    cdcInEp      = 0;
    cdcOutEp     = 0;
    cdcInMaxPkt  = 64;
    cdcOutMaxPkt = 64;
    cdcInTog     = 0;
    cdcOutTog    = 0;
    cdcReady     = 0;
    inStarve     = 0;
    /* Rings are intentionally NOT reset here: the ISR owns them and may
     * still be draining bytes from the detached device's last frame. */
}

/*
 * CP2102 家族 PID 白名单（Linux cp210x.c id_table / AN571）。
 * 0x10C4 下还有大量非串口设备（调试器、GPS、仪表等），不能一律按 CP210x 处理。
 *   EA60 CP2102 出厂默认   EA61 出厂默认      EA63 CP2102N (WinUpdate)
 *   EA70 出厂默认(CP2105)  EA71               EA7A CP2105   EA7B CP2108
 * 常见第三方重标 VID 也收录：11CA:0212 (Verifone CP2102)、1901:019x、
 * 2626:EA60 (Aruba 控制台)。
 */
static unsigned char cp2102IsDevice(unsigned short vid, unsigned short pid)
{
    if (vid == 0x10C4)
    {
        switch (pid)
        {
        case 0xEA60: case 0xEA61: case 0xEA63: case 0xEA70:
        case 0xEA71: case 0xEA7A: case 0xEA7B:
            return 1;
        default:
            return 0;
        }
    }
    if (vid == 0x11CA && pid == 0x0212) return 1;
    if (vid == 0x2626 && pid == 0xEA60) return 1;
    if (vid == 0x1901 &&
        (pid == 0x0190 || pid == 0x0193 || pid == 0x0195 || pid == 0x0196))
        return 1;
    return 0;
}

void cdcIdentifyChip(unsigned short vid, unsigned short pid)
{
    if (cp2102IsDevice(vid, pid))
    {
        cdcChip = CDC_CHIP_CP210X;
        return;
    }

    switch (vid)
    {
    case 0x1A86:    /* QinHeng (WCH) */
    case 0x4348:    /* WCH custom VID */
        switch (pid)
        {
        case 0x7523:  /* CH340 */
        case 0x7522:  /* CH340K */
        case 0x5523:  /* CH341 */
        case 0xE523:  /* CH330 */
            cdcChip = CDC_CHIP_CH34X;
            break;
        default:      /* CH343 / CH342 / CH910x ... are CDC-ACM */
            cdcChip = CDC_CHIP_ACM;
            break;
        }
        break;
    case 0x0403:    /* FTDI */
        cdcChip = CDC_CHIP_FT232;
        break;
    case 0x10C4:    /* Silicon Labs 非串口设备 */
        cdcChip = CDC_CHIP_ACM;
        break;
    default:
        cdcChip = CDC_CHIP_ACM;
        break;
    }
}

/*
 * Called while walking the configuration descriptor. Only BULK endpoints
 * are accepted; CDC's interrupt notification endpoint (0x03) is ignored.
 * CDC data interfaces (class 0x0A) take precedence over vendor ones.
 */
void cdcCollectEndpoint(unsigned char rootHubIndex, unsigned char itfClass,
                        unsigned char epAddr, unsigned char attributes,
                        unsigned char maxPacket)
{
    if (rootHubIndex != cdcRootHub) return;
    if ((attributes & USB_ENDP_TYPE_MASK) != USB_ENDP_TYPE_BULK) return;
    if (maxPacket == 0 || maxPacket > 64) maxPacket = 64;

    if (epAddr & USB_ENDP_DIR_MASK)
    {
        if (cdcInEp == 0 || itfClass == 0x0A)
        {
            cdcInEp = epAddr;
            cdcInMaxPkt = maxPacket;
        }
    }
    else
    {
        if (cdcOutEp == 0 || itfClass == 0x0A)
        {
            cdcOutEp = epAddr;
            cdcOutMaxPkt = maxPacket;
        }
    }
}

/* ---------------- CH340 / CH341 ---------------- */
/*
 * ch341_get() from WCH VCP driver V1.9, returns factor + divisor for a baud.
 * 115200 -> factor=0xCC, divisor=3  =>  wIndex = 0xCC83, wValue = 0xC39C.
 */
static unsigned char ch34xGetBaud(unsigned long baud,
                                  unsigned char *factor, unsigned char *divisor)
{
    unsigned char a;
    unsigned long c;

    if (baud == 921600UL)      { *factor = 0xF3; *divisor = 7; return 0; }
    if (baud == 307200UL)      { *factor = 0xD9; *divisor = 7; return 0; }

    if (baud > 6000000UL / 255)      { *divisor = 3; c = 6000000UL; }
    else if (baud > 750000UL / 255)  { *divisor = 2; c = 750000UL; }
    else if (baud > 93750UL / 255)   { *divisor = 1; c = 93750UL; }
    else                              { *divisor = 0; c = 11719UL; }

    a = (unsigned char)(c / baud);
    if (a == 0 || a == 0xFF) return 1;
    if ((c / a - baud) > (baud - c / (a + 1))) a++;
    *factor = (unsigned char)(256 - a);
    return 0;
}

static void ch34xInit(void)
{
    /* ch341_configure() sequence, errors tolerated (some chips STALL 0x5F) */
    ctrlOut(0x40, 0xA1, 0x0000, 0x0000, 0, 0);   /* CMD_C1 SERIAL_INIT */
    ctrlOut(0x40, 0x9A, 0x1312, 0xD982, 0, 0);   /* CMD_W init divisor */
    ctrlOut(0x40, 0x9A, 0x0F2C, 0x0007, 0, 0);   /* CMD_W flow control */
    ctrlOut(0x40, 0x9A, 0x2727, 0x0000, 0, 0);   /* CMD_W no hw flow   */
}

static void ch34xSetLineCoding(unsigned long baud)
{
    unsigned char factor, divisor;
    unsigned short idx;

    if (ch34xGetBaud(baud, &factor, &divisor)) return;
    idx = ((unsigned short)factor << 8) | (0x80 | divisor);

    /* SERIAL_INIT with LCR(8N1)=0xC3, reg_count=0x9C -> wValue=0xC39C */
    ctrlOut(0x40, 0xA1, 0xC39C, idx, 0, 0);
    /* WCH USB HOST examples use CMD_W/0x1312 with the same wIndex */
    ctrlOut(0x40, 0x9A, 0x1312, idx, 0, 0);
    ctrlOut(0x40, 0x9A, 0x0F2C, 0x0007, 0, 0);   /* upload timeout >= 7 */
    /* CMD_C2 MODEM_CTRL: ~CH341_CTO_D|CH341_CTO_R = ~0x60 = 0x9F -> DTR+RTS */
    ctrlOut(0x40, 0xA4, 0x009F, 0x0000, 0, 0);
}

/* ---------------- FT232 ---------------- */
static void ft232SetLineCoding(unsigned long baud)
{
    unsigned short divisor;

    if (baud == 0) baud = CDC_BAUD;
    if (baud <= 300)       divisor = 0x2710;
    else if (baud <= 600)  divisor = 0x1388;
    else
    {
        divisor = (unsigned short)((3000000UL + (baud >> 1)) / baud);
        if (divisor < 1) divisor = 1;
        if (divisor > 0x3FFF) divisor = 0x3FFF;
    }
    ctrlOut(0x40, 0x00, 0x0000, 0, 0, 0);         /* SIO_RESET first */
    ctrlOut(0x40, 0x03, divisor, 0, 0, 0);        /* SET_BAUD_RATE */
    ctrlOut(0x40, 0x04, 0x0008, 0, 0, 0);         /* SET_DATA: 8N1 */
    ctrlOut(0x40, 0x01, 0x0101, 1, 0, 0);         /* MODEM_CTRL: DTR on */
    ctrlOut(0x40, 0x01, 0x0202, 1, 0, 0);         /* MODEM_CTRL: RTS on */
}

/* ---------------- CP2102 / CP210x (Silicon Labs AN571) ----------------
 * 与 Linux drivers/usb/serial/cp210x.c 的 cp210x_open() + set_termios()
 * + tiocmset() 顺序一致。所有请求都是 REQTYPE_HOST_TO_INTERFACE (0x41)，
 * wIndex = 接口号（CP2102 单接口为 0）。
 *
 * 关键差异（相对之前的泛化 CP210x 分支）：
 *   1. 必须先发 IFC_ENABLE (0x00, wValue=UART_ENABLE=1)，否则 bulk 端点
 *      始终 NAK、一个字节都不流 —— 这是 CP2102 不工作的首要原因。
 *   2. SET_LINE_CTL 的 8N1 = BITS_DATA_8(0x0800)|PARITY_NONE|STOP_1
 *      = 0x0800；旧代码的 0x0008 是无效的 stop-bits 编码。
 *   3. SET_MHS = CONTROL_WRITE_DTR(0x0100)|CONTROL_DTR(0x0001)
 *      |CONTROL_WRITE_RTS(0x0200)|CONTROL_RTS(0x0002) = 0x0303。
 *   4. SET_BAUDRATE 是 4 字节小端（不是 wValue），0x1E。
 * ---------------------------------------------------------------------- */
static void cp2102Init(unsigned long baud)
{
    __xdata unsigned char b[4];
    unsigned long rate = baud;

#if CP2102_AN205_COMPAT
    /* Linux cp210x_get_an205_rate(115200) -> 117028 (AN205 表) */
    if (baud == 115200UL) rate = 117028UL;
#endif
    b[0] = (unsigned char)(rate);
    b[1] = (unsigned char)(rate >> 8);
    b[2] = (unsigned char)(rate >> 16);
    b[3] = (unsigned char)(rate >> 24);

    ctrlOut(0x41, 0x00, 0x0001, 0, 0, 0);         /* IFC_ENABLE, UART_ENABLE */
    ctrlOut(0x41, 0x12, 0x000F, 0, 0, 0);         /* PURGE_ALL, 清收发队列 */
    ctrlOut(0x41, 0x1E, 0, 0, b, 4);              /* SET_BAUDRATE (LE32)   */
    ctrlOut(0x41, 0x03, 0x0800, 0, 0, 0);         /* SET_LINE_CTL: 8N1     */
    ctrlOut(0x41, 0x07, 0x0303, 0, 0, 0);         /* SET_MHS: DTR+RTS on   */
}

/* ---------------- Standard CDC ACM (CH343 included) ---------------- */
static void acmSetLineCoding(unsigned long baud)
{
    __xdata unsigned char b[7];
    b[0] = (unsigned char)(baud);
    b[1] = (unsigned char)(baud >> 8);
    b[2] = (unsigned char)(baud >> 16);
    b[3] = (unsigned char)(baud >> 24);
    b[4] = 0;    /* 1 stop bit  */
    b[5] = 0;    /* no parity   */
    b[6] = 8;    /* 8 data bits */
    ctrlOut(0x21, 0x20, 0, 0, b, 7);              /* SET_LINE_CODING */
    ctrlOut(0x21, 0x22, 0x0003, 0, 0, 0);         /* DTR + RTS */
}

/* ---------------- post-configuration setup ---------------- */
unsigned char cdcDeviceConfig(unsigned char rootHubIndex, unsigned char devAddr)
{
    devAddr;
    if (rootHubIndex != cdcRootHub) return 0;
    if (cdcInEp == 0 && cdcOutEp == 0) return 0;  /* not a serial device */

    switch (cdcChip)
    {
    case CDC_CHIP_CH34X:
        ch34xInit();
        ch34xSetLineCoding(CDC_BAUD);
        break;
    case CDC_CHIP_FT232:
        ft232SetLineCoding(CDC_BAUD);
        break;
    case CDC_CHIP_CP210X:
        cp2102Init(CDC_BAUD);
        break;
    case CDC_CHIP_ACM:
    default:
        acmSetLineCoding(CDC_BAUD);
        break;
    }
    cdcReady = 1;
    return 1;
}

/* ------------------------------------------------------------------------- *
 * Cooperative non-blocking bidirectional pump (called from the main loop).
 *
 * Every step is bounded: at most two USB transactions (~2 x 200us worst case
 * in hostTransfer) and one ring copy. No step ever waits for the UART TX FIFO,
 * so the UART1 RX ISR is free to drain hardware bytes at any point.
 *
 * Grbl-specific priority: UART -> USB (upstream, carrying "ok", "error:",
 * "<...>" status reports and [JOBSTATE:...] break-point replies) goes FIRST
 * and gets extra quota at high water. Those replies are the host's only
 * send-credit (pendingOk flow control): starving them stalls G-code output
 * and deadlocks BOTH directions. Downstream (USB -> UART) is back-pressured
 * by dnRing free space instead of being allowed to overrun a blocking TX.
 * ------------------------------------------------------------------------- */
void cdcBridgePoll(void)
{
    unsigned char len, s, start, cap, quota, i, up;

    if (!cdcReady) return;

    /* Re-assert device address / speed before touching the USB bus
     * (enumeration and control requests may have changed them). */
    selectHubPort(cdcRootHub, 0);

    up = uart1UpCount();

    /* ---- 1. UPSTREAM (priority): upRing -> USB bulk OUT ---------------- */
    quota = (up >= UP_HIGH_WATER) ? OUT_QUOTA_BUSY : OUT_QUOTA_NORMAL;
    for (i = 0; i < quota && cdcOutEp; i++)
    {
        cap = cdcOutMaxPkt < 64 ? cdcOutMaxPkt : 64;
        len = uart1UpPeek(cdcScratch, cap);
        if (len == 0) break;
        s = usbHostBulkTransfer(cdcOutEp, 0, cdcOutTog, cdcScratch, len);
        if (s != 0) break;                 /* NAK/error: peek stayed put, retry */
        cdcOutTog ^= 1;
        uart1UpConsume(len);               /* commit only after ACK */
    }

    /* ---- 2. Kick the UART1 TX interrupt for downstream bytes ----------- */
    uart1TxKick();

    /* ---- 3. DOWNSTREAM: USB bulk IN -> dnRing (never direct to UART) ---- */
    /* Back-pressure: require room for a full max-packet; otherwise a single
     * IN would have to drop the remainder. No byte is ever discarded here. */
    if (cdcInEp && uart1DnFree() >= IN_MIN_FREE &&
        (up < UP_HIGH_WATER || inStarve >= IN_STARVE_LIMIT))
    {
        inStarve = 0;
        s = usbHostBulkTransfer(cdcInEp, 1, cdcInTog, cdcScratch, cdcInMaxPkt);
        if (s <= 64)
        {
            cdcInTog ^= 1;
            start = (cdcChip == CDC_CHIP_FT232) ? 2 : 0; /* FTDI status bytes */
            if (s > start)
                uart1DnPut(cdcScratch + start, s - start);
        }
    }
    else if (inStarve < IN_STARVE_LIMIT)
    {
        inStarve++;                        /* anti-starvation for G-code downlink */
    }

    uart1TxKick();                         /* dispatch bytes just queued */
}

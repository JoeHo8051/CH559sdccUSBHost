/*
 * uart.c - UART1 (115200 8N1) interrupt-driven physical layer for the
 *          USB <-> UART bridge on CH559.
 *
 * Replaces the original UART0 / 0xFE protocol-frame output AND the previous
 * fully-polled UART1 implementation.
 *
 * Why interrupts are mandatory here:
 *   115200 8N1 -> one byte every 86.8us, the RX FIFO is only 8 bytes deep
 *   (~0.69ms to overflow). A USB host transaction busy-waits up to 200us,
 *   enumeration takes milliseconds, and the old uart1TxBytes() blocked for
 *   up to 64*86.8us = 5.6ms waiting for the TX FIFO to empty. Polling the
 *   RX FIFO once per main loop therefore loses bytes at the hardware level,
 *   before any software ring can help.
 *
 * The ISR is kept deliberately tiny: FIFO <-> ring byte copies only, no USB
 * work, no function calls, no waiting. USB host traffic stays in the
 * foreground as a cooperative state machine (see cdc_bridge.c).
 */

#include <stdint.h>
#include "CH559.h"
#include "util.h"
#include "uart.h"

/*
 * The ISR entry itself lives in main.c: SDCC 4.2 (mcs51) only emits the full
 * interrupt vector table in the translation unit that contains main(), so an
 * __interrupt function in a separately compiled module would have NO vector
 * and the UART1 IRQ (INT_NO_UART1=10, vector 0x53) would jump into CSEG code.
 * main.c's ISR simply calls uart1ISRPoll() below.
 */

#ifndef FREQ_SYS
#define FREQ_SYS 48000000
#endif

#define UP_MASK          (UP_RING_SIZE - 1)   /* 0xFF */
#define DN_MASK          (DN_RING_SIZE - 1)   /* 0x7F */
#define UART_FIFO_DEPTH  8                    /* CH559 UART1 FIFO depth */
#define IER_PIN_MODE     bIER_PIN_MOD1        /* 010 => RXD1=P2.6 TXD1=P2.7 */

/* ---- lock-free rings: single producer / single consumer ---------------- */
__xdata volatile unsigned char upRing[UP_RING_SIZE];
__xdata volatile unsigned char upHead = 0;   /* written by ISR,  read by fg */
__xdata volatile unsigned char upTail = 0;   /* written by fg,   read by ISR */
__xdata volatile unsigned char dnRing[DN_RING_SIZE];
__xdata volatile unsigned char dnHead = 0;   /* written by fg,   read by ISR */
__xdata volatile unsigned char dnTail = 0;   /* written by ISR,  read by fg */

__xdata volatile unsigned int  upOverflow = 0; /* upRing full -> byte dropped */
__xdata volatile unsigned int  lineErr   = 0;  /* framing/parity/overrun    */

/* ------------------------------------------------------------------------- *
 * UART1 interrupt body, called by the ISR entry in main.c
 * (INT_NO_UART1 = 10, vector 0x53). High priority via bIP_UART1 so USB
 * polling can never delay RX draining.
 * RX FIFO trigger level = 00 (1 byte): an ISR fires every ~87us, costing a
 * few microseconds at 48MHz -- cheap insurance against FIFO overrun.
 * ------------------------------------------------------------------------- */
void uart1ISRPoll(void)
{
    unsigned char iir, b, next, n;

    for (;;)
    {
        iir = SER1_IIR & MASK_U1_IIR_INT;
        if (iir == U1_INT_NO_INTER) break;

        if (iir == U1_INT_RECV_RDY || iir == U1_INT_RECV_TOUT)
        {
            /* Drain the whole FIFO. Reading SER1_FIFO clears DATA_RDY. */
            while (SER1_LSR & bLSR_DATA_RDY)
            {
                b = SER1_FIFO;
                next = (unsigned char)(upHead + 1);   /* 256-byte wrap */
                if (next != upTail)
                {
                    upRing[upHead] = b;
                    upHead = next;
                }
                else
                {
                    if (upOverflow != 0xFFFF) upOverflow++;
                }
            }
        }
        else if (iir == U1_INT_THR_EMPTY)
        {
            /* THR empty means the TX FIFO is empty: push up to one FIFO
             * depth, then let the hardware interrupt us again. */
            n = 0;
            while (n < UART_FIFO_DEPTH && dnTail != dnHead)
            {
                SER1_FIFO = dnRing[dnTail];
                dnTail = (dnTail + 1) & DN_MASK;
                n++;
            }
            /* Level-triggered THR interrupt would storm on an empty ring. */
            if (dnTail == dnHead) SER1_IER &= ~bIER_THR_EMPTY;
        }
        else if (iir == U1_INT_LINE_STAT)
        {
            b = SER1_LSR;          /* read LSR to clear error flags */
            if (lineErr != 0xFFFF) lineErr++;
        }
        else
        {
            break;                 /* modem change / unused sources */
        }
    }
}

/* ------------------------------------------------------------------------- *
 * Pin mapping (CH559.h, "UART1/iRS485 Registers"):
 *   bIER_PIN_MOD1=1, bIER_PIN_MOD0=0  =>  RXD1=P2.6, TXD1=P2.7
 * SER1_DLL/DLM/DIV are only writable while bLCR_DLAB=1.
 * ------------------------------------------------------------------------- */
void initUART1(unsigned long baud)
{
    unsigned long divisor;

    P2_DIR |= bTXD1;          /* P2.7 TXD1 output */
    P2_DIR &= ~bRXD1;         /* P2.6 RXD1 input  */
    P2_PU  |= bRXD1;          /* pull-up on RXD1  */

    SER1_LCR = bLCR_DLAB;
    SER1_DIV = 1;             /* prescaler = 1 */

    divisor = (((unsigned long)FREQ_SYS / 8) + baud / 2) / baud;
    if (divisor == 0) divisor = 1;
    if (divisor > 0xFFFF) divisor = 0xFFFF;
    SER1_DLL = (unsigned char)(divisor & 0xFF);
    SER1_DLM = (unsigned char)(divisor >> 8);
    /* 48MHz / 8 / 1 / 115200 = 52.083 -> 52 -> 115384 bps (0.16% error) */

    SER1_LCR = 0x03;                       /* 8N1, DLAB=0 */
    /* FIFO on, RX trigger = 1 byte, clear both FIFOs */
    SER1_FCR = bFCR_FIFO_EN | bFCR_T_FIFO_CLR | bFCR_R_FIFO_CLR;
    SER1_MCR = 0;                          /* no auto flow control */

    SER1_IER = IER_PIN_MODE | bIER_RECV_RDY;  /* RX IRQ on, TX IRQ armed on demand */
    IP_EX   |= bIP_UART1;                    /* UART1 high priority */
    IE_UART1 = 1;
    EA       = 1;
}

/* ---- foreground helpers ------------------------------------------------ */

void uart1TxKick(void)
{
    if (dnHead == dnTail) return;
    /* SER1_IER is read-modify-written by both sides: mask briefly. */
    EA = 0;
    SER1_IER |= bIER_THR_EMPTY;
    EA = 1;
}

unsigned char uart1DnFree(void)
{
    return (unsigned char)((DN_RING_SIZE - 1) - ((dnHead - dnTail) & DN_MASK));
}

unsigned char uart1DnPut(unsigned char __xdata *buf, unsigned char len)
{
    unsigned char n = 0, next;

    while (n < len)
    {
        next = (dnHead + 1) & DN_MASK;
        if (next == dnTail) break;         /* should not happen: fg checks free */
        dnRing[dnHead] = buf[n++];
        dnHead = next;
    }
    return n;
}

unsigned char uart1UpCount(void)
{
    return (unsigned char)(upHead - upTail);
}

/* Copy out without consuming. bulk OUT must succeed before uart1UpConsume(). */
unsigned char uart1UpPeek(unsigned char __xdata *buf, unsigned char cap)
{
    unsigned char n = 0, t = upTail;

    while (n < cap && t != upHead)
    {
        buf[n++] = upRing[t];
        t = (unsigned char)(t + 1);
    }
    return n;
}

void uart1UpConsume(unsigned char n)
{
    upTail = (unsigned char)(upTail + n);
}

unsigned int uart1GetOverflow(void) { return upOverflow; }
unsigned int uart1GetLineErr(void)  { return lineErr; }

/* ---- Legacy protocol frames: intentionally disabled in bridge mode ------ */

void processUart(void)
{
    /* UART1 is interrupt driven; nothing to do in the foreground. */
}

void sendProtocolMSG(unsigned char msgtype, unsigned short length, unsigned char type,
                     unsigned char device, unsigned char endpoint,
                     unsigned char __xdata *msgbuffer)
{
    msgtype; length; type; device; endpoint; msgbuffer;
}

void sendHidPollMSG(unsigned char msgtype, unsigned short length, unsigned char type,
                    unsigned char device, unsigned char endpoint,
                    unsigned char __xdata *msgbuffer,
                    unsigned char idVendorL, unsigned char idVendorH,
                    unsigned char idProductL, unsigned char idProductH)
{
    msgtype; length; type; device; endpoint; msgbuffer;
    idVendorL; idVendorH; idProductL; idProductH;
}

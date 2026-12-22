#ifndef __uart_H__
#define __uart_H__

/* ------------------------------------------------------------------------- *
 * CH559 UART1 (16C550 style, 8-byte FIFO) for the USB <-> UART bridge.
 *   RXD1 = P2.6, TXD1 = P2.7   (SER1_IER pin mode 010)
 *   8 data bits, 1 stop bit, no parity, FIFO enabled
 *   baud = FREQ_SYS / 8 / SER1_DIV / divisor   (CH559 datasheet 13.3)
 *
 * ASYNC MODEL (foreground/background, no RTOS):
 *   Background = UART1 ISR, the only truly asynchronous part. It moves bytes
 *                between the hardware FIFO and two lock-free software rings.
 *   Foreground = cdcBridgePoll() cooperative non-blocking state machine.
 *
 *   upRing: UART1 RX (ISR) -> USB bulk OUT (foreground), 256 bytes
 *   dnRing: USB bulk IN (foreground) -> UART1 TX (ISR), 128 bytes
 *
 * Single-producer / single-consumer, 8-bit indices are atomic on 8051, so no
 * interrupt masking is needed on the data path (only uart1TxKick masks EA).
 * ------------------------------------------------------------------------- */

#define UP_RING_SIZE   256       /* UART -> USB, must be 256 for 8-bit wrap */
#define DN_RING_SIZE   128       /* USB -> UART, power of two */
#define UP_HIGH_WATER  192       /* 75%: throttle downstream, prioritise up */

void initUART1(unsigned long baud);
void uart1ISRPoll(void);                     /* ISR body, called from main.c */

/* Foreground API --------------------------------------------------------- */
void          uart1TxKick(void);                 /* re-arm TX FIFO interrupt */
unsigned char uart1DnFree(void);                 /* free slots in dnRing     */
unsigned char uart1DnPut(unsigned char __xdata *buf, unsigned char len);
unsigned char uart1UpCount(void);                /* bytes pending upstream   */
/* Peek does NOT advance the tail; consume() only after a successful bulk OUT.
 * This makes NAK/timeout retry lossless without any tail rollback race. */
unsigned char uart1UpPeek(unsigned char __xdata *buf, unsigned char cap);
void          uart1UpConsume(unsigned char n);
unsigned int  uart1GetOverflow(void);            /* diagnostic: upRing drops */
unsigned int  uart1GetLineErr(void);             /* diagnostic: LSR errors   */

/* ------------------------------------------------------------------------- *
 * Legacy HID protocol frame API.
 * The original project reported HID events as 0xFE ... frames on UART0.
 * In bridge mode UART1 carries ONLY raw pass-through data, so these are
 * deliberately no-ops (kept so the existing enumeration code still links).
 * ------------------------------------------------------------------------- */
#define MSG_TYPE_CONNECTED      0x01
#define MSG_TYPE_DISCONNECTED   0x02
#define MSG_TYPE_ERROR          0x03
#define MSG_TYPE_DEVICE_POLL    0x04
#define MSG_TYPE_DEVICE_STRING  0x05
#define MSG_TYPE_DEVICE_INFO    0x06
#define MSG_TYPE_HID_INFO       0x07
#define MSG_TYPE_STARTUP        0x08

void processUart(void);
void sendHidPollMSG(unsigned char msgtype, unsigned short length, unsigned char type, unsigned char device, unsigned char endpoint, unsigned char __xdata *msgbuffer,unsigned char idVendorL,unsigned char idVendorH,unsigned char idProductL,unsigned char idProductH);
void sendProtocolMSG(unsigned char msgtype, unsigned short length, unsigned char type, unsigned char device, unsigned char endpoint, unsigned char __xdata *msgbuffer);

#endif

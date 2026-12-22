typedef unsigned char *PUINT8;
typedef unsigned char __xdata *PUINT8X;
typedef const unsigned char __code *PUINT8C;
typedef unsigned char __xdata UINT8X;
typedef unsigned char  __data             UINT8D;

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "CH559.h"
#include "util.h"
#include "USBHost.h"
#include "cdc_bridge.h"
#include "uart.h"

SBIT(LED, 0x90, 6);

/*
 * UART1 ISR entry. Must be in the SAME translation unit as main(): SDCC 4.2
 * only emits the interrupt vector table (a list of reti/.ds 7 slots) in the
 * module containing main(), and only fills in the LJMP for ISRs it can see
 * there. INT_NO_UART1 = 10 -> vector 0x03 + 10*8 = 0x53.
 * Keep it minimal: one call to the ring/FIFO worker in uart.c.
 */
void uart1ISR(void) __interrupt(INT_NO_UART1)
{
    uart1ISRPoll();
}

/*
 * CH559 USB Host <-> UART1 transparent bridge.
 *
 * USB side : CH340 / CH341 / CH343 / FT232 / CP210x / standard CDC ACM
 * UART side: UART1, 115200 8N1, RXD1=P2.6 TXD1=P2.7
 *
 * No protocol framing on UART1: bulk IN bytes go straight to TX,
 * RX bytes go straight to bulk OUT (see cdcBridgePoll()).
 */
void main()
{
    unsigned char s, hubTick = 0;
    initClock();
    initUART1(UART1_BAUD);   /* also enables the UART1 RX/TX ISRs */
    DEBUG_OUT("Startup\n");
    resetHubDevices(0);
    resetHubDevices(1);
    initUSB_Host();
    DEBUG_OUT("Ready\n");
    while(1)
    {
        if(!(P4_IN & (1 << 6)))
            runBootloader();

        /* Data path first: bounded, non-blocking cooperative steps. */
        cdcBridgePoll();

        /* Enumeration can take milliseconds. Throttle it to 1/32 of the
         * loops so it can never monopolise the foreground; the UART ISR
         * keeps collecting bytes throughout enumeration anyway. */
        if ((hubTick++ & 0x1F) == 0)
            s = checkRootHubConnections(); /* detect / enumerate / detach */
        s;
        /* processUart() and pollHIDdevice() intentionally disabled:
         * UART1 is interrupt driven, HID frames would pollute the stream. */
    }
}

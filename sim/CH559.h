/* sim/CH559.h - native 编译用的 CH559 寄存器桩
 * 只覆盖 cdc_bridge.c / uart.c 实际用到的符号；硬件访问点在 patch_uart.py
 * 中被替换为 sim_hw_*() 桩函数。 */
#ifndef __SIM_CH559_H__
#define __SIM_CH559_H__

#include <stdint.h>

/* SDCC 存储类 / 中断属性在 native gcc 下抹掉 */
#define __xdata
#define __code
#define __idata
#define __data
#define __at(n)
#define __interrupt(n)
#define __using(n)
#define SBIT(name, addr, bit)
#define SFR(name, addr)
#define SFR16(name, addr)

#define bTXD1             0x80
#define bRXD1             0x40
#define bLCR_DLAB         0x80
#define bFCR_FIFO_EN      0x01
#define bFCR_T_FIFO_CLR   0x04
#define bFCR_R_FIFO_CLR   0x02
#define bIER_PIN_MOD1     0x20
#define bIER_RECV_RDY     0x01
#define bIER_THR_EMPTY    0x02
#define bIP_UART1         0x10
#define bLSR_DATA_RDY     0x01

#define MASK_U1_IIR_INT   0x0F
#define U1_INT_NO_INTER   0x01
#define U1_INT_RECV_RDY   0x04
#define U1_INT_RECV_TOUT  0x0C
#define U1_INT_THR_EMPTY  0x02
#define U1_INT_LINE_STAT  0x06
#define INT_NO_UART1      10

/* 仅 initUART1() 会写这些；模拟中不调用它，但保留变量以免链接失败 */
extern volatile unsigned char SER1_LCR, SER1_DIV, SER1_DLL, SER1_DLM;
extern volatile unsigned char SER1_FCR, SER1_MCR, SER1_IER;
extern volatile unsigned char P2_DIR, P2_PU, IP_EX, IE_UART1, EA;

/* 由 virtual_cp2102.c 实现的硬件访问桩 */
unsigned char sim_hw_iir(void);
unsigned char sim_hw_lsr(void);
unsigned char sim_hw_rx_ready(void);
unsigned char sim_hw_rx_pop(void);
void          sim_hw_tx_push(unsigned char b);
void          sim_hw_tx_irq_enable(void);
void          sim_hw_tx_irq_disable(void);

#endif

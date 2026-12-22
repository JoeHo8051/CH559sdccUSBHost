/* sim/sim_platform.h - 虚拟设备与测试框架公共接口 */
#ifndef SIM_PLATFORM_H
#define SIM_PLATFORM_H

#include <stdint.h>
#include <stdio.h>

typedef struct {
    unsigned char  enabled;      /* IFC_ENABLE 后为 1 */
    unsigned long  baud;         /* SET_BAUDRATE LE32 解码结果 */
    unsigned short lineCtl;      /* SET_LINE_CTL wValue */
    unsigned short mhs;          /* SET_MHS wValue */
    unsigned char  purged;       /* PURGE_ALL 次数 */
    unsigned char  inTog, outTog;/* 设备侧期望的 DATA0/DATA1 */
} Cp2102Dev;

typedef struct {
    unsigned char  reqType, req;
    unsigned short wValue, wIndex, len;
    unsigned char  data[8];
} CtrlReq;

#define CTRL_LOG_MAX 64
extern CtrlReq    g_ctrlLog[CTRL_LOG_MAX];
extern int        g_ctrlLogN;
extern Cp2102Dev  g_dev;

/* 数据注入 / 收集
 *   sim_dev_feed  : ESP32 -> CP2102 UART RX -> CH559 bulk IN（下行 G-code）
 *   sim_grbl_feed : Grbl  -> CH559 UART1 RX -> bulk OUT（上行 ok/状态）
 *   sim_grbl_rx   : CH559 UART1 TX -> Grbl 收到的下行字节
 *   sim_esp_rx    : CH559 bulk OUT -> ESP32 收到的上行字节
 */
void sim_dev_feed(const unsigned char *buf, int n);
void sim_grbl_feed(const unsigned char *buf, int n);
const unsigned char *sim_grbl_rx(int *n);
const unsigned char *sim_esp_rx(int *n);
int  sim_dev_pending(void);
int  sim_grbl_pending(void);
void sim_force_out_nak(int n);
void sim_reset(void);
void sim_tick(void);
int  sim_bulk_in_calls(void);
int  sim_bulk_out_calls(void);
int  sim_toggle_errors(void);
const char *sim_txn_trace(int *n);   /* 'I'=bulk IN, 'O'=bulk OUT 调用顺序 */

extern int g_fail, g_checks;
#define CHECK(cond, msg) do {                                              \
    g_checks++;                                                            \
    if (!(cond)) { g_fail++; printf("    [FAIL] %s (line %d)\n", msg, __LINE__); } \
} while (0)

#endif

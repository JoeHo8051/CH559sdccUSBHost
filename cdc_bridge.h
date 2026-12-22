#ifndef __CDC_BRIDGE_H__
#define __CDC_BRIDGE_H__

/*
 * cdc_bridge.h - USB CDC / USB-UART chip host driver for the CH559
 *
 * Supported devices (auto-detected by VID/PID + interface class):
 *   CH340 / CH340K / CH341 (WCH, vendor protocol)
 *   CH343 / CH342 / CH910x (WCH, standard CDC-ACM)
 *   FT232 / FT232R / FT-X  (FTDI, vendor protocol)
 *   CP210x                 (Silicon Labs, vendor protocol)
 *   Standard CDC ACM       (class 0x02 / 0x0A)
 *
 * Data path:  USB bulk IN  -> UART1 TX   (raw bytes)
 *             UART1 RX     -> USB bulk OUT (raw bytes)
 */

/* Both ends of the bridge run at 115200 8N1 by default. */
#define UART1_BAUD      115200UL
#define CDC_BAUD        115200UL

/* Chip types */
#define CDC_CHIP_ACM      0   /* standard CDC ACM, includes CH343 */
#define CDC_CHIP_CH34X    1   /* CH340 / CH340K / CH341 */
#define CDC_CHIP_FT232    2   /* FTDI */
#define CDC_CHIP_CP210X   3   /* Silicon Labs CP2102 / CP2102N / CP2103/4/5/8 (AN571) */

/* CP2101/2/3 内部按 AN205 的离散速率分频；Linux cp210x 把 115200 映射为
 * 117028 后再下发 SET_BAUDRATE。默认关（直接发 115200，由设备自行映射），
 * 真机若发现累计误差偏大可置 1 做 A/B 对比。 */
#ifndef CP2102_AN205_COMPAT
#define CP2102_AN205_COMPAT 0
#endif

void cdcDeviceReset(unsigned char rootHubIndex);
void cdcIdentifyChip(unsigned short vid, unsigned short pid);
void cdcCollectEndpoint(unsigned char rootHubIndex, unsigned char itfClass,
                        unsigned char epAddr, unsigned char attributes,
                        unsigned char maxPacket);
unsigned char cdcDeviceConfig(unsigned char rootHubIndex, unsigned char devAddr);
void cdcBridgePoll(void);
unsigned char cdcIsReady(void);

#endif

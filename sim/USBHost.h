/* sim/USBHost.h - native 编译用桩，只暴露 cdc_bridge.c 用到的 API */
#ifndef __USBHOST_H__
#define __USBHOST_H__
#include <stdint.h>

#define USB_ENDP_TYPE_MASK   0x03
#define USB_ENDP_TYPE_BULK   0x02
#define USB_ENDP_DIR_MASK    0x80

unsigned char usbHostCtrlRequest(unsigned char reqType, unsigned char req,
                                 unsigned short wValue, unsigned short wIndex,
                                 unsigned char *buf, unsigned short len);
unsigned char usbHostBulkTransfer(unsigned char ep, unsigned char dirIn,
                                  unsigned char tog,
                                  unsigned char *buf, unsigned char len);
void selectHubPort(unsigned char rootHubIndex, unsigned char HubPortIndex);
#endif

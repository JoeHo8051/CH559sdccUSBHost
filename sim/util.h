/* sim/util.h - native 编译用桩 */
#ifndef __UTIL_H__
#define __UTIL_H__
#define DEBUG_OUT(...) (void)0
void initClock(void);
void delayUs(unsigned short n);
void delay(unsigned short n);
#endif

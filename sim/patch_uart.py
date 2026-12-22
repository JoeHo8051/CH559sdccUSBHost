#!/usr/bin/env python3
"""把 _build/uart.c 中的 7 处 CH559 SFR 访问替换为模拟器桩函数。

仅替换硬件访问点，环形缓冲 / 中断处理 / 前台 API 的业务逻辑保持与
工程源码逐字节一致。任何一处未命中都视为构建失败，避免"模拟跑了旧代码"。
"""
import sys

REPLACEMENTS = [
    ("        iir = SER1_IIR & MASK_U1_IIR_INT;",
     "        iir = sim_hw_iir();"),
    ("            while (SER1_LSR & bLSR_DATA_RDY)",
     "            while (sim_hw_rx_ready())"),
    ("                b = SER1_FIFO;",
     "                b = sim_hw_rx_pop();"),
    ("                SER1_FIFO = dnRing[dnTail];",
     "                sim_hw_tx_push(dnRing[dnTail]);"),
    ("            if (dnTail == dnHead) SER1_IER &= ~bIER_THR_EMPTY;",
     "            if (dnTail == dnHead) sim_hw_tx_irq_disable();"),
    ("            b = SER1_LSR;          /* read LSR to clear error flags */",
     "            b = sim_hw_lsr();      /* read LSR to clear error flags */"),
    ("    SER1_IER |= bIER_THR_EMPTY;",
     "    sim_hw_tx_irq_enable();"),
]

def main(path):
    src = open(path, encoding="utf-8").read()
    for old, new in REPLACEMENTS:
        n = src.count(old)
        if n != 1:
            print("patch_uart.py: expected exactly 1 match, got %d for:\n  %s" % (n, old))
            return 1
        src = src.replace(old, new)
    open(path, "w", encoding="utf-8").write(src)
    print("patch_uart.py: %d hardware access points stubbed" % len(REPLACEMENTS))
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))

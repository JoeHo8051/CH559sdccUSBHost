# CP2102 驱动 + 异步桥 模拟器
# 编译对象：工程真实源码 ../cdc_bridge.c（原样）与 ../uart.c
#          （仅 7 处 SFR 访问由 patch_uart.py 替换为桩函数）
# CH559.h / util.h / USBHost.h 由本目录的同名桩覆盖。
CC      = gcc
CFLAGS  = -std=c99 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-value \
          -I. -I_build
BUILD   = _build
BRIDGE  = $(BUILD)/cdc_bridge.c
UART    = $(BUILD)/uart.c
SRC     = $(BRIDGE) $(UART) virtual_cp2102.c sim_main.c

.PHONY: all run clean

all: cp2102_sim

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/cdc_bridge.c: ../cdc_bridge.c | $(BUILD)
	cp $< $@
$(BUILD)/cdc_bridge.h: ../cdc_bridge.h | $(BUILD)
	cp $< $@
$(BUILD)/uart.h: ../uart.h | $(BUILD)
	cp $< $@
$(BUILD)/uart.c: ../uart.c patch_uart.py $(BUILD)/uart.h | $(BUILD)
	cp ../uart.c $@
	python3 patch_uart.py $@

cp2102_sim: $(SRC) $(BUILD)/cdc_bridge.h $(BUILD)/uart.h \
            sim_platform.h CH559.h util.h USBHost.h
	$(CC) $(CFLAGS) $(SRC) -o $@

run: cp2102_sim
	./cp2102_sim

clean:
	rm -rf $(BUILD) cp2102_sim

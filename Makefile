# CH559 USB Host <-> UART1 @ 115200 transparent bridge
# Linux / macOS build (Windows users can keep using compile.bat)
# Requires: sdcc >= 4.0 (packihx / makebin come with it)

TARGET      = CH559USB
XRAM_SIZE   = 0x0800
XRAM_LOC    = 0x0600
CODE_SIZE   = 0xEFFF
FREQ_SYS    = 48000000

CC          = sdcc
PACKIHX     = packihx
MAKEBIN     = makebin

CFLAGS      = -mmcs51 --model-large --xram-size $(XRAM_SIZE) \
              --xram-loc $(XRAM_LOC) --code-size $(CODE_SIZE) \
              -DFREQ_SYS=$(FREQ_SYS)
OBJS        = main.rel util.rel USBHost.rel uart.rel cdc_bridge.rel

.PHONY: all clean

all: $(TARGET).hex $(TARGET).bin

%.rel: %.c
	$(CC) -c $(CFLAGS) $< -o $@

$(TARGET).ihx: $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $@

$(TARGET).hex: $(TARGET).ihx
	$(PACKIHX) $< > $@

$(TARGET).bin: $(TARGET).ihx
	$(MAKEBIN) -p $< $@

# NB: vectors.asm is a SOURCE file - never use a bare *.asm wildcard here.
clean:
	rm -f *.rel *.ihx *.hex *.bin *.lst *.rst *.sym *.lk *.map *.mem \
	      main.asm util.asm USBHost.asm uart.asm cdc_bridge.asm

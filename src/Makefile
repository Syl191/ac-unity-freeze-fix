PS5_HOST ?= ps5
PS5_PORT ?= 9021

# 1: also tell the game that there is no network. 0: freeze fix only.
OFFLINE_MODE ?= 1

ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif

ELF  := acunity_freeze_fix.elf
SRCS := main.c game.c freeze.c offline.c patch.c pt.c log.c

all: $(ELF)

$(ELF): $(SRCS) $(wildcard *.h)
	$(CC) -Wall -Wextra -Werror -O2 -DOFFLINE_MODE=$(OFFLINE_MODE) -o $@ $(SRCS)
	$(STRIP) --strip-all $@

# Only needed after a change in fastlen.S.
fastlen_code.h: fastlen.S
	$(CC) -c -o fastlen.o $<
	$(OBJCOPY) -O binary -j .text fastlen.o fastlen.bin
	{ echo "/* Generated from fastlen.S by the Makefile. */"; \
	  echo "static const uint8_t g_fastlen[] = {"; \
	  od -An -v -tx1 fastlen.bin | sed 's/ \(..\)/ 0x\1,/g'; \
	  echo "};"; } > $@
	rm -f fastlen.o fastlen.bin

clean:
	rm -f $(ELF)

test: $(ELF)
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $^

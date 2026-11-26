# Cross-Platform Makefile for QNX SDP 8.0 (qcc) and POSIX Hosts (gcc/clang)

TARGET   := qnx-rt-watch
SRC      := src/qnx_rt_watch.c
CFLAGS   := -std=c11 -O2 -Wall -Wextra -Werror

.PHONY: all qnx-x86_64 qnx-aarch64 host clean

# Default: build for QNX 8.0 x86_64 QEMU target
all: qnx-x86_64

qnx-x86_64:
	qcc -Vgcc_ntox86_64 $(CFLAGS) $(SRC) -o $(TARGET)-x86_64 -lm

qnx-aarch64:
	qcc -Vgcc_ntoaarch64le $(CFLAGS) $(SRC) -o $(TARGET)-aarch64 -lm

host:
	gcc $(CFLAGS) $(SRC) -o $(TARGET) -lm

clean:
	rm -f $(TARGET) $(TARGET)-x86_64 $(TARGET)-aarch64

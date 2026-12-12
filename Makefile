# Cross-Platform Makefile for QNX SDP 8.0 (qcc), POSIX Hosts (gcc/clang), and Windows (zig cc / mingw)

TARGET   := qnx-rt-watch
SRC      := src/qnx_rt_watch.c
CFLAGS   := -std=c11 -O2 -Wall -Wextra -Werror

.PHONY: all qnx-x86_64 qnx-aarch64 host win test clean

# Default: build for QNX 8.0 x86_64 QEMU target
all: qnx-x86_64

qnx-x86_64:
	qcc -Vgcc_ntox86_64 $(CFLAGS) $(SRC) -o $(TARGET)-x86_64 -lm

qnx-aarch64:
	qcc -Vgcc_ntoaarch64le $(CFLAGS) $(SRC) -o $(TARGET)-aarch64 -lm

host:
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) -lm

win:
	zig cc $(CFLAGS) $(SRC) -o $(TARGET).exe

test: host
	./$(TARGET) --samples 100 --period-us 1000 --histogram
	./$(TARGET) --samples 100 --period-us 1000 --json
	./$(TARGET) --samples 20 --period-us 1000 --csv
	python3 tools/rt_watch_bench.py --samples 50 --period-us 2000

clean:
	rm -f $(TARGET) $(TARGET).exe $(TARGET)-x86_64 $(TARGET)-aarch64

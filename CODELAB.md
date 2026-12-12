# Codelab: Building a Zero-Dependency Real-Time Jitter Profiler on QNX 8.0 (QEMU)

> **Target Track**: QNX Global Hackathon — Developer Tooling ($4,000) & Best Codelab / Tutorial ($3,500)

## What You Will Build
In 15 minutes, you will cross-compile a deterministic ISO C11 POSIX real-time timer jitter profiler (`qnx-rt-watch`), deploy it onto a **QNX Neutrino 8.0 QEMU virtual machine**, verify `SCHED_FIFO` priority behavior with ASCII histograms and CSV logs, and wire JSON telemetry into CI/CD real-time regression gates.

---

## Step 1. Source QNX SDP 8.0 Environment
```bash
source ~/qnx800/qnxsdp-env.sh
qcc -V   # Verify gcc_ntox86_64 and gcc_ntoaarch64le toolchains
```

## Step 2. Cross-Compile `qnx-rt-watch`
```bash
make qnx-x86_64
# Produces: ./qnx-rt-watch-x86_64 (zero external dependencies beyond libc & libm)
# For ARM64 targets (Raspberry Pi 4 / QEMU aarch64):
make qnx-aarch64
```

*(Optional host verification without QNX SDP installed: run `make CC=gcc host` on Linux/macOS or `zig cc -std=c11 -O2 -Wall -Wextra -Werror src/qnx_rt_watch.c -o qnx-rt-watch.exe` on Windows.)*

## Step 3. Deploy & Execute Inside QNX 8.0 QEMU VM
```bash
scp -P 2222 qnx-rt-watch-x86_64 qnxuser@127.0.0.1:/tmp/qnx-rt-watch
ssh -p 2222 qnxuser@127.0.0.1 "/tmp/qnx-rt-watch --samples 1000 --period-us 1000 --priority 30 --histogram"
ssh -p 2222 qnxuser@127.0.0.1 "/tmp/qnx-rt-watch --samples 1000 --period-us 1000 --priority 30 --json" > qnx_report.json
ssh -p 2222 qnxuser@127.0.0.1 "/tmp/qnx-rt-watch --samples 200 --period-us 1000 --priority 30 --csv" > qnx_jitter.csv
```

## Step 4. Compare QNX `SCHED_FIFO` vs General-Purpose OS Jitter
Run the Python companion (`tools/rt_watch_bench.py`) on your host OS and compare `p99_us` / `max_us` side by side against your QNX 8.0 JSON report:
```bash
python tools/rt_watch_bench.py --samples 300 --period-us 1000 --compare-json qnx_report.json
```
- **Host OS (non-RT)**: Typical `p99` 1,000–15,000 us under background load.
- **QNX Neutrino 8.0 (`SCHED_FIFO`, priority 30)**: Deterministic sub-100 us `p99` wakeup consistency using `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)`.

## Step 5. CI/CD Real-Time Regression Gate
Integrate `--fail-on-breach` and `--json` into automated hardware-in-the-loop (HIL) pipelines to fail builds whenever `sla_breaches > 0`:
```bash
/tmp/qnx-rt-watch --samples 1000 --period-us 1000 --priority 30 --warn-us 250 --fail-on-breach
echo "Exit code: $?"  # 0 = PASS, 2 = SLA BREACH DETECTED
```

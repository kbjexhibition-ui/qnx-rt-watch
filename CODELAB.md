# Codelab: Building a Zero-Dependency Real-Time Jitter Profiler on QNX 8.0 (QEMU)

> **Target Track**: BlackBerry QNX Global Hackathon — Developer Tooling ($4,000) & Best Codelab / Tutorial ($3,500)

## What You Will Build
In 15 minutes, you will cross-compile a deterministic C11 POSIX real-time timer jitter profiler (`qnx-rt-watch`), deploy it onto a free **QNX Neutrino 8.0 QEMU virtual machine**, verify `SCHED_FIFO` priority behavior under load, and capture JSON telemetry for CI/CD real-time regression gates.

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
```

## Step 3. Deploy & Execute Inside QNX 8.0 QEMU VM
```bash
scp -P 2222 qnx-rt-watch-x86_64 qnxuser@127.0.0.1:/tmp/qnx-rt-watch
ssh -p 2222 qnxuser@127.0.0.1 "/tmp/qnx-rt-watch --samples 1000 --period-us 1000 --priority 30 --json"
```

## Step 4. Compare QNX `SCHED_FIFO` vs General-Purpose OS Jitter
Run the Python companion (`python tools/rt_watch_bench.py`) on your host OS and compare `p99_us` / `max_us` against QNX 8.0's deterministic microkernel wakeup profile:
- **Host OS (non-RT)**: Typical `p99` 1,500–15,000 us under background load.
- **QNX Neutrino 8.0 (`SCHED_FIFO`, priority 30)**: Deterministic sub-100 us `p99` wakeup consistency with `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)`.

## Step 5. CI/CD Real-Time Regression Gate
Integrate `--json` output into automated hardware-in-the-loop (HIL) pipelines to fail builds whenever `sla_breaches > 0`.

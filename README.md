# qnx-rt-watch

**Deterministic Real-Time Scheduling Jitter & Latency Profiler CLI for QNX Neutrino 8.0 (x86_64 / aarch64) + Reproducible 5-Step QEMU Codelab**

Built for the **QNX Global Hackathon** (Developer Tooling & Best Codelab / Tutorial).

---

## Overview

`qnx-rt-watch` is a zero-dependency ISO C11 real-time timer wake-up jitter profiler designed for **QNX Neutrino 8.0** microkernel targets (QEMU or hardware) with cross-platform host verification support (Linux, macOS, and Windows).

It measures sub-microsecond scheduling jitter across periodic wake-ups using:
- `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, ...)` on QNX Neutrino 8.0 / Linux to eliminate cumulative timer drift
- `sched_setscheduler(0, SCHED_FIFO, ...)` real-time FIFO priority pinning on QNX 8.0
- Zero third-party runtime dependencies (`libc` + `libm` only)
- Built-in **ASCII percentile histogram**, **JSON telemetry**, **per-sample CSV export**, and **CI/CD regression gate** (`--fail-on-breach`)

```text
+-------------------------------------------------------------------+
|                        qnx-rt-watch Flow                          |
+-------------------------------------------------------------------+
|  src/qnx_rt_watch.c (ISO C11, zero external deps)                 |
|     |-- QNX SDP 8.0 (qcc) --> qnx-rt-watch-x86_64 / aarch64       |
|     |-- POSIX Host (gcc)  --> qnx-rt-watch                        |
|     |-- Windows (zig cc)  --> qnx-rt-watch.exe                    |
|                                                                   |
|  Outputs:                                                         |
|     [1] Terminal Summary + ASCII Histogram (--histogram)          |
|     [2] Machine-Readable JSON Telemetry (--json)                  |
|     [3] Per-Sample Jitter CSV (--csv)                             |
|     [4] CI/CD Exit Code 2 on SLA Breach (--fail-on-breach)        |
|                                                                   |
|  Companion:                                                       |
|     tools/rt_watch_bench.py --compare-json <report.json>          |
+-------------------------------------------------------------------+
```

---

## Repository Structure

| Path | Description |
| --- | --- |
| `src/qnx_rt_watch.c` | Zero-dependency ISO C11 real-time jitter profiler CLI (QNX 8.0 / POSIX / Windows) |
| `Makefile` | Cross-compilation recipes for `qnx-x86_64`, `qnx-aarch64`, `host`, `win`, and `test` |
| `tools/rt_watch_bench.py` | Python host benchmark & side-by-side cross-OS JSON comparator |
| `CODELAB.md` | Complete 5-step QNX Neutrino 8.0 QEMU onboarding tutorial |
| `examples/` | Verified sample telemetry outputs (`sample_report.json`, `sample_jitter.csv`) |
| `.github/workflows/ci.yml` | Automated GitHub Actions CI building and testing the C11 binary & Python harness |

---

## Quick Start

### 1. Cross-Compile for QNX Neutrino 8.0 (QEMU / Hardware)

```bash
source ~/qnx800/qnxsdp-env.sh
make qnx-x86_64        # Produces ./qnx-rt-watch-x86_64
# or for ARM64 boards / QEMU aarch64:
make qnx-aarch64       # Produces ./qnx-rt-watch-aarch64
```

Deploy and run inside your QNX 8.0 QEMU VM (see [CODELAB.md](./CODELAB.md) for full steps):

```bash
scp -P 2222 qnx-rt-watch-x86_64 qnxuser@127.0.0.1:/tmp/qnx-rt-watch
ssh -p 2222 qnxuser@127.0.0.1 "/tmp/qnx-rt-watch --samples 1000 --period-us 1000 --priority 30 --histogram"
```

### 2. Local Host Verification (Linux / macOS)

```bash
make CC=gcc host
./qnx-rt-watch --samples 500 --period-us 1000 --warn-us 250 --histogram
```

### 3. Local Host Verification (Windows via `zig cc` or MinGW)

```powershell
zig cc -std=c11 -O2 -Wall -Wextra -Werror src/qnx_rt_watch.c -o qnx-rt-watch.exe
.\qnx-rt-watch.exe --samples 500 --period-us 1000 --warn-us 250 --histogram
```

### 4. Cross-OS Comparison with Python Companion

```bash
./qnx-rt-watch --samples 300 --period-us 1000 --json > examples/sample_report.json
python tools/rt_watch_bench.py --samples 300 --period-us 1000 --compare-json examples/sample_report.json
```

---

## CLI Options

| Flag | Default | Description |
| --- | --- | --- |
| `--samples N` | `500` | Number of periodic timer wake-ups |
| `--period-us US` | `1000` | Target wakeup interval in microseconds |
| `--priority P` | `20` | `SCHED_FIFO` real-time priority (applied on QNX Neutrino 8.0) |
| `--warn-us US` | `250` | SLA jitter threshold in microseconds |
| `--histogram` | off | Print 5-point ASCII percentile histogram (`min/p50/p95/p99/max`) |
| `--json` | off | Emit single-line JSON telemetry for CI/CD pipelines |
| `--csv` | off | Emit per-sample CSV (`sample_index,jitter_us,sla_breach`) |
| `--fail-on-breach` | off | Return exit code `2` when `sla_breaches > 0` |
| `-h`, `--help` | — | Display usage information |

---

## Sample Output

### Terminal Report + ASCII Histogram

```text
=== qnx-rt-watch Telemetry Report (QNX-Neutrino-8.0) ===
Samples       : 500 (period=1000 us, priority=30)
Min / Mean    : 0.42 us / 6.85 us
P50 / P95/P99 : 5.10 us / 18.40 us / 34.20 us
Max Jitter    : 52.10 us
SLA Breaches  : 0 / 500 (threshold > 250 us)

Jitter Percentile Histogram (us):
  min | #                                    0.42 us
  p50 | ####                                 5.10 us
  p95 | ############                        18.40 us
  p99 | ######################              34.20 us
  max | ################################    52.10 us
```

### JSON Telemetry (`--json`)

```json
{"platform":"QNX-Neutrino-8.0","samples":500,"period_us":1000,"priority":30,"min_us":0.42,"mean_us":6.85,"p50_us":5.10,"p95_us":18.40,"p99_us":34.20,"max_us":52.10,"sla_threshold_us":250,"sla_breaches":0}
```

### CI/CD Regression Gate

```bash
./qnx-rt-watch --samples 1000 --period-us 1000 --warn-us 250 --fail-on-breach
# Exits 0 if all wake-ups meet SLA, or exits 2 if any breach is detected.
```

---

## 5-Step QNX 8.0 QEMU Codelab

Follow the complete hands-on tutorial in **[CODELAB.md](./CODELAB.md)** to cross-compile, deploy to QNX 8.0 QEMU, compare real-time vs. general-purpose OS jitter, and wire automated regression gates.

## License

MIT License — see [LICENSE](./LICENSE).

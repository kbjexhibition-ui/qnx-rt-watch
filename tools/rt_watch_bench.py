# -*- coding: utf-8 -*-
"""
qnx-rt-watch Python Companion & Cross-OS Jitter Benchmark Harness
- QNX QEMU VM (via SSH) 또는 로컬 호스트에서 주기적 타이머 지터(us) 측정
- ASCII 히스토그램 + JSON 리포트 + SLA 통과 여부 자동 검증
"""
import argparse
import json
import math
import platform
import statistics
import time


def run_python_jitter_bench(samples: int = 300, period_us: int = 2000, warn_us: float = 500.0):
    period_ns = period_us * 1000
    next_wakeup = time.perf_counter_ns() + period_ns
    jitters_us = []

    for _ in range(samples):
        now = time.perf_counter_ns()
        rem_ns = next_wakeup - now
        if rem_ns > 0:
            time.sleep(rem_ns / 1e9)
        actual = time.perf_counter_ns()
        jitters_us.append(abs(actual - next_wakeup) / 1000.0)
        next_wakeup += period_ns

    jitters_us.sort()
    n = len(jitters_us)
    report = {
        "platform": f"Python-Companion ({platform.system()} {platform.machine()})",
        "samples": n,
        "period_us": period_us,
        "min_us": round(jitters_us[0], 2),
        "mean_us": round(statistics.mean(jitters_us), 2),
        "p50_us": round(jitters_us[int(n * 0.50)], 2),
        "p95_us": round(jitters_us[int(n * 0.95)], 2),
        "p99_us": round(jitters_us[min(n - 1, int(n * 0.99))], 2),
        "max_us": round(jitters_us[-1], 2),
        "sla_threshold_us": warn_us,
        "sla_breaches": sum(1 for x in jitters_us if x > warn_us),
    }
    return report


def render_ascii_histogram(report: dict) -> str:
    metrics = [
        ("min", report["min_us"]),
        ("p50", report["p50_us"]),
        ("p95", report["p95_us"]),
        ("p99", report["p99_us"]),
        ("max", report["max_us"]),
    ]
    peak = max(v for _, v in metrics) or 1.0
    lines = [f"=== qnx-rt-watch Benchmark Summary ({report['platform']}) ==="]
    for label, val in metrics:
        bar_len = max(1, int(math.ceil((val / peak) * 32)))
        lines.append(f"  {label:>3s} | {'#' * bar_len:<32s} {val:8.2f} us")
    lines.append(f"  SLA breaches (> {report['sla_threshold_us']} us): {report['sla_breaches']}/{report['samples']}")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description="qnx-rt-watch Companion Benchmark")
    ap.add_argument("--samples", type=int, default=150)
    ap.add_argument("--period-us", type=int, default=2000)
    ap.add_argument("--warn-us", type=float, default=1500.0)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args()

    rep = run_python_jitter_bench(args.samples, args.period_us, args.warn_us)
    if args.json:
        print(json.dumps(rep, indent=2))
    else:
        print(render_ascii_histogram(rep))


if __name__ == "__main__":
    main()

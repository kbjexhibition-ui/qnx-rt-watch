# -*- coding: utf-8 -*-
"""
qnx-rt-watch Python Companion & Cross-OS Jitter Benchmark Harness
- Measures periodic timer wake-up jitter (microseconds) on non-RT host OSes
- Renders ASCII percentile histograms, JSON telemetry, and side-by-side comparison
  against a QNX Neutrino 8.0 or C11 native qnx-rt-watch JSON report.
"""
import argparse
import json
import math
import platform
import statistics
import time
from pathlib import Path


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
        "p50_us": round(jitters_us[int((n - 1) * 0.50)], 2),
        "p95_us": round(jitters_us[int((n - 1) * 0.95)], 2),
        "p99_us": round(jitters_us[int((n - 1) * 0.99)], 2),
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


def render_comparison(target_report: dict, host_report: dict) -> str:
    lines = [
        "=== Cross-Target Real-Time Jitter Comparison ===",
        f"Target A : {target_report.get('platform', 'Target')}",
        f"Target B : {host_report.get('platform', 'Host')}",
        "",
        f"{'Metric':<12} | {'Target A (us)':>14} | {'Target B (us)':>14} | {'Ratio (B/A)':>12}",
        "-" * 62,
    ]
    for key, label in [
        ("min_us", "Min"),
        ("mean_us", "Mean"),
        ("p50_us", "P50"),
        ("p95_us", "P95"),
        ("p99_us", "P99"),
        ("max_us", "Max"),
    ]:
        a = float(target_report.get(key, 0.0))
        b = float(host_report.get(key, 0.0))
        ratio = f"{(b / a):.2f}x" if a > 0 else "n/a"
        lines.append(f"{label:<12} | {a:14.2f} | {b:14.2f} | {ratio:>12}")
    lines.append("-" * 62)
    lines.append(
        f"SLA Breaches : A={target_report.get('sla_breaches', 0)}/{target_report.get('samples', 0)} "
        f"vs B={host_report.get('sla_breaches', 0)}/{host_report.get('samples', 0)}"
    )
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description="qnx-rt-watch Companion Benchmark & Cross-OS Comparator")
    ap.add_argument("--samples", type=int, default=150, help="Number of periodic wakeups")
    ap.add_argument("--period-us", type=int, default=2000, help="Target period in microseconds")
    ap.add_argument("--warn-us", type=float, default=1500.0, help="SLA jitter threshold in microseconds")
    ap.add_argument("--json", action="store_true", help="Output JSON telemetry report")
    ap.add_argument("--compare-json", type=str, default="", help="Path to a qnx-rt-watch --json report to compare against")
    args = ap.parse_args()

    rep = run_python_jitter_bench(args.samples, args.period_us, args.warn_us)

    if args.compare_json:
        raw = Path(args.compare_json).read_bytes()
        text = raw.decode("utf-16") if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else raw.decode("utf-8-sig")
        target_data = json.loads(text)
        print(render_comparison(target_data, rep))
        return

    if args.json:
        print(json.dumps(rep, indent=2))
    else:
        print(render_ascii_histogram(rep))


if __name__ == "__main__":
    main()

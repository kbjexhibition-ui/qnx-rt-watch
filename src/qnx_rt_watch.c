/*
 * qnx-rt-watch — Deterministic Real-Time Scheduling Jitter & Latency Profiler
 * Zero-dependency ISO C11 implementation (builds with QNX qcc, gcc, clang, or zig cc)
 * Targets: QNX Neutrino 8.0 (x86_64 / aarch64 on QEMU or hardware), Linux/macOS POSIX, Windows host
 */

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#ifdef __QNXNTO__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <sched.h>
#endif
#endif

typedef struct {
    int samples;
    int period_us;
    int priority;
    int json_output;
    int csv_output;
    int show_histogram;
    int fail_on_breach;
    int warn_jitter_us;
} WatchConfig;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

#ifdef _WIN32
static double g_qpc_ns_per_tick = 0.0;

static void init_clock(void) {
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    g_qpc_ns_per_tick = 1e9 / (double)freq.QuadPart;
}

static inline uint64_t now_ns(void) {
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (uint64_t)((double)counter.QuadPart * g_qpc_ns_per_tick);
}

static void sleep_until_ns(uint64_t target_ns) {
    uint64_t cur = now_ns();
    if (target_ns <= cur) {
        return;
    }
    uint64_t rem_ns = target_ns - cur;
    if (rem_ns > 2000000ULL) {
        Sleep((DWORD)((rem_ns - 1000000ULL) / 1000000ULL));
    }
    while (now_ns() < target_ns) {
        SwitchToThread();
    }
}
#else
static void init_clock(void) {}

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sleep_until_ns(uint64_t target_ns) {
    struct timespec req;
    req.tv_sec = (time_t)(target_ns / 1000000000ULL);
    req.tv_nsec = (long)(target_ns % 1000000000ULL);
#if defined(__QNXNTO__) || defined(__linux__)
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &req, NULL);
#else
    uint64_t cur = now_ns();
    if (target_ns > cur) {
        uint64_t diff = target_ns - cur;
        struct timespec rel;
        rel.tv_sec = (time_t)(diff / 1000000000ULL);
        rel.tv_nsec = (long)(diff % 1000000000ULL);
        nanosleep(&rel, NULL);
    }
#endif
}
#endif

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [OPTIONS]\n"
            "Options:\n"
            "  --samples N         Number of periodic wakeups (default: 500)\n"
            "  --period-us US      Target period in microseconds (default: 1000)\n"
            "  --priority P        QNX/POSIX SCHED_FIFO priority (default: 20)\n"
            "  --warn-us US        SLA jitter threshold in us (default: 250)\n"
            "  --histogram         Render ASCII percentile histogram\n"
            "  --json              Emit machine-readable JSON telemetry report\n"
            "  --csv               Emit per-sample CSV rows (sample_index,jitter_us,sla_breach)\n"
            "  --fail-on-breach    Exit with code 2 if sla_breaches > 0 (CI/CD gate)\n"
            "  -h, --help          Show this help message\n",
            prog);
}

static void print_histogram(double min_us, double p50_us, double p95_us, double p99_us, double max_us) {
    const char *labels[5] = {"min", "p50", "p95", "p99", "max"};
    double vals[5] = {min_us, p50_us, p95_us, p99_us, max_us};
    double peak = max_us > 0.0 ? max_us : 1.0;

    printf("\nJitter Percentile Histogram (us):\n");
    for (int i = 0; i < 5; i++) {
        int bar = (int)ceil((vals[i] / peak) * 32.0);
        if (bar < 1) bar = 1;
        if (bar > 32) bar = 32;
        printf("  %3s | ", labels[i]);
        for (int b = 0; b < bar; b++) putchar('#');
        for (int b = bar; b < 32; b++) putchar(' ');
        printf(" %8.2f us\n", vals[i]);
    }
}

int main(int argc, char **argv) {
    WatchConfig cfg = {
        .samples = 500,
        .period_us = 1000,
        .priority = 20,
        .json_output = 0,
        .csv_output = 0,
        .show_histogram = 0,
        .fail_on_breach = 0,
        .warn_jitter_us = 250,
    };

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--samples") == 0 && i + 1 < argc) {
            cfg.samples = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--period-us") == 0 && i + 1 < argc) {
            cfg.period_us = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--priority") == 0 && i + 1 < argc) {
            cfg.priority = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--warn-us") == 0 && i + 1 < argc) {
            cfg.warn_jitter_us = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--json") == 0) {
            cfg.json_output = 1;
        } else if (strcmp(argv[i], "--csv") == 0) {
            cfg.csv_output = 1;
        } else if (strcmp(argv[i], "--histogram") == 0) {
            cfg.show_histogram = 1;
        } else if (strcmp(argv[i], "--fail-on-breach") == 0) {
            cfg.fail_on_breach = 1;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Error: unknown option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    if (cfg.samples <= 0 || cfg.period_us <= 0) {
        fprintf(stderr, "Error: samples and period-us must be positive integers.\n");
        return 1;
    }

    init_clock();

#ifdef __QNXNTO__
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = cfg.priority;
    sched_setscheduler(0, SCHED_FIFO, &sp);
#endif

    double *raw_jitters_us = (double *)calloc((size_t)cfg.samples, sizeof(double));
    double *sorted_jitters_us = (double *)calloc((size_t)cfg.samples, sizeof(double));
    if (!raw_jitters_us || !sorted_jitters_us) {
        fprintf(stderr, "Error: out of memory.\n");
        free(raw_jitters_us);
        free(sorted_jitters_us);
        return 1;
    }

    const uint64_t period_ns = (uint64_t)cfg.period_us * 1000ULL;
    uint64_t next_wakeup = now_ns() + period_ns;
    int sla_breaches = 0;
    double sum_us = 0.0;

    for (int i = 0; i < cfg.samples; i++) {
        sleep_until_ns(next_wakeup);
        uint64_t actual = now_ns();
        int64_t delta_ns = (int64_t)(actual - next_wakeup);
        double j_us = (double)(delta_ns >= 0 ? delta_ns : -delta_ns) / 1000.0;
        raw_jitters_us[i] = j_us;
        sorted_jitters_us[i] = j_us;
        sum_us += j_us;
        if (j_us > (double)cfg.warn_jitter_us) {
            sla_breaches++;
        }
        next_wakeup += period_ns;
    }

    qsort(sorted_jitters_us, (size_t)cfg.samples, sizeof(double), cmp_double);

    size_t idx50 = (size_t)((double)(cfg.samples - 1) * 0.50);
    size_t idx95 = (size_t)((double)(cfg.samples - 1) * 0.95);
    size_t idx99 = (size_t)((double)(cfg.samples - 1) * 0.99);

    double min_us = sorted_jitters_us[0];
    double p50_us = sorted_jitters_us[idx50];
    double p95_us = sorted_jitters_us[idx95];
    double p99_us = sorted_jitters_us[idx99];
    double max_us = sorted_jitters_us[cfg.samples - 1];
    double mean_us = sum_us / (double)cfg.samples;

    const char *platform =
#ifdef __QNXNTO__
        "QNX-Neutrino-8.0";
#elif defined(_WIN32)
        "Windows-Host";
#elif defined(__linux__)
        "Linux-POSIX-Host";
#elif defined(__APPLE__)
        "macOS-POSIX-Host";
#else
        "POSIX-Host";
#endif

    if (cfg.csv_output) {
        printf("sample_index,jitter_us,sla_breach\n");
        for (int i = 0; i < cfg.samples; i++) {
            int breach = raw_jitters_us[i] > (double)cfg.warn_jitter_us ? 1 : 0;
            printf("%d,%.2f,%d\n", i, raw_jitters_us[i], breach);
        }
    } else if (cfg.json_output) {
        printf("{\"platform\":\"%s\",\"samples\":%d,\"period_us\":%d,\"priority\":%d,"
               "\"min_us\":%.2f,\"mean_us\":%.2f,\"p50_us\":%.2f,\"p95_us\":%.2f,"
               "\"p99_us\":%.2f,\"max_us\":%.2f,\"sla_threshold_us\":%d,\"sla_breaches\":%d}\n",
               platform, cfg.samples, cfg.period_us, cfg.priority,
               min_us, mean_us, p50_us, p95_us, p99_us, max_us,
               cfg.warn_jitter_us, sla_breaches);
    } else {
        printf("=== qnx-rt-watch Telemetry Report (%s) ===\n", platform);
        printf("Samples       : %d (period=%d us, priority=%d)\n", cfg.samples, cfg.period_us, cfg.priority);
        printf("Min / Mean    : %.2f us / %.2f us\n", min_us, mean_us);
        printf("P50 / P95/P99 : %.2f us / %.2f us / %.2f us\n", p50_us, p95_us, p99_us);
        printf("Max Jitter    : %.2f us\n", max_us);
        printf("SLA Breaches  : %d / %d (threshold > %d us)\n", sla_breaches, cfg.samples, cfg.warn_jitter_us);
        if (cfg.show_histogram) {
            print_histogram(min_us, p50_us, p95_us, p99_us, max_us);
        }
    }

    free(raw_jitters_us);
    free(sorted_jitters_us);

    if (cfg.fail_on_breach && sla_breaches > 0) {
        return 2;
    }
    return 0;
}

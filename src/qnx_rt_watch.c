/*
 * qnx-rt-watch — Deterministic Real-Time Scheduling Jitter & Latency Profiler for QNX Neutrino 8.0
 * Zero-dependency C11 / POSIX implementation (builds with QNX qcc, gcc, or clang)
 * Targets: QNX SDP 8.0 (x86_64 / aarch64 on QEMU) & POSIX host verification
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __QNXNTO__
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <sched.h>
#endif

typedef struct {
    int samples;
    int period_us;
    int priority;
    int json_output;
    int warn_jitter_us;
} WatchConfig;

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da > db) - (da < db);
}

static inline uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sleep_until_ns(uint64_t target_ns) {
    struct timespec req;
    req.tv_sec = (time_t)(target_ns / 1000000000ULL);
    req.tv_nsec = (long)(target_ns % 1000000000ULL);
#ifdef __QNXNTO__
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

static void print_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [--samples N] [--period-us US] [--priority P] [--warn-us US] [--json]\n"
            "  --samples N     Number of periodic wakeups (default: 500)\n"
            "  --period-us US  Target period in microseconds (default: 1000)\n"
            "  --priority P    QNX/POSIX FIFO priority (default: 20)\n"
            "  --warn-us US    SLA jitter threshold in us (default: 250)\n"
            "  --json          Emit machine-readable JSON telemetry report\n",
            prog);
}

int main(int argc, char **argv) {
    WatchConfig cfg = {
        .samples = 500,
        .period_us = 1000,
        .priority = 20,
        .json_output = 0,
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
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    if (cfg.samples <= 0 || cfg.period_us <= 0) {
        fprintf(stderr, "Error: samples and period-us must be positive integers.\n");
        return 1;
    }

#ifdef __QNXNTO__
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    sp.sched_priority = cfg.priority;
    sched_setscheduler(0, SCHED_FIFO, &sp);
#endif

    double *jitters_us = (double *)calloc((size_t)cfg.samples, sizeof(double));
    if (!jitters_us) {
        fprintf(stderr, "Error: out of memory.\n");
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
        jitters_us[i] = j_us;
        sum_us += j_us;
        if (j_us > (double)cfg.warn_jitter_us) {
            sla_breaches++;
        }
        next_wakeup += period_ns;
    }

    qsort(jitters_us, (size_t)cfg.samples, sizeof(double), cmp_double);

    double min_us = jitters_us[0];
    double p50_us = jitters_us[(size_t)(cfg.samples * 0.50)];
    double p95_us = jitters_us[(size_t)(cfg.samples * 0.95)];
    double p99_us = jitters_us[(size_t)(cfg.samples * 0.99)];
    double max_us = jitters_us[cfg.samples - 1];
    double mean_us = sum_us / (double)cfg.samples;

    const char *platform =
#ifdef __QNXNTO__
        "QNX-Neutrino-8.0";
#else
        "POSIX-Host";
#endif

    if (cfg.json_output) {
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
        printf("SLA Breaches  : %d (threshold > %d us)\n", sla_breaches, cfg.warn_jitter_us);
    }

    free(jitters_us);
    return 0;
}

/* format.c — figures as the neuromz program prints them. */
#include "format.h"

#include <math.h>
#include <stdio.h>

void lab_format_duration(double seconds, char *out, size_t n) {
    long long t;
    if (!(seconds >= 0)) seconds = 0; /* (NaN too) */
    if (seconds < 9.95) {
        snprintf(out, n, "%.1fs", seconds);
        return;
    }
    t = seconds < 9e15 ? llround(seconds) : 9000000000000000LL; /* rounded first: 99.6 s is 1m 40s */
    if (t < 100) snprintf(out, n, "%llds", t);
    else if (t < 100 * 60) snprintf(out, n, "%lldm %llds", t / 60, t % 60);
    else if (t < 50 * 3600) snprintf(out, n, "%lldh %lldm %llds", t / 3600, t / 60 % 60, t % 60);
    else snprintf(out, n, "%lldd %lldh %lldm %llds", t / 86400, t / 3600 % 24, t / 60 % 60, t % 60);
}

void lab_format_bytes(long long bytes, char *out, size_t n) {
    double b = (double)bytes;
    if (bytes < 1024) snprintf(out, n, "%lld B", bytes);
    else if (bytes < 1048576) snprintf(out, n, "%.1f KiB", b / 1024);
    else if (bytes < 1073741824) snprintf(out, n, "%.1f MiB", b / 1048576);
    else snprintf(out, n, "%.2f GiB", b / 1073741824);
}

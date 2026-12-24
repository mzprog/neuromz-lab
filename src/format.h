/* format.h — figures as the neuromz program prints them (format.c). */
#ifndef LAB_FORMAT_H
#define LAB_FORMAT_H

#include <stddef.h>

/* "3.2s", "42s", "1m 40s", "1h 40m 0s", "2d 2h 0m 0s" */
void lab_format_duration(double seconds, char *out, size_t n);
/* "512 B", "1.5 KiB", "12.0 MiB", "1.25 GiB" */
void lab_format_bytes(long long bytes, char *out, size_t n);

#endif /* LAB_FORMAT_H */

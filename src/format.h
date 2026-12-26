/* format.h — figures as the neuromz program prints them, and settings in words (format.c). */
#ifndef LAB_FORMAT_H
#define LAB_FORMAT_H

#include "backend/status.h"

#include <stddef.h>

/* "3.2s", "42s", "1m 40s", "1h 40m 0s", "2d 2h 0m 0s" */
void lab_format_duration(double seconds, char *out, size_t n);
/* "512 B", "1.5 KiB", "12.0 MiB", "1.25 GiB" */
void lab_format_bytes(long long bytes, char *out, size_t n);
/* "2026-12-25 10:21", in UTC; "-": 0 */
void lab_format_time(long long seconds, char *out, size_t n);
/* A setting's value ("200 MiB", "no limit", "after training"); returns what the setting is called. */
const char *lab_format_setting(const char *name, const char *value, char *out, size_t n);
/* what may be typed for it, as in the program's `settings set` */
const char *lab_setting_hint(const char *name);
/* "0.12345"; "": NAN, it is not known */
void lab_format_loss(double loss, char *out, size_t n);
/* a number that is larger when the loss is, to sort by; the largest: it is not known */
long long lab_loss_place(double loss);
/* "1,234,567" */
void lab_format_count(long long count, char *out, size_t n);
/* "Sending day1.csv (1 of 3): 1.5 MiB of 12.0 MiB, 12%, time left 5s" */
void lab_format_sent(const lab_sent *s, char *out, size_t n);

#endif /* LAB_FORMAT_H */

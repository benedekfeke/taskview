#ifndef TASKVIEW_COMMON_H
#define TASKVIEW_COMMON_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static inline void str_copy(char *dst, size_t dst_cap, const char *src) {
    if (!dst || dst_cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dst_cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static inline void utf16_to_utf8(const wchar_t *wstr, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    if (!wstr || wstr[0] == L'\0') {
        out[0] = '\0';
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out, (int)out_cap, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
    } else {
        out[out_cap - 1] = '\0';
    }
}

static inline void utf16n_to_utf8(const wchar_t *wstr, int wlen, char *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    if (!wstr || wlen <= 0) {
        out[0] = '\0';
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, wstr, wlen, out, (int)out_cap - 1, NULL, NULL);
    if (n <= 0) {
        out[0] = '\0';
    } else {
        out[n] = '\0';
    }
}

static inline void utf8_to_utf16(const char *str, wchar_t *out, size_t out_cap) {
    if (!out || out_cap == 0) return;
    if (!str || str[0] == '\0') {
        out[0] = L'\0';
        return;
    }
    int n = MultiByteToWideChar(CP_UTF8, 0, str, -1, out, (int)out_cap);
    if (n <= 0) {
        out[0] = L'\0';
    } else {
        out[out_cap - 1] = L'\0';
    }
}

static inline const char *stristr_ascii(const char *haystack, const char *needle) {
    if (!haystack || !needle) return NULL;
    if (needle[0] == '\0') return haystack;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return p;
    }
    return NULL;
}

static inline int stricmp_ascii(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static inline void fmt_bytes(uint64_t bytes, char *out, size_t cap) {
    if (bytes < 1024ULL) {
        snprintf(out, cap, "%llu B", (unsigned long long)bytes);
    } else if (bytes < 1024ULL * 1024ULL) {
        snprintf(out, cap, "%.1f KB", (double)bytes / 1024.0);
    } else if (bytes < 1024ULL * 1024ULL * 1024ULL) {
        snprintf(out, cap, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
    } else if (bytes < 1024ULL * 1024ULL * 1024ULL * 1024ULL) {
        snprintf(out, cap, "%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0));
    } else {
        snprintf(out, cap, "%.2f TB", (double)bytes / (1024.0 * 1024.0 * 1024.0 * 1024.0));
    }
}

static inline void fmt_rate(double bytes_per_sec, char *out, size_t cap) {
    if (bytes_per_sec < 0.5) {
        snprintf(out, cap, "0 B/s");
    } else if (bytes_per_sec < 1024.0) {
        snprintf(out, cap, "%.0f B/s", bytes_per_sec);
    } else if (bytes_per_sec < 1024.0 * 1024.0) {
        snprintf(out, cap, "%.1f KB/s", bytes_per_sec / 1024.0);
    } else if (bytes_per_sec < 1024.0 * 1024.0 * 1024.0) {
        snprintf(out, cap, "%.1f MB/s", bytes_per_sec / (1024.0 * 1024.0));
    } else {
        snprintf(out, cap, "%.2f GB/s", bytes_per_sec / (1024.0 * 1024.0 * 1024.0));
    }
}

static inline void fmt_duration_ms(uint64_t ms, char *out, size_t cap) {
    uint64_t total_sec = ms / 1000ULL;
    uint64_t days = total_sec / 86400ULL;
    uint64_t hours = (total_sec % 86400ULL) / 3600ULL;
    uint64_t mins = (total_sec % 3600ULL) / 60ULL;
    uint64_t secs = total_sec % 60ULL;
    if (days > 0) {
        snprintf(out, cap, "%llud %02llu:%02llu:%02llu",
                 (unsigned long long)days, (unsigned long long)hours,
                 (unsigned long long)mins, (unsigned long long)secs);
    } else {
        snprintf(out, cap, "%02llu:%02llu:%02llu",
                 (unsigned long long)hours, (unsigned long long)mins,
                 (unsigned long long)secs);
    }
}

static inline void fmt_count(uint64_t val, char *out, size_t cap) {
    if (val >= 1000000000ULL) {
        snprintf(out, cap, "%.2fG", (double)val / 1e9);
    } else if (val >= 1000000ULL) {
        snprintf(out, cap, "%.1fM", (double)val / 1e6);
    } else if (val >= 10000ULL) {
        snprintf(out, cap, "%.1fK", (double)val / 1e3);
    } else {
        snprintf(out, cap, "%llu", (unsigned long long)val);
    }
}

static inline int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline int min_int(int a, int b) { return a < b ? a : b; }
static inline int max_int(int a, int b) { return a > b ? a : b; }

#endif /* TASKVIEW_COMMON_H */

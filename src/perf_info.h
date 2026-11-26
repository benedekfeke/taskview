#ifndef TASKVIEW_PERF_INFO_H
#define TASKVIEW_PERF_INFO_H

#include "common.h"

#define PERF_HISTORY_LEN 60
#define PERF_MAX_CORES   128
#define PERF_MAX_VOLUMES 26
#define PERF_MAX_NICS    16

typedef struct {
    char     letter[4];     /* e.g. "C:" */
    char     label[64];
    char     fs[16];
    uint64_t total_bytes;
    uint64_t free_bytes;
    double   used_pct;
} PerfVolume;

typedef struct {
    char     name[128];
    char     desc[128];
    uint64_t link_speed_bps;
    uint64_t rx_bytes_total;
    uint64_t tx_bytes_total;
    double   rx_bytes_sec;
    double   tx_bytes_sec;
    uint64_t luid_value;
    bool     oper_up;
} PerfNic;

typedef struct {
    /* CPU */
    char     cpu_name[128];
    uint32_t cpu_mhz;
    uint32_t cpu_cores;
    double   cpu_total_pct;
    double   cpu_core_pct[PERF_MAX_CORES];
    uint64_t uptime_ms;
    uint32_t total_processes;
    uint32_t total_threads;
    uint32_t total_handles;

    /* Memory */
    uint64_t mem_total;
    uint64_t mem_in_use;
    uint64_t mem_avail;
    uint64_t mem_committed;
    uint64_t mem_commit_limit;
    uint64_t mem_cached;
    uint64_t mem_paged_pool;
    uint64_t mem_nonpaged_pool;
    double   mem_pct;

    /* Disk */
    double   disk_active_pct;
    double   disk_read_bps;
    double   disk_write_bps;
    PerfVolume volumes[PERF_MAX_VOLUMES];
    size_t   volume_count;

    /* Network */
    double   net_rx_bps;
    double   net_tx_bps;
    PerfNic  nics[PERF_MAX_NICS];
    size_t   nic_count;

    /* GPU (best-effort) */
    char     gpu_name[128];
    uint64_t gpu_vram_bytes;

    /* Histories (chronological: index 0 oldest, hist_len-1 newest) */
    int      hist_len;
    double   hist_cpu[PERF_HISTORY_LEN];
    double   hist_mem[PERF_HISTORY_LEN];
    double   hist_disk[PERF_HISTORY_LEN];
    double   hist_disk_rw[PERF_HISTORY_LEN];
    double   hist_net_rx[PERF_HISTORY_LEN];
    double   hist_net_tx[PERF_HISTORY_LEN];
} PerfState;

void perf_init(PerfState *ps);
void perf_shutdown(void);
void perf_update(PerfState *ps);

#endif /* TASKVIEW_PERF_INFO_H */

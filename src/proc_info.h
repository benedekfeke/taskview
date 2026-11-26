#ifndef TASKVIEW_PROC_INFO_H
#define TASKVIEW_PROC_INFO_H

#include "common.h"

typedef enum {
    COL_NAME = 0,
    COL_PID,
    COL_STATUS,
    COL_TYPE,
    COL_CPU_PCT,
    COL_CPU_TIME,
    COL_MEM_ACTIVE,
    COL_MEM_WS,
    COL_MEM_PEAK_WS,
    COL_MEM_COMMIT,
    COL_MEM_PAGED,
    COL_MEM_NONPAGED,
    COL_PAGE_FAULTS,
    COL_PF_DELTA,
    COL_DISK_RATE,
    COL_IO_READS,
    COL_IO_WRITES,
    COL_IO_OTHER,
    COL_IO_READ_BYTES,
    COL_IO_WRITE_BYTES,
    COL_IO_OTHER_BYTES,
    COL_PUBLISHER,
    COL_DESCRIPTION,
    COL_USER,
    COL_SESSION_ID,
    COL_PRIORITY,
    COL_HANDLES,
    COL_THREADS,
    COL_GDI_OBJECTS,
    COL_USER_OBJECTS,
    COL_ARCH,
    COL_ELEVATED,
    COL_UAC_VIRT,
    COL_EFFICIENCY,
    COL_PPID,
    COL_IMAGE_PATH,
    COL_CMDLINE,
    COL_COUNT
} ProcColId;

typedef struct {
    ProcColId id;
    const char *name;
    const char *short_hdr;
    int width;
    bool right_align;
    const char *category;
    bool default_visible;
} ProcColDef;

extern const ProcColDef g_proc_cols[COL_COUNT];

typedef enum {
    PROC_STATUS_RUNNING = 0,
    PROC_STATUS_SUSPENDED,
    PROC_STATUS_EFFICIENCY,
    PROC_STATUS_NOT_RESPONDING
} ProcStatus;

typedef enum {
    PROC_TYPE_BACKGROUND = 0,
    PROC_TYPE_APP,
    PROC_TYPE_WINDOWS
} ProcType;

typedef enum {
    SCOPE_ALL = 0,
    SCOPE_NAME,
    SCOPE_PID,
    SCOPE_PUBLISHER
} SearchScope;

typedef enum {
    FILTER_ALL = 0,
    FILTER_APPS,
    FILTER_BACKGROUND,
    FILTER_WINDOWS,
    FILTER_ACTIVE_CPU,
    FILTER_SUSPENDED,
    FILTER_ELEVATED,
    FILTER_COUNT
} FilterPreset;

typedef struct {
    uint32_t pid;
    uint32_t ppid;
    uint64_t create_time; /* FILETIME 100ns ticks */
    uint32_t session_id;
    uint32_t thread_count;
    uint32_t handle_count;
    uint32_t gdi_objects;
    uint32_t user_objects;
    int32_t  base_priority;
    uint32_t priority_class;

    ProcStatus status;
    ProcType   type;
    bool       has_visible_window;
    bool       is_hung;
    bool       efficiency_mode;
    int8_t     elevated;      /* -1 unknown, 0 no, 1 yes */
    int8_t     uac_virt;      /* -1 unknown/NA, 0 disabled, 1 enabled */

    double     cpu_pct;
    uint64_t   cpu_time_ms;
    uint64_t   kernel_time_100ns;
    uint64_t   user_time_100ns;

    uint64_t   mem_active;    /* Private working set */
    uint64_t   mem_ws;
    uint64_t   mem_peak_ws;
    uint64_t   mem_commit;
    uint64_t   mem_paged;
    uint64_t   mem_nonpaged;
    uint32_t   page_faults;
    uint32_t   pf_delta;

    double     disk_bytes_sec;
    uint64_t   io_reads;
    uint64_t   io_writes;
    uint64_t   io_other;
    uint64_t   io_read_bytes;
    uint64_t   io_write_bytes;
    uint64_t   io_other_bytes;

    char       name[128];
    char       publisher[128];
    char       description[160];
    char       user[96];
    char       arch[16];
    char       image_path[512];
    char       cmdline[512];
} ProcEntry;

typedef struct {
    ProcEntry *items;
    size_t     count;
    size_t     capacity;
    uint64_t   snapshot_qpc;
    uint64_t   qpc_freq;
    uint32_t   num_logical_cpus;
} ProcList;

void proc_list_init(ProcList *list);
void proc_list_free(ProcList *list);
bool proc_list_refresh(ProcList *list, const ProcList *prev);

void proc_format_cell(const ProcEntry *p, ProcColId col, char *out, size_t cap);
const char *proc_status_str(ProcStatus st);
const char *proc_type_str(ProcType tp);
const char *proc_search_scope_str(SearchScope sc);
const char *proc_filter_preset_str(FilterPreset fp);

size_t proc_filter_and_sort(
    const ProcList *list,
    const char *query,
    SearchScope scope,
    FilterPreset filter,
    ProcColId sort_col,
    bool sort_desc,
    size_t *out_indices,
    size_t out_cap);

bool proc_terminate(uint32_t pid, DWORD *out_err);
bool proc_terminate_tree(const ProcList *list, uint32_t pid, int *out_killed, DWORD *out_err);
bool proc_close_graceful(uint32_t pid, int *out_windows);

#endif /* TASKVIEW_PROC_INFO_H */

#ifndef TASKVIEW_UI_H
#define TASKVIEW_UI_H

#include "tui.h"
#include "proc_info.h"
#include "perf_info.h"
#include "startup_info.h"

typedef enum {
    TAB_PROCESSES = 0,
    TAB_PERFORMANCE,
    TAB_STARTUP
} MainTab;

typedef enum {
    PERF_SUB_OVERVIEW = 0,
    PERF_SUB_CPU,
    PERF_SUB_MEMORY,
    PERF_SUB_DISK,
    PERF_SUB_NETWORK,
    PERF_SUB_COUNT
} PerfSubView;

typedef enum {
    MODAL_NONE = 0,
    MODAL_COLUMNS,
    MODAL_SORT,
    MODAL_END_TASK,
    MODAL_INSPECT,
    MODAL_HELP
} ModalType;

typedef struct {
    MainTab      tab;
    PerfSubView  perf_sub;
    ModalType    modal;
    bool         paused;
    bool         running;

    /* Processes state */
    char         proc_query[128];
    bool         editing_search;
    SearchScope  search_scope;
    FilterPreset filter_preset;
    ProcColId    sort_col;
    bool         sort_desc;
    bool         col_visible[COL_COUNT];
    int          col_scroll;

    size_t      *proc_indices;
    size_t       proc_view_count;
    size_t       proc_view_cap;
    int          proc_sel;
    int          proc_scroll;
    uint32_t     sel_pid;
    uint64_t     sel_ctime;

    /* Modal state */
    int          modal_sel;
    int          modal_scroll;
    uint32_t     target_pid;
    char         target_name[128];
    char         target_pub[128];
    char         target_path[512];

    /* Startup state */
    char           startup_query[128];
    StartupSortCol startup_sort_col;
    bool           startup_sort_desc;
    size_t        *startup_indices;
    size_t         startup_view_count;
    size_t         startup_view_cap;
    int            startup_sel;
    int            startup_scroll;

    /* Toast status message */
    char         toast[192];
    int          toast_color;
    uint64_t     toast_expire_tick;
} UiState;

void ui_init(UiState *ui);
void ui_free(UiState *ui);
void ui_set_toast(UiState *ui, int color, const char *fmt, ...);

void ui_sync_views(UiState *ui, const ProcList *procs, const StartupList *startups);
void ui_render(const UiState *ui, const ProcList *procs, const PerfState *perf, const StartupList *startups);
bool ui_handle_event(UiState *ui, const TuiEvent *ev, ProcList *procs, PerfState *perf, StartupList *startups);

#endif /* TASKVIEW_UI_H */

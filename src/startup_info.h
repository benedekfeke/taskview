#ifndef TASKVIEW_STARTUP_INFO_H
#define TASKVIEW_STARTUP_INFO_H

#include "common.h"

typedef enum {
    STARTUP_SRC_HKCU_RUN = 0,
    STARTUP_SRC_HKLM_RUN,
    STARTUP_SRC_HKLM_RUN32,
    STARTUP_SRC_USER_FOLDER,
    STARTUP_SRC_COMMON_FOLDER
} StartupSource;

typedef struct {
    char          name[160];
    char          publisher[128];
    char          command[512];
    char          exe_path[512];
    char          source_label[32];
    StartupSource source;
    bool          enabled;
    wchar_t       reg_value_name[160]; /* Value name in Run / StartupApproved */
} StartupEntry;

typedef struct {
    StartupEntry *items;
    size_t        count;
    size_t        capacity;
} StartupList;

typedef enum {
    STARTUP_SORT_NAME = 0,
    STARTUP_SORT_PUBLISHER,
    STARTUP_SORT_STATUS,
    STARTUP_SORT_SOURCE
} StartupSortCol;

void startup_list_init(StartupList *sl);
void startup_list_free(StartupList *sl);
void startup_list_refresh(StartupList *sl);

size_t startup_filter_and_sort(
    const StartupList *sl,
    const char *query,
    StartupSortCol sort_col,
    bool sort_desc,
    size_t *out_indices,
    size_t out_cap);

bool startup_toggle_enabled(StartupEntry *entry, DWORD *out_err);

#endif /* TASKVIEW_STARTUP_INFO_H */

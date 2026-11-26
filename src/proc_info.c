#include "proc_info.h"
#include <psapi.h>

/* ---- Column metadata table (all 37 Task Manager columns) ---- */
const ProcColDef g_proc_cols[COL_COUNT] = {
    { COL_NAME,           "Name",               "Name",        24, false, "General",  true  },
    { COL_PID,            "PID",                "PID",          7, true,  "General",  true  },
    { COL_STATUS,         "Status",             "Status",      14, false, "General",  true  },
    { COL_TYPE,           "Type",               "Type",        10, false, "General",  false },
    { COL_CPU_PCT,        "CPU %",              "CPU%",         7, true,  "CPU",      true  },
    { COL_CPU_TIME,       "CPU time",           "CPU Time",    11, true,  "CPU",      false },
    { COL_MEM_ACTIVE,     "Memory (active)",    "Memory",      10, true,  "Memory",   true  },
    { COL_MEM_WS,         "Memory (working set)","WorkSet",    10, true,  "Memory",   false },
    { COL_MEM_PEAK_WS,    "Memory (peak WS)",   "PeakWS",      10, true,  "Memory",   false },
    { COL_MEM_COMMIT,     "Memory (commit)",    "Commit",      10, true,  "Memory",   false },
    { COL_MEM_PAGED,      "Memory (paged pool)","PagedPool",   10, true,  "Memory",   false },
    { COL_MEM_NONPAGED,   "Memory (non-paged)", "NonPaged",    10, true,  "Memory",   false },
    { COL_PAGE_FAULTS,    "Page faults",        "PageFaults",  10, true,  "Memory",   false },
    { COL_PF_DELTA,       "PF delta",           "PF Delta",     8, true,  "Memory",   false },
    { COL_DISK_RATE,      "Disk",               "Disk",        10, true,  "I/O",      true  },
    { COL_IO_READS,       "I/O reads",          "IO Reads",     9, true,  "I/O",      false },
    { COL_IO_WRITES,      "I/O writes",         "IO Writes",    9, true,  "I/O",      false },
    { COL_IO_OTHER,       "I/O other",          "IO Other",     9, true,  "I/O",      false },
    { COL_IO_READ_BYTES,  "I/O read bytes",     "ReadBytes",   10, true,  "I/O",      false },
    { COL_IO_WRITE_BYTES, "I/O write bytes",    "WriteBytes",  10, true,  "I/O",      false },
    { COL_IO_OTHER_BYTES, "I/O other bytes",    "OtherBytes",  10, true,  "I/O",      false },
    { COL_PUBLISHER,      "Publisher",          "Publisher",   20, false, "Identity", true  },
    { COL_DESCRIPTION,    "Description",        "Description", 24, false, "Identity", false },
    { COL_USER,           "User name",          "User",        16, false, "Identity", true  },
    { COL_SESSION_ID,     "Session ID",         "Sess",         5, true,  "System",   false },
    { COL_PRIORITY,       "Base priority",      "Priority",    11, false, "System",   false },
    { COL_HANDLES,        "Handles",            "Handles",      8, true,  "System",   false },
    { COL_THREADS,        "Threads",            "Threads",      7, true,  "System",   true  },
    { COL_GDI_OBJECTS,    "GDI objects",        "GDI",          7, true,  "System",   false },
    { COL_USER_OBJECTS,   "USER objects",       "USER",         7, true,  "System",   false },
    { COL_ARCH,           "Architecture",       "Arch",         6, false, "Security", false },
    { COL_ELEVATED,       "Elevated",           "Elev",         5, false, "Security", false },
    { COL_UAC_VIRT,       "UAC virtualization", "UAC Virt",    10, false, "Security", false },
    { COL_EFFICIENCY,     "Efficiency mode",    "Effic",        6, false, "System",   false },
    { COL_PPID,           "Parent PID",         "PPID",         7, true,  "General",  false },
    { COL_IMAGE_PATH,     "Image path",         "Image Path",  32, false, "Identity", false },
    { COL_CMDLINE,        "Command line",       "Command Line",36, false, "Identity", false }
};

/* ---- Native NT ABI structs (avoiding winternl.h conflicts) ---- */
typedef LONG TV_NTSTATUS;
#define TV_STATUS_INFO_LENGTH_MISMATCH ((TV_NTSTATUS)0xC0000004L)
#define TV_SYSTEM_PROCESS_INFO 5
#define TV_PROCESS_CMDLINE_INFO 60

typedef struct {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} TV_UNICODE_STRING;

typedef struct {
    HANDLE UniqueProcess;
    HANDLE UniqueThread;
} TV_CLIENT_ID;

typedef struct {
    LARGE_INTEGER KernelTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER CreateTime;
    ULONG         WaitTime;
    PVOID         StartAddress;
    TV_CLIENT_ID  ClientId;
    LONG          Priority;
    LONG          BasePriority;
    ULONG         ContextSwitches;
    ULONG         ThreadState;
    ULONG         WaitReason;
} TV_SYSTEM_THREAD_INFORMATION;

typedef struct {
    ULONG             NextEntryOffset;
    ULONG             NumberOfThreads;
    LARGE_INTEGER     WorkingSetPrivateSize;
    ULONG             HardFaultCount;
    ULONG             NumberOfThreadsHighWatermark;
    ULONGLONG         CycleTime;
    LARGE_INTEGER     CreateTime;
    LARGE_INTEGER     UserTime;
    LARGE_INTEGER     KernelTime;
    TV_UNICODE_STRING ImageName;
    LONG              BasePriority;
    HANDLE            UniqueProcessId;
    HANDLE            InheritedFromUniqueProcessId;
    ULONG             HandleCount;
    ULONG             SessionId;
    ULONG_PTR         UniqueProcessKey;
    SIZE_T            PeakVirtualSize;
    SIZE_T            VirtualSize;
    ULONG             PageFaultCount;
    SIZE_T            PeakWorkingSetSize;
    SIZE_T            WorkingSetSize;
    SIZE_T            QuotaPeakPagedPoolUsage;
    SIZE_T            QuotaPagedPoolUsage;
    SIZE_T            QuotaPeakNonPagedPoolUsage;
    SIZE_T            QuotaNonPagedPoolUsage;
    SIZE_T            PagefileUsage;
    SIZE_T            PeakPagefileUsage;
    SIZE_T            PrivatePageCount;
    LARGE_INTEGER     ReadOperationCount;
    LARGE_INTEGER     WriteOperationCount;
    LARGE_INTEGER     OtherOperationCount;
    LARGE_INTEGER     ReadTransferCount;
    LARGE_INTEGER     WriteTransferCount;
    LARGE_INTEGER     OtherTransferCount;
} TV_SYSTEM_PROCESS_INFORMATION;

#ifdef _WIN64
_Static_assert(sizeof(TV_SYSTEM_PROCESS_INFORMATION) == 0x100, "x64 SYSTEM_PROCESS_INFORMATION size mismatch");
_Static_assert(sizeof(TV_SYSTEM_THREAD_INFORMATION) == 0x50, "x64 SYSTEM_THREAD_INFORMATION size mismatch");
#endif

typedef TV_NTSTATUS (WINAPI *PFN_NtQuerySystemInformation)(ULONG, PVOID, ULONG, PULONG);
typedef TV_NTSTATUS (WINAPI *PFN_NtQueryInformationProcess)(HANDLE, ULONG, PVOID, ULONG, PULONG);
typedef BOOL (WINAPI *PFN_IsWow64Process2)(HANDLE, USHORT *, USHORT *);
typedef BOOL (WINAPI *PFN_GetProcessInformation)(HANDLE, int, LPVOID, DWORD);

static PFN_NtQuerySystemInformation pNtQuerySystemInformation = NULL;
static PFN_NtQueryInformationProcess pNtQueryInformationProcess = NULL;
static PFN_IsWow64Process2 pIsWow64Process2 = NULL;
static PFN_GetProcessInformation pGetProcessInformation = NULL;
static bool g_apis_loaded = false;

static void ensure_apis_loaded(void) {
    if (g_apis_loaded) return;
    g_apis_loaded = true;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        pNtQuerySystemInformation = (PFN_NtQuerySystemInformation)(void *)GetProcAddress(ntdll, "NtQuerySystemInformation");
        pNtQueryInformationProcess = (PFN_NtQueryInformationProcess)(void *)GetProcAddress(ntdll, "NtQueryInformationProcess");
    }
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (k32) {
        pIsWow64Process2 = (PFN_IsWow64Process2)(void *)GetProcAddress(k32, "IsWow64Process2");
        pGetProcessInformation = (PFN_GetProcessInformation)(void *)GetProcAddress(k32, "GetProcessInformation");
    }
}

/* ---- Version info cache keyed by lowercase image path ---- */
#define VER_CACHE_MAX 1024
typedef struct {
    char path[512];
    char publisher[128];
    char description[160];
} VerCacheEntry;

static VerCacheEntry g_ver_cache[VER_CACHE_MAX];
static size_t g_ver_cache_count = 0;

static void query_version_strings(const wchar_t *wpath, char *pub, size_t pub_cap, char *desc, size_t desc_cap) {
    pub[0] = '\0';
    desc[0] = '\0';

    char utf8_path[512];
    utf16_to_utf8(wpath, utf8_path, sizeof(utf8_path));
    for (char *p = utf8_path; *p; p++) *p = (char)tolower((unsigned char)*p);

    for (size_t i = 0; i < g_ver_cache_count; i++) {
        if (strcmp(g_ver_cache[i].path, utf8_path) == 0) {
            str_copy(pub, pub_cap, g_ver_cache[i].publisher);
            str_copy(desc, desc_cap, g_ver_cache[i].description);
            return;
        }
    }

    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(wpath, &dummy);
    if (sz > 0) {
        void *buf = malloc(sz);
        if (buf) {
            if (GetFileVersionInfoW(wpath, 0, sz, buf)) {
                struct LANGANDCODEPAGE { WORD wLanguage; WORD wCodePage; } *lpTranslate = NULL;
                UINT cbTranslate = 0;
                WORD langs[4][2] = { {0, 0}, {0x0409, 0x04B0}, {0x0409, 0x04E4}, {0x0000, 0x04B0} };
                int nlangs = 0;

                if (VerQueryValueW(buf, L"\\VarFileInfo\\Translation", (LPVOID *)&lpTranslate, &cbTranslate) &&
                    cbTranslate >= sizeof(*lpTranslate)) {
                    langs[0][0] = lpTranslate[0].wLanguage;
                    langs[0][1] = lpTranslate[0].wCodePage;
                    nlangs = 4;
                } else {
                    langs[0][0] = 0x0409; langs[0][1] = 0x04B0;
                    langs[1][0] = 0x0409; langs[1][1] = 0x04E4;
                    langs[2][0] = 0x0000; langs[2][1] = 0x04B0;
                    nlangs = 3;
                }

                for (int li = 0; li < nlangs && (pub[0] == '\0' || desc[0] == '\0'); li++) {
                    wchar_t sub[96];
                    wchar_t *val = NULL;
                    UINT vlen = 0;
                    if (pub[0] == '\0') {
                        _snwprintf(sub, 96, L"\\StringFileInfo\\%04x%04x\\CompanyName", langs[li][0], langs[li][1]);
                        if (VerQueryValueW(buf, sub, (LPVOID *)&val, &vlen) && val && vlen > 0) {
                            utf16_to_utf8(val, pub, pub_cap);
                        }
                    }
                    if (desc[0] == '\0') {
                        _snwprintf(sub, 96, L"\\StringFileInfo\\%04x%04x\\FileDescription", langs[li][0], langs[li][1]);
                        if (VerQueryValueW(buf, sub, (LPVOID *)&val, &vlen) && val && vlen > 0) {
                            utf16_to_utf8(val, desc, desc_cap);
                        }
                    }
                }
            }
            free(buf);
        }
    }

    if (g_ver_cache_count < VER_CACHE_MAX) {
        VerCacheEntry *ce = &g_ver_cache[g_ver_cache_count++];
        str_copy(ce->path, sizeof(ce->path), utf8_path);
        str_copy(ce->publisher, sizeof(ce->publisher), pub);
        str_copy(ce->description, sizeof(ce->description), desc);
    }
}

/* ---- Static per-process metadata cache keyed by (pid, create_time) ---- */
#define PROC_META_CACHE_MAX 2048
typedef struct {
    uint32_t pid;
    uint64_t create_time;
    char     publisher[128];
    char     description[160];
    char     user[96];
    char     arch[16];
    char     image_path[512];
    char     cmdline[512];
    int8_t   elevated;
    int8_t   uac_virt;
} ProcMetaCache;

static ProcMetaCache g_meta_cache[PROC_META_CACHE_MAX];
static size_t g_meta_cache_count = 0;

static ProcMetaCache *find_meta_cache(uint32_t pid, uint64_t create_time) {
    for (size_t i = 0; i < g_meta_cache_count; i++) {
        if (g_meta_cache[i].pid == pid && g_meta_cache[i].create_time == create_time) {
            return &g_meta_cache[i];
        }
    }
    return NULL;
}

static void populate_static_meta(HANDLE hProc, ProcEntry *e) {
    wchar_t wpath[512];
    DWORD wlen = 512;
    if (QueryFullProcessImageNameW(hProc, 0, wpath, &wlen) && wlen > 0) {
        utf16_to_utf8(wpath, e->image_path, sizeof(e->image_path));
        query_version_strings(wpath, e->publisher, sizeof(e->publisher),
                              e->description, sizeof(e->description));
    }

    /* User name & Elevation & UAC Virtualization */
    HANDLE hTok = NULL;
    if (OpenProcessToken(hProc, TOKEN_QUERY, &hTok)) {
        BYTE tbuf[256];
        DWORD ret_len = 0;
        if (GetTokenInformation(hTok, TokenUser, tbuf, sizeof(tbuf), &ret_len)) {
            TOKEN_USER *tu = (TOKEN_USER *)tbuf;
            wchar_t uname[64], udom[64];
            DWORD un_sz = 64, ud_sz = 64;
            SID_NAME_USE snu;
            if (LookupAccountSidW(NULL, tu->User.Sid, uname, &un_sz, udom, &ud_sz, &snu)) {
                utf16_to_utf8(uname, e->user, sizeof(e->user));
            }
        }
        TOKEN_ELEVATION elev;
        if (GetTokenInformation(hTok, TokenElevation, &elev, sizeof(elev), &ret_len)) {
            e->elevated = elev.TokenIsElevated ? 1 : 0;
        }
        DWORD v_allowed = 0, v_enabled = 0;
        if (GetTokenInformation(hTok, TokenVirtualizationAllowed, &v_allowed, sizeof(v_allowed), &ret_len) && v_allowed) {
            if (GetTokenInformation(hTok, TokenVirtualizationEnabled, &v_enabled, sizeof(v_enabled), &ret_len)) {
                e->uac_virt = v_enabled ? 1 : 0;
            }
        }
        CloseHandle(hTok);
    }

    /* Architecture */
    if (pIsWow64Process2) {
        USHORT proc_mach = 0, native_mach = 0;
        if (pIsWow64Process2(hProc, &proc_mach, &native_mach)) {
            if (proc_mach == IMAGE_FILE_MACHINE_UNKNOWN) {
                str_copy(e->arch, sizeof(e->arch), "x64");
            } else if (proc_mach == IMAGE_FILE_MACHINE_I386) {
                str_copy(e->arch, sizeof(e->arch), "x86");
            } else {
                snprintf(e->arch, sizeof(e->arch), "0x%X", proc_mach);
            }
        }
    } else {
        BOOL wow64 = FALSE;
        if (IsWow64Process(hProc, &wow64)) {
            str_copy(e->arch, sizeof(e->arch), wow64 ? "x86" : "x64");
        }
    }

    /* Command line via NtQueryInformationProcess(ProcessCommandLineInformation = 60) */
    if (pNtQueryInformationProcess) {
        BYTE cbuf[2048];
        ULONG rlen = 0;
        if (pNtQueryInformationProcess(hProc, TV_PROCESS_CMDLINE_INFO, cbuf, sizeof(cbuf), &rlen) == 0) {
            TV_UNICODE_STRING *us = (TV_UNICODE_STRING *)cbuf;
            if (us->Buffer && us->Length > 0) {
                utf16n_to_utf8(us->Buffer, (int)(us->Length / sizeof(wchar_t)),
                               e->cmdline, sizeof(e->cmdline));
            }
        }
    }
}

/* ---- Window enumeration for App type & Not Responding ---- */
#define WIN_PID_MAX 512
typedef struct {
    uint32_t pids[WIN_PID_MAX];
    bool     hung[WIN_PID_MAX];
    size_t   count;
} WinPidMap;

static BOOL CALLBACK enum_windows_cb(HWND hwnd, LPARAM lparam) {
    if (!IsWindowVisible(hwnd)) return TRUE;
    /* Skip tool/cloaked windows with no title and tiny size if needed, but standard visible top-level is good */
    if (GetWindowTextLengthW(hwnd) == 0) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return TRUE;

    WinPidMap *map = (WinPidMap *)lparam;
    bool is_hung = IsHungAppWindow(hwnd) != FALSE;

    for (size_t i = 0; i < map->count; i++) {
        if (map->pids[i] == pid) {
            if (is_hung) map->hung[i] = true;
            return TRUE;
        }
    }
    if (map->count < WIN_PID_MAX) {
        map->pids[map->count] = pid;
        map->hung[map->count] = is_hung;
        map->count++;
    }
    return TRUE;
}

void proc_list_init(ProcList *list) {
    memset(list, 0, sizeof(*list));
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    list->qpc_freq = (uint64_t)freq.QuadPart;
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    list->num_logical_cpus = si.dwNumberOfProcessors > 0 ? si.dwNumberOfProcessors : 1;
}

void proc_list_free(ProcList *list) {
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static const ProcEntry *find_prev_proc(const ProcList *prev, uint32_t pid, uint64_t create_time) {
    if (!prev || !prev->items) return NULL;
    for (size_t i = 0; i < prev->count; i++) {
        if (prev->items[i].pid == pid && prev->items[i].create_time == create_time) {
            return &prev->items[i];
        }
    }
    return NULL;
}

bool proc_list_refresh(ProcList *list, const ProcList *prev) {
    ensure_apis_loaded();
    if (!pNtQuerySystemInformation) return false;

    if (list->qpc_freq == 0) proc_list_init(list);

    ULONG buf_sz = 512 * 1024;
    BYTE *buf = (BYTE *)malloc(buf_sz);
    if (!buf) return false;

    ULONG ret_sz = 0;
    TV_NTSTATUS st = pNtQuerySystemInformation(TV_SYSTEM_PROCESS_INFO, buf, buf_sz, &ret_sz);
    while (st == TV_STATUS_INFO_LENGTH_MISMATCH) {
        buf_sz = ret_sz + 65536;
        BYTE *nb = (BYTE *)realloc(buf, buf_sz);
        if (!nb) {
            free(buf);
            return false;
        }
        buf = nb;
        st = pNtQuerySystemInformation(TV_SYSTEM_PROCESS_INFO, buf, buf_sz, &ret_sz);
    }
    if (st != 0) {
        free(buf);
        return false;
    }

    LARGE_INTEGER now_qpc;
    QueryPerformanceCounter(&now_qpc);
    list->snapshot_qpc = (uint64_t)now_qpc.QuadPart;

    double dt_sec = 0.0;
    if (prev && prev->snapshot_qpc > 0 && list->snapshot_qpc > prev->snapshot_qpc && list->qpc_freq > 0) {
        dt_sec = (double)(list->snapshot_qpc - prev->snapshot_qpc) / (double)list->qpc_freq;
    }

    WinPidMap win_map;
    win_map.count = 0;
    EnumWindows(enum_windows_cb, (LPARAM)&win_map);

    list->count = 0;
    size_t offset = 0;
    while (1) {
        TV_SYSTEM_PROCESS_INFORMATION *spi = (TV_SYSTEM_PROCESS_INFORMATION *)(buf + offset);

        if (list->count >= list->capacity) {
            size_t new_cap = list->capacity ? list->capacity * 2 : 512;
            ProcEntry *ni = (ProcEntry *)realloc(list->items, new_cap * sizeof(ProcEntry));
            if (!ni) break;
            list->items = ni;
            list->capacity = new_cap;
        }

        ProcEntry *e = &list->items[list->count++];
        memset(e, 0, sizeof(*e));
        e->elevated = -1;
        e->uac_virt = -1;

        e->pid = (uint32_t)(uintptr_t)spi->UniqueProcessId;
        e->ppid = (uint32_t)(uintptr_t)spi->InheritedFromUniqueProcessId;
        e->create_time = (uint64_t)spi->CreateTime.QuadPart;
        e->session_id = spi->SessionId;
        e->thread_count = spi->NumberOfThreads;
        e->handle_count = spi->HandleCount;
        e->base_priority = spi->BasePriority;

        if (e->pid == 0) {
            str_copy(e->name, sizeof(e->name), "System Idle Process");
        } else if (e->pid == 4) {
            str_copy(e->name, sizeof(e->name), "System");
        } else if (spi->ImageName.Buffer && spi->ImageName.Length > 0) {
            utf16n_to_utf8(spi->ImageName.Buffer, (int)(spi->ImageName.Length / sizeof(wchar_t)),
                           e->name, sizeof(e->name));
        } else {
            snprintf(e->name, sizeof(e->name), "PID %u", e->pid);
        }

        e->kernel_time_100ns = (uint64_t)spi->KernelTime.QuadPart;
        e->user_time_100ns = (uint64_t)spi->UserTime.QuadPart;
        e->cpu_time_ms = (e->kernel_time_100ns + e->user_time_100ns) / 10000ULL;

        e->mem_active = (uint64_t)spi->WorkingSetPrivateSize.QuadPart;
        e->mem_ws = (uint64_t)spi->WorkingSetSize;
        e->mem_peak_ws = (uint64_t)spi->PeakWorkingSetSize;
        e->mem_commit = (uint64_t)spi->PrivatePageCount;
        e->mem_paged = (uint64_t)spi->QuotaPagedPoolUsage;
        e->mem_nonpaged = (uint64_t)spi->QuotaNonPagedPoolUsage;
        e->page_faults = spi->PageFaultCount;

        e->io_reads = (uint64_t)spi->ReadOperationCount.QuadPart;
        e->io_writes = (uint64_t)spi->WriteOperationCount.QuadPart;
        e->io_other = (uint64_t)spi->OtherOperationCount.QuadPart;
        e->io_read_bytes = (uint64_t)spi->ReadTransferCount.QuadPart;
        e->io_write_bytes = (uint64_t)spi->WriteTransferCount.QuadPart;
        e->io_other_bytes = (uint64_t)spi->OtherTransferCount.QuadPart;

        /* Check suspended threads (ThreadState == 5 Waiting && WaitReason == 5 Suspended) */
        bool all_suspended = (spi->NumberOfThreads > 0);
        TV_SYSTEM_THREAD_INFORMATION *threads = (TV_SYSTEM_THREAD_INFORMATION *)(spi + 1);
        for (ULONG ti = 0; ti < spi->NumberOfThreads; ti++) {
            if (threads[ti].ThreadState != 5 || threads[ti].WaitReason != 5) {
                all_suspended = false;
                break;
            }
        }

        /* Window status */
        for (size_t wi = 0; wi < win_map.count; wi++) {
            if (win_map.pids[wi] == e->pid) {
                e->has_visible_window = true;
                e->is_hung = win_map.hung[wi];
                break;
            }
        }

        /* Delta calculations */
        const ProcEntry *pe = find_prev_proc(prev, e->pid, e->create_time);
        if (pe && dt_sec > 0.005) {
            uint64_t d_cpu = 0;
            if (e->kernel_time_100ns + e->user_time_100ns >= pe->kernel_time_100ns + pe->user_time_100ns) {
                d_cpu = (e->kernel_time_100ns + e->user_time_100ns) - (pe->kernel_time_100ns + pe->user_time_100ns);
            }
            double wall_100ns = dt_sec * 1e7;
            e->cpu_pct = ((double)d_cpu / (wall_100ns * (double)list->num_logical_cpus)) * 100.0;
            if (e->cpu_pct > 100.0) e->cpu_pct = 100.0;

            uint64_t d_io = 0;
            if (e->io_read_bytes >= pe->io_read_bytes) d_io += e->io_read_bytes - pe->io_read_bytes;
            if (e->io_write_bytes >= pe->io_write_bytes) d_io += e->io_write_bytes - pe->io_write_bytes;
            e->disk_bytes_sec = (double)d_io / dt_sec;

            if (e->page_faults >= pe->page_faults) {
                e->pf_delta = e->page_faults - pe->page_faults;
            }
        }

        /* Static metadata cache + dynamic per-handle metrics */
        ProcMetaCache *mc = find_meta_cache(e->pid, e->create_time);
        if (mc) {
            str_copy(e->publisher, sizeof(e->publisher), mc->publisher);
            str_copy(e->description, sizeof(e->description), mc->description);
            str_copy(e->user, sizeof(e->user), mc->user);
            str_copy(e->arch, sizeof(e->arch), mc->arch);
            str_copy(e->image_path, sizeof(e->image_path), mc->image_path);
            str_copy(e->cmdline, sizeof(e->cmdline), mc->cmdline);
            e->elevated = mc->elevated;
            e->uac_virt = mc->uac_virt;
        }

        if (e->pid > 4) {
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e->pid);
            if (hProc) {
                if (!mc) {
                    populate_static_meta(hProc, e);
                    if (g_meta_cache_count < PROC_META_CACHE_MAX) {
                        ProcMetaCache *nm = &g_meta_cache[g_meta_cache_count++];
                        nm->pid = e->pid;
                        nm->create_time = e->create_time;
                        str_copy(nm->publisher, sizeof(nm->publisher), e->publisher);
                        str_copy(nm->description, sizeof(nm->description), e->description);
                        str_copy(nm->user, sizeof(nm->user), e->user);
                        str_copy(nm->arch, sizeof(nm->arch), e->arch);
                        str_copy(nm->image_path, sizeof(nm->image_path), e->image_path);
                        str_copy(nm->cmdline, sizeof(nm->cmdline), e->cmdline);
                        nm->elevated = e->elevated;
                        nm->uac_virt = e->uac_virt;
                    }
                }
                e->priority_class = GetPriorityClass(hProc);
                e->gdi_objects = GetGuiResources(hProc, GR_GDIOBJECTS);
                e->user_objects = GetGuiResources(hProc, GR_USEROBJECTS);

                if (pGetProcessInformation) {
                    /* ProcessPowerThrottling = 4 */
                    struct { ULONG Version; ULONG ControlMask; ULONG StateMask; } pt = {1, 0, 0};
                    if (pGetProcessInformation(hProc, 4, &pt, sizeof(pt))) {
                        if (pt.StateMask & 1) e->efficiency_mode = true;
                    }
                }
                CloseHandle(hProc);
            }
        } else {
            str_copy(e->user, sizeof(e->user), "SYSTEM");
            str_copy(e->publisher, sizeof(e->publisher), "Microsoft Corporation");
            str_copy(e->arch, sizeof(e->arch), "x64");
        }

        /* Status classification */
        if (e->is_hung) {
            e->status = PROC_STATUS_NOT_RESPONDING;
        } else if (all_suspended) {
            e->status = PROC_STATUS_SUSPENDED;
        } else if (e->efficiency_mode) {
            e->status = PROC_STATUS_EFFICIENCY;
        } else {
            e->status = PROC_STATUS_RUNNING;
        }

        /* Type classification */
        if (e->has_visible_window) {
            e->type = PROC_TYPE_APP;
        } else if (e->pid <= 4 || e->session_id == 0 ||
                   stristr_ascii(e->image_path, "\\Windows\\") != NULL) {
            e->type = PROC_TYPE_WINDOWS;
        } else {
            e->type = PROC_TYPE_BACKGROUND;
        }

        if (spi->NextEntryOffset == 0) break;
        offset += spi->NextEntryOffset;
    }

    free(buf);
    return true;
}

const char *proc_status_str(ProcStatus st) {
    switch (st) {
        case PROC_STATUS_SUSPENDED:      return "Suspended";
        case PROC_STATUS_EFFICIENCY:     return "Efficiency";
        case PROC_STATUS_NOT_RESPONDING: return "Not responding";
        default:                         return "Running";
    }
}

const char *proc_type_str(ProcType tp) {
    switch (tp) {
        case PROC_TYPE_APP:     return "App";
        case PROC_TYPE_WINDOWS: return "Windows";
        default:                return "Background";
    }
}

const char *proc_search_scope_str(SearchScope sc) {
    switch (sc) {
        case SCOPE_NAME:      return "Name";
        case SCOPE_PID:       return "PID";
        case SCOPE_PUBLISHER: return "Publisher";
        default:              return "All(Name/PID/Pub)";
    }
}

const char *proc_filter_preset_str(FilterPreset fp) {
    switch (fp) {
        case FILTER_APPS:       return "Apps";
        case FILTER_BACKGROUND: return "Background";
        case FILTER_WINDOWS:    return "Windows";
        case FILTER_ACTIVE_CPU: return "Active CPU (>0.1%)";
        case FILTER_SUSPENDED:  return "Suspended";
        case FILTER_ELEVATED:   return "Elevated";
        default:                return "All";
    }
}

static const char *priority_str(uint32_t pc, int32_t base) {
    switch (pc) {
        case REALTIME_PRIORITY_CLASS:     return "Realtime";
        case HIGH_PRIORITY_CLASS:         return "High";
        case ABOVE_NORMAL_PRIORITY_CLASS: return "AboveNorm";
        case NORMAL_PRIORITY_CLASS:       return "Normal";
        case BELOW_NORMAL_PRIORITY_CLASS: return "BelowNorm";
        case IDLE_PRIORITY_CLASS:         return "Low";
        default:
            if (base >= 13) return "High";
            if (base >= 10) return "AboveNorm";
            if (base >= 8)  return "Normal";
            if (base >= 6)  return "BelowNorm";
            return "Low";
    }
}

void proc_format_cell(const ProcEntry *p, ProcColId col, char *out, size_t cap) {
    switch (col) {
        case COL_NAME:           str_copy(out, cap, p->name); break;
        case COL_PID:            snprintf(out, cap, "%u", p->pid); break;
        case COL_STATUS:         str_copy(out, cap, proc_status_str(p->status)); break;
        case COL_TYPE:           str_copy(out, cap, proc_type_str(p->type)); break;
        case COL_CPU_PCT:        snprintf(out, cap, "%.1f%%", p->cpu_pct); break;
        case COL_CPU_TIME:       fmt_duration_ms(p->cpu_time_ms, out, cap); break;
        case COL_MEM_ACTIVE:     fmt_bytes(p->mem_active, out, cap); break;
        case COL_MEM_WS:         fmt_bytes(p->mem_ws, out, cap); break;
        case COL_MEM_PEAK_WS:    fmt_bytes(p->mem_peak_ws, out, cap); break;
        case COL_MEM_COMMIT:     fmt_bytes(p->mem_commit, out, cap); break;
        case COL_MEM_PAGED:      fmt_bytes(p->mem_paged, out, cap); break;
        case COL_MEM_NONPAGED:   fmt_bytes(p->mem_nonpaged, out, cap); break;
        case COL_PAGE_FAULTS:    fmt_count(p->page_faults, out, cap); break;
        case COL_PF_DELTA:       snprintf(out, cap, "%u", p->pf_delta); break;
        case COL_DISK_RATE:      fmt_rate(p->disk_bytes_sec, out, cap); break;
        case COL_IO_READS:       fmt_count(p->io_reads, out, cap); break;
        case COL_IO_WRITES:      fmt_count(p->io_writes, out, cap); break;
        case COL_IO_OTHER:       fmt_count(p->io_other, out, cap); break;
        case COL_IO_READ_BYTES:  fmt_bytes(p->io_read_bytes, out, cap); break;
        case COL_IO_WRITE_BYTES: fmt_bytes(p->io_write_bytes, out, cap); break;
        case COL_IO_OTHER_BYTES: fmt_bytes(p->io_other_bytes, out, cap); break;
        case COL_PUBLISHER:      str_copy(out, cap, p->publisher[0] ? p->publisher : "-"); break;
        case COL_DESCRIPTION:    str_copy(out, cap, p->description[0] ? p->description : "-"); break;
        case COL_USER:           str_copy(out, cap, p->user[0] ? p->user : "-"); break;
        case COL_SESSION_ID:     snprintf(out, cap, "%u", p->session_id); break;
        case COL_PRIORITY:       str_copy(out, cap, priority_str(p->priority_class, p->base_priority)); break;
        case COL_HANDLES:        snprintf(out, cap, "%u", p->handle_count); break;
        case COL_THREADS:        snprintf(out, cap, "%u", p->thread_count); break;
        case COL_GDI_OBJECTS:    snprintf(out, cap, "%u", p->gdi_objects); break;
        case COL_USER_OBJECTS:   snprintf(out, cap, "%u", p->user_objects); break;
        case COL_ARCH:           str_copy(out, cap, p->arch[0] ? p->arch : "-"); break;
        case COL_ELEVATED:       str_copy(out, cap, p->elevated == 1 ? "Yes" : (p->elevated == 0 ? "No" : "-")); break;
        case COL_UAC_VIRT:       str_copy(out, cap, p->uac_virt == 1 ? "Enabled" : (p->uac_virt == 0 ? "Disabled" : "N/A")); break;
        case COL_EFFICIENCY:     str_copy(out, cap, p->efficiency_mode ? "On" : "Off"); break;
        case COL_PPID:           snprintf(out, cap, "%u", p->ppid); break;
        case COL_IMAGE_PATH:     str_copy(out, cap, p->image_path[0] ? p->image_path : "-"); break;
        case COL_CMDLINE:        str_copy(out, cap, p->cmdline[0] ? p->cmdline : "-"); break;
        default:                 out[0] = '\0'; break;
    }
}

/* ---- Filtering & Sorting ---- */
static const ProcList *g_sort_list = NULL;
static ProcColId g_sort_col = COL_CPU_PCT;
static bool g_sort_desc = true;

static int cmp_u64(uint64_t a, uint64_t b) { return (a > b) - (a < b); }
static int cmp_dbl(double a, double b)     { return (a > b) - (a < b); }

static int proc_sort_cmp(const void *pa, const void *pb) {
    size_t ia = *(const size_t *)pa;
    size_t ib = *(const size_t *)pb;
    const ProcEntry *a = &g_sort_list->items[ia];
    const ProcEntry *b = &g_sort_list->items[ib];
    int r = 0;

    switch (g_sort_col) {
        case COL_NAME:           r = stricmp_ascii(a->name, b->name); break;
        case COL_PID:            r = cmp_u64(a->pid, b->pid); break;
        case COL_STATUS:         r = cmp_u64(a->status, b->status); break;
        case COL_TYPE:           r = cmp_u64(a->type, b->type); break;
        case COL_CPU_PCT:        r = cmp_dbl(a->cpu_pct, b->cpu_pct); break;
        case COL_CPU_TIME:       r = cmp_u64(a->cpu_time_ms, b->cpu_time_ms); break;
        case COL_MEM_ACTIVE:     r = cmp_u64(a->mem_active, b->mem_active); break;
        case COL_MEM_WS:         r = cmp_u64(a->mem_ws, b->mem_ws); break;
        case COL_MEM_PEAK_WS:    r = cmp_u64(a->mem_peak_ws, b->mem_peak_ws); break;
        case COL_MEM_COMMIT:     r = cmp_u64(a->mem_commit, b->mem_commit); break;
        case COL_MEM_PAGED:      r = cmp_u64(a->mem_paged, b->mem_paged); break;
        case COL_MEM_NONPAGED:   r = cmp_u64(a->mem_nonpaged, b->mem_nonpaged); break;
        case COL_PAGE_FAULTS:    r = cmp_u64(a->page_faults, b->page_faults); break;
        case COL_PF_DELTA:       r = cmp_u64(a->pf_delta, b->pf_delta); break;
        case COL_DISK_RATE:      r = cmp_dbl(a->disk_bytes_sec, b->disk_bytes_sec); break;
        case COL_IO_READS:       r = cmp_u64(a->io_reads, b->io_reads); break;
        case COL_IO_WRITES:      r = cmp_u64(a->io_writes, b->io_writes); break;
        case COL_IO_OTHER:       r = cmp_u64(a->io_other, b->io_other); break;
        case COL_IO_READ_BYTES:  r = cmp_u64(a->io_read_bytes, b->io_read_bytes); break;
        case COL_IO_WRITE_BYTES: r = cmp_u64(a->io_write_bytes, b->io_write_bytes); break;
        case COL_IO_OTHER_BYTES: r = cmp_u64(a->io_other_bytes, b->io_other_bytes); break;
        case COL_PUBLISHER:      r = stricmp_ascii(a->publisher, b->publisher); break;
        case COL_DESCRIPTION:    r = stricmp_ascii(a->description, b->description); break;
        case COL_USER:           r = stricmp_ascii(a->user, b->user); break;
        case COL_SESSION_ID:     r = cmp_u64(a->session_id, b->session_id); break;
        case COL_PRIORITY:       r = (a->base_priority > b->base_priority) - (a->base_priority < b->base_priority); break;
        case COL_HANDLES:        r = cmp_u64(a->handle_count, b->handle_count); break;
        case COL_THREADS:        r = cmp_u64(a->thread_count, b->thread_count); break;
        case COL_GDI_OBJECTS:    r = cmp_u64(a->gdi_objects, b->gdi_objects); break;
        case COL_USER_OBJECTS:   r = cmp_u64(a->user_objects, b->user_objects); break;
        case COL_ARCH:           r = stricmp_ascii(a->arch, b->arch); break;
        case COL_ELEVATED:       r = (a->elevated > b->elevated) - (a->elevated < b->elevated); break;
        case COL_UAC_VIRT:       r = (a->uac_virt > b->uac_virt) - (a->uac_virt < b->uac_virt); break;
        case COL_EFFICIENCY:     r = (a->efficiency_mode > b->efficiency_mode) - (a->efficiency_mode < b->efficiency_mode); break;
        case COL_PPID:           r = cmp_u64(a->ppid, b->ppid); break;
        case COL_IMAGE_PATH:     r = stricmp_ascii(a->image_path, b->image_path); break;
        case COL_CMDLINE:        r = stricmp_ascii(a->cmdline, b->cmdline); break;
        default: break;
    }

    if (g_sort_desc) r = -r;
    if (r == 0) r = cmp_u64(a->pid, b->pid);
    return r;
}

static bool matches_filter(const ProcEntry *p, FilterPreset fp) {
    switch (fp) {
        case FILTER_APPS:       return p->type == PROC_TYPE_APP;
        case FILTER_BACKGROUND: return p->type == PROC_TYPE_BACKGROUND;
        case FILTER_WINDOWS:    return p->type == PROC_TYPE_WINDOWS;
        case FILTER_ACTIVE_CPU: return p->cpu_pct >= 0.1;
        case FILTER_SUSPENDED:  return p->status == PROC_STATUS_SUSPENDED;
        case FILTER_ELEVATED:   return p->elevated == 1;
        default:                return true;
    }
}

static bool matches_search(const ProcEntry *p, const char *query, SearchScope scope) {
    if (!query || query[0] == '\0') return true;

    const char *q = query;
    SearchScope eff = scope;
    bool force_user = false;

    if (strncmp(q, "name:", 5) == 0) {
        eff = SCOPE_NAME; q += 5;
    } else if (strncmp(q, "pid:", 4) == 0) {
        eff = SCOPE_PID; q += 4;
    } else if (strncmp(q, "pub:", 4) == 0) {
        eff = SCOPE_PUBLISHER; q += 4;
    } else if (strncmp(q, "user:", 5) == 0) {
        force_user = true; q += 5;
    }
    while (*q == ' ') q++;
    if (*q == '\0') return true;

    if (force_user) {
        return stristr_ascii(p->user, q) != NULL;
    }

    char pid_buf[16];
    snprintf(pid_buf, sizeof(pid_buf), "%u", p->pid);

    switch (eff) {
        case SCOPE_NAME:
            return stristr_ascii(p->name, q) != NULL;
        case SCOPE_PID:
            return strstr(pid_buf, q) != NULL;
        case SCOPE_PUBLISHER:
            return stristr_ascii(p->publisher, q) != NULL;
        default:
            return stristr_ascii(p->name, q) != NULL ||
                   strstr(pid_buf, q) != NULL ||
                   stristr_ascii(p->publisher, q) != NULL;
    }
}

size_t proc_filter_and_sort(
    const ProcList *list,
    const char *query,
    SearchScope scope,
    FilterPreset filter,
    ProcColId sort_col,
    bool sort_desc,
    size_t *out_indices,
    size_t out_cap)
{
    if (!list || !out_indices || out_cap == 0) return 0;
    size_t n = 0;
    for (size_t i = 0; i < list->count && n < out_cap; i++) {
        const ProcEntry *p = &list->items[i];
        if (!matches_filter(p, filter)) continue;
        if (!matches_search(p, query, scope)) continue;
        out_indices[n++] = i;
    }
    g_sort_list = list;
    g_sort_col = sort_col;
    g_sort_desc = sort_desc;
    qsort(out_indices, n, sizeof(size_t), proc_sort_cmp);
    return n;
}

/* ---- End Task actions ---- */
bool proc_terminate(uint32_t pid, DWORD *out_err) {
    if (pid <= 4) {
        if (out_err) *out_err = ERROR_ACCESS_DENIED;
        return false;
    }
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) {
        if (out_err) *out_err = GetLastError();
        return false;
    }
    BOOL ok = TerminateProcess(h, 1);
    DWORD err = ok ? 0 : GetLastError();
    CloseHandle(h);
    if (out_err) *out_err = err;
    return ok != FALSE;
}

static void kill_children_rec(const ProcList *list, uint32_t pid, uint64_t parent_create_time, int *killed, DWORD *last_err) {
    for (size_t i = 0; i < list->count; i++) {
        const ProcEntry *c = &list->items[i];
        if (c->pid > 4 && c->ppid == pid && c->create_time >= parent_create_time) {
            kill_children_rec(list, c->pid, c->create_time, killed, last_err);
            DWORD err = 0;
            if (proc_terminate(c->pid, &err)) {
                (*killed)++;
            } else if (last_err) {
                *last_err = err;
            }
        }
    }
}

bool proc_terminate_tree(const ProcList *list, uint32_t pid, int *out_killed, DWORD *out_err) {
    int killed = 0;
    DWORD last_err = 0;
    uint64_t p_ctime = 0;
    for (size_t i = 0; i < list->count; i++) {
        if (list->items[i].pid == pid) {
            p_ctime = list->items[i].create_time;
            break;
        }
    }
    kill_children_rec(list, pid, p_ctime, &killed, &last_err);
    bool root_ok = proc_terminate(pid, &last_err);
    if (root_ok) killed++;
    if (out_killed) *out_killed = killed;
    if (out_err) *out_err = last_err;
    return root_ok;
}

typedef struct {
    uint32_t pid;
    int      sent;
} CloseCtx;

static BOOL CALLBACK close_win_cb(HWND hwnd, LPARAM lp) {
    CloseCtx *ctx = (CloseCtx *)lp;
    DWORD wpid = 0;
    GetWindowThreadProcessId(hwnd, &wpid);
    if (wpid == ctx->pid && IsWindowVisible(hwnd)) {
        if (PostMessageW(hwnd, WM_CLOSE, 0, 0)) {
            ctx->sent++;
        }
    }
    return TRUE;
}

bool proc_close_graceful(uint32_t pid, int *out_windows) {
    CloseCtx ctx = { pid, 0 };
    EnumWindows(close_win_cb, (LPARAM)&ctx);
    if (out_windows) *out_windows = ctx.sent;
    return ctx.sent > 0;
}

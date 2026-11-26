#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include "perf_info.h"
#include <pdh.h>
#include <psapi.h>

typedef LONG (WINAPI *PFN_NtQuerySysInfo_Perf)(ULONG, PVOID, ULONG, PULONG);
static PFN_NtQuerySysInfo_Perf pNtQSI_Perf = NULL;

typedef struct {
    LARGE_INTEGER IdleTime;
    LARGE_INTEGER KernelTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER DpcTime;
    LARGE_INTEGER InterruptTime;
    ULONG         InterruptCount;
} TV_SYS_PROC_PERF_INFO;

/* Previous CPU counters */
static bool g_has_prev_sys_times = false;
static uint64_t g_prev_idle = 0, g_prev_kernel = 0, g_prev_user = 0;
static TV_SYS_PROC_PERF_INFO g_prev_cores[PERF_MAX_CORES];
static bool g_has_prev_cores = false;

/* Previous NIC counters */
typedef struct {
    uint64_t luid_value;
    uint64_t rx_bytes;
    uint64_t tx_bytes;
} PrevNicSample;
static PrevNicSample g_prev_nics[64];
static size_t g_prev_nic_count = 0;
static uint64_t g_prev_nic_qpc = 0;
static uint64_t g_qpc_freq = 0;

/* PDH Disk query */
static PDH_HQUERY g_pdh_query = NULL;
static PDH_HCOUNTER g_pdh_disk_time = NULL;
static PDH_HCOUNTER g_pdh_disk_read = NULL;
static PDH_HCOUNTER g_pdh_disk_write = NULL;
static bool g_pdh_ok = false;

static void push_hist(double *arr, int *len, double val) {
    if (*len < PERF_HISTORY_LEN) {
        arr[*len] = val;
    } else {
        memmove(arr, arr + 1, sizeof(double) * (PERF_HISTORY_LEN - 1));
        arr[PERF_HISTORY_LEN - 1] = val;
    }
}

static void read_reg_str(HKEY root, const wchar_t *subkey, const wchar_t *valname, char *out, size_t cap) {
    HKEY hk = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        wchar_t wbuf[256];
        DWORD sz = sizeof(wbuf);
        DWORD type = 0;
        if (RegQueryValueExW(hk, valname, NULL, &type, (LPBYTE)wbuf, &sz) == ERROR_SUCCESS &&
            (type == REG_SZ || type == REG_EXPAND_SZ)) {
            wbuf[255] = L'\0';
            /* Trim leading spaces */
            wchar_t *p = wbuf;
            while (*p == L' ') p++;
            utf16_to_utf8(p, out, cap);
        }
        RegCloseKey(hk);
    }
}

static void read_reg_dword(HKEY root, const wchar_t *subkey, const wchar_t *valname, uint32_t *out) {
    HKEY hk = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        DWORD val = 0, sz = sizeof(val), type = 0;
        if (RegQueryValueExW(hk, valname, NULL, &type, (LPBYTE)&val, &sz) == ERROR_SUCCESS && type == REG_DWORD) {
            *out = val;
        }
        RegCloseKey(hk);
    }
}

static void read_gpu_info(PerfState *ps) {
    const wchar_t *gpu_key = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000";
    read_reg_str(HKEY_LOCAL_MACHINE, gpu_key, L"DriverDesc", ps->gpu_name, sizeof(ps->gpu_name));
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, gpu_key, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        uint64_t qw = 0;
        DWORD sz = sizeof(qw), type = 0;
        if (RegQueryValueExW(hk, L"HardwareInformation.qwMemorySize", NULL, &type, (LPBYTE)&qw, &sz) == ERROR_SUCCESS &&
            type == REG_QWORD) {
            ps->gpu_vram_bytes = qw;
        } else {
            DWORD dw = 0;
            sz = sizeof(dw);
            if (RegQueryValueExW(hk, L"HardwareInformation.MemorySize", NULL, &type, (LPBYTE)&dw, &sz) == ERROR_SUCCESS &&
                type == REG_DWORD) {
                ps->gpu_vram_bytes = (uint64_t)dw;
            }
        }
        RegCloseKey(hk);
    }
}

void perf_init(PerfState *ps) {
    memset(ps, 0, sizeof(*ps));

    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    g_qpc_freq = (uint64_t)fq.QuadPart;

    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        pNtQSI_Perf = (PFN_NtQuerySysInfo_Perf)(void *)GetProcAddress(ntdll, "NtQuerySystemInformation");
    }

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    ps->cpu_cores = si.dwNumberOfProcessors > 0 ? si.dwNumberOfProcessors : 1;
    if (ps->cpu_cores > PERF_MAX_CORES) ps->cpu_cores = PERF_MAX_CORES;

    read_reg_str(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                 L"ProcessorNameString", ps->cpu_name, sizeof(ps->cpu_name));
    read_reg_dword(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                   L"~MHz", &ps->cpu_mhz);
    read_gpu_info(ps);

    if (PdhOpenQueryA(NULL, 0, &g_pdh_query) == ERROR_SUCCESS) {
        if (PdhAddEnglishCounterA(g_pdh_query, "\\PhysicalDisk(_Total)\\% Disk Time", 0, &g_pdh_disk_time) == ERROR_SUCCESS &&
            PdhAddEnglishCounterA(g_pdh_query, "\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", 0, &g_pdh_disk_read) == ERROR_SUCCESS &&
            PdhAddEnglishCounterA(g_pdh_query, "\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", 0, &g_pdh_disk_write) == ERROR_SUCCESS) {
            PdhCollectQueryData(g_pdh_query);
            g_pdh_ok = true;
        }
    }
}

void perf_shutdown(void) {
    if (g_pdh_query) {
        PdhCloseQuery(g_pdh_query);
        g_pdh_query = NULL;
    }
    g_pdh_ok = false;
}

static uint64_t ft_to_u64(FILETIME ft) {
    return ((uint64_t)ft.dwHighDateTime << 32) | (uint64_t)ft.dwLowDateTime;
}

static void update_cpu(PerfState *ps) {
    FILETIME ft_idle, ft_kernel, ft_user;
    if (GetSystemTimes(&ft_idle, &ft_kernel, &ft_user)) {
        uint64_t idle = ft_to_u64(ft_idle);
        uint64_t kernel = ft_to_u64(ft_kernel);
        uint64_t user = ft_to_u64(ft_user);
        if (g_has_prev_sys_times) {
            uint64_t d_idle = idle - g_prev_idle;
            uint64_t d_kernel = kernel - g_prev_kernel;
            uint64_t d_user = user - g_prev_user;
            uint64_t d_total = d_kernel + d_user;
            if (d_total > 0 && d_kernel >= d_idle) {
                double busy = (double)((d_kernel - d_idle) + d_user);
                ps->cpu_total_pct = (busy / (double)d_total) * 100.0;
                if (ps->cpu_total_pct < 0.0) ps->cpu_total_pct = 0.0;
                if (ps->cpu_total_pct > 100.0) ps->cpu_total_pct = 100.0;
            }
        }
        g_prev_idle = idle;
        g_prev_kernel = kernel;
        g_prev_user = user;
        g_has_prev_sys_times = true;
    }

    if (pNtQSI_Perf) {
        TV_SYS_PROC_PERF_INFO cores[PERF_MAX_CORES];
        ULONG ret = 0;
        if (pNtQSI_Perf(8 /* SystemProcessorPerformanceInformation */, cores,
                        (ULONG)(ps->cpu_cores * sizeof(TV_SYS_PROC_PERF_INFO)), &ret) == 0) {
            uint32_t ncores = ret / (ULONG)sizeof(TV_SYS_PROC_PERF_INFO);
            if (ncores > ps->cpu_cores) ncores = ps->cpu_cores;
            if (g_has_prev_cores) {
                for (uint32_t i = 0; i < ncores; i++) {
                    uint64_t d_idle = (uint64_t)(cores[i].IdleTime.QuadPart - g_prev_cores[i].IdleTime.QuadPart);
                    uint64_t d_kern = (uint64_t)(cores[i].KernelTime.QuadPart - g_prev_cores[i].KernelTime.QuadPart);
                    uint64_t d_user = (uint64_t)(cores[i].UserTime.QuadPart - g_prev_cores[i].UserTime.QuadPart);
                    uint64_t d_tot = d_kern + d_user;
                    if (d_tot > 0 && d_kern >= d_idle) {
                        double pct = ((double)((d_kern - d_idle) + d_user) / (double)d_tot) * 100.0;
                        if (pct < 0.0) pct = 0.0;
                        if (pct > 100.0) pct = 100.0;
                        ps->cpu_core_pct[i] = pct;
                    }
                }
            }
            memcpy(g_prev_cores, cores, ncores * sizeof(TV_SYS_PROC_PERF_INFO));
            g_has_prev_cores = true;
        }
    }

    ps->uptime_ms = GetTickCount64();
}

static void update_memory(PerfState *ps) {
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        ps->mem_total = ms.ullTotalPhys;
        ps->mem_avail = ms.ullAvailPhys;
        ps->mem_in_use = (ps->mem_total >= ps->mem_avail) ? (ps->mem_total - ps->mem_avail) : 0;
        ps->mem_pct = ps->mem_total > 0 ? ((double)ps->mem_in_use / (double)ps->mem_total) * 100.0 : 0.0;
    }

    PERFORMANCE_INFORMATION pi;
    pi.cb = sizeof(pi);
    if (GetPerformanceInfo(&pi, sizeof(pi))) {
        uint64_t pgsz = (uint64_t)pi.PageSize;
        ps->mem_committed = (uint64_t)pi.CommitTotal * pgsz;
        ps->mem_commit_limit = (uint64_t)pi.CommitLimit * pgsz;
        ps->mem_cached = (uint64_t)pi.SystemCache * pgsz;
        ps->mem_paged_pool = (uint64_t)pi.KernelPaged * pgsz;
        ps->mem_nonpaged_pool = (uint64_t)pi.KernelNonpaged * pgsz;
        ps->total_processes = pi.ProcessCount;
        ps->total_threads = pi.ThreadCount;
        ps->total_handles = pi.HandleCount;
    }
}

static void update_disk(PerfState *ps) {
    if (g_pdh_ok && g_pdh_query) {
        if (PdhCollectQueryData(g_pdh_query) == ERROR_SUCCESS) {
            PDH_FMT_COUNTERVALUE val;
            if (PdhGetFormattedCounterValue(g_pdh_disk_time, PDH_FMT_DOUBLE, NULL, &val) == ERROR_SUCCESS) {
                double pct = val.doubleValue;
                if (pct < 0.0) pct = 0.0;
                if (pct > 100.0) pct = 100.0;
                ps->disk_active_pct = pct;
            }
            if (PdhGetFormattedCounterValue(g_pdh_disk_read, PDH_FMT_DOUBLE, NULL, &val) == ERROR_SUCCESS) {
                ps->disk_read_bps = val.doubleValue > 0.0 ? val.doubleValue : 0.0;
            }
            if (PdhGetFormattedCounterValue(g_pdh_disk_write, PDH_FMT_DOUBLE, NULL, &val) == ERROR_SUCCESS) {
                ps->disk_write_bps = val.doubleValue > 0.0 ? val.doubleValue : 0.0;
            }
        }
    }

    /* Logical volumes */
    ps->volume_count = 0;
    wchar_t drives[512];
    DWORD len = GetLogicalDriveStringsW(512, drives);
    if (len > 0 && len < 512) {
        for (wchar_t *d = drives; *d && ps->volume_count < PERF_MAX_VOLUMES; d += wcslen(d) + 1) {
            UINT dtype = GetDriveTypeW(d);
            if (dtype != DRIVE_FIXED && dtype != DRIVE_REMOVABLE) continue;
            ULARGE_INTEGER avail, total, free_b;
            if (GetDiskFreeSpaceExW(d, &avail, &total, &free_b) && total.QuadPart > 0) {
                PerfVolume *v = &ps->volumes[ps->volume_count++];
                memset(v, 0, sizeof(*v));
                snprintf(v->letter, sizeof(v->letter), "%c:", (char)d[0]);
                v->total_bytes = total.QuadPart;
                v->free_bytes = free_b.QuadPart;
                v->used_pct = ((double)(total.QuadPart - free_b.QuadPart) / (double)total.QuadPart) * 100.0;

                wchar_t wlabel[64] = {0}, wfs[16] = {0};
                if (GetVolumeInformationW(d, wlabel, 64, NULL, NULL, NULL, wfs, 16)) {
                    utf16_to_utf8(wlabel, v->label, sizeof(v->label));
                    utf16_to_utf8(wfs, v->fs, sizeof(v->fs));
                }
            }
        }
    }
}

static void update_network(PerfState *ps) {
    ps->nic_count = 0;
    ps->net_rx_bps = 0.0;
    ps->net_tx_bps = 0.0;

    LARGE_INTEGER now_qpc;
    QueryPerformanceCounter(&now_qpc);
    double dt = 0.0;
    if (g_prev_nic_qpc > 0 && (uint64_t)now_qpc.QuadPart > g_prev_nic_qpc && g_qpc_freq > 0) {
        dt = (double)((uint64_t)now_qpc.QuadPart - g_prev_nic_qpc) / (double)g_qpc_freq;
    }

    PMIB_IF_TABLE2 table = NULL;
    if (GetIfTable2(&table) == NO_ERROR && table) {
        PrevNicSample cur_samples[64];
        size_t cur_scount = 0;

        for (ULONG i = 0; i < table->NumEntries; i++) {
            MIB_IF_ROW2 *row = &table->Table[i];
            if (row->InterfaceAndOperStatusFlags.FilterInterface) continue;
            if (row->Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            if (row->OperStatus != IfOperStatusUp && row->InOctets == 0 && row->OutOctets == 0) continue;

            uint64_t luid = row->InterfaceLuid.Value;
            uint64_t rx = row->InOctets;
            uint64_t tx = row->OutOctets;

            double rx_rate = 0.0, tx_rate = 0.0;
            if (dt > 0.01) {
                for (size_t j = 0; j < g_prev_nic_count; j++) {
                    if (g_prev_nics[j].luid_value == luid) {
                        if (rx >= g_prev_nics[j].rx_bytes) rx_rate = (double)(rx - g_prev_nics[j].rx_bytes) / dt;
                        if (tx >= g_prev_nics[j].tx_bytes) tx_rate = (double)(tx - g_prev_nics[j].tx_bytes) / dt;
                        break;
                    }
                }
            }

            if (cur_scount < 64) {
                cur_samples[cur_scount].luid_value = luid;
                cur_samples[cur_scount].rx_bytes = rx;
                cur_samples[cur_scount].tx_bytes = tx;
                cur_scount++;
            }

            if (ps->nic_count < PERF_MAX_NICS && row->OperStatus == IfOperStatusUp) {
                PerfNic *nic = &ps->nics[ps->nic_count++];
                memset(nic, 0, sizeof(*nic));
                utf16_to_utf8(row->Alias, nic->name, sizeof(nic->name));
                utf16_to_utf8(row->Description, nic->desc, sizeof(nic->desc));
                nic->link_speed_bps = row->TransmitLinkSpeed;
                nic->rx_bytes_total = rx;
                nic->tx_bytes_total = tx;
                nic->rx_bytes_sec = rx_rate;
                nic->tx_bytes_sec = tx_rate;
                nic->luid_value = luid;
                nic->oper_up = true;

                ps->net_rx_bps += rx_rate;
                ps->net_tx_bps += tx_rate;
            }
        }
        memcpy(g_prev_nics, cur_samples, cur_scount * sizeof(PrevNicSample));
        g_prev_nic_count = cur_scount;
        FreeMibTable(table);
    }
    g_prev_nic_qpc = (uint64_t)now_qpc.QuadPart;
}

void perf_update(PerfState *ps) {
    update_cpu(ps);
    update_memory(ps);
    update_disk(ps);
    update_network(ps);

    int len = ps->hist_len;
    push_hist(ps->hist_cpu, &len, ps->cpu_total_pct);
    push_hist(ps->hist_mem, &len, ps->mem_pct);
    push_hist(ps->hist_disk, &len, ps->disk_active_pct);
    push_hist(ps->hist_disk_rw, &len, ps->disk_read_bps + ps->disk_write_bps);
    push_hist(ps->hist_net_rx, &len, ps->net_rx_bps);
    push_hist(ps->hist_net_tx, &len, ps->net_tx_bps);
    if (ps->hist_len < PERF_HISTORY_LEN) ps->hist_len++;
}

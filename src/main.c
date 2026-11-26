#include "common.h"
#include "tui.h"
#include "proc_info.h"
#include "perf_info.h"
#include "startup_info.h"
#include "ui.h"

static void enable_debug_privilege(void) {
    HANDLE hTok = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hTok)) {
        return;
    }
    LUID luid;
    if (LookupPrivilegeValueW(NULL, L"SeDebugPrivilege", &luid)) {
        TOKEN_PRIVILEGES tp;
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hTok, FALSE, &tp, sizeof(tp), NULL, NULL);
    }
    CloseHandle(hTok);
}

static int run_self_test(void) {
    printf("taskview --self-test\n");
    printf("====================\n");

    ProcList p1, p2;
    proc_list_init(&p1);
    proc_list_init(&p2);

    PerfState perf;
    perf_init(&perf);

    StartupList sl;
    startup_list_init(&sl);

    if (!proc_list_refresh(&p1, NULL)) {
        printf("FAIL: proc_list_refresh (1) failed\n");
        return 1;
    }
    perf_update(&perf);
    Sleep(250);

    if (!proc_list_refresh(&p2, &p1)) {
        printf("FAIL: proc_list_refresh (2) failed\n");
        return 1;
    }
    perf_update(&perf);
    startup_list_refresh(&sl);

    printf("Processes enumerated : %zu (logical CPUs: %u)\n", p2.count, p2.num_logical_cpus);
    if (p2.count == 0) {
        printf("FAIL: 0 processes enumerated\n");
        return 1;
    }

    /* Sort by CPU desc */
    size_t *idx = (size_t *)malloc(p2.count * sizeof(size_t));
    size_t n_all = proc_filter_and_sort(&p2, "", SCOPE_ALL, FILTER_ALL, COL_CPU_PCT, true, idx, p2.count);
    printf("Top 5 processes by CPU:\n");
    for (size_t i = 0; i < n_all && i < 5; i++) {
        const ProcEntry *e = &p2.items[idx[i]];
        char mem[24], dsk[24];
        fmt_bytes(e->mem_active, mem, sizeof(mem));
        fmt_rate(e->disk_bytes_sec, dsk, sizeof(dsk));
        printf("  %-24s PID=%-6u CPU=%5.1f%%  Mem=%-9s Disk=%-10s Pub=%s\n",
               e->name, e->pid, e->cpu_pct, mem, dsk, e->publisher[0] ? e->publisher : "-");
    }

    /* Search by name, PID, publisher */
    size_t n_name = proc_filter_and_sort(&p2, "svchost", SCOPE_NAME, FILTER_ALL, COL_PID, false, idx, p2.count);
    size_t n_pub  = proc_filter_and_sort(&p2, "Microsoft", SCOPE_PUBLISHER, FILTER_ALL, COL_NAME, false, idx, p2.count);
    char my_pid[16];
    snprintf(my_pid, sizeof(my_pid), "%lu", (unsigned long)GetCurrentProcessId());
    size_t n_pid  = proc_filter_and_sort(&p2, my_pid, SCOPE_PID, FILTER_ALL, COL_PID, false, idx, p2.count);
    printf("Search tests: name='svchost' -> %zu, pub='Microsoft' -> %zu, pid='%s' -> %zu\n",
           n_name, n_pub, my_pid, n_pid);

    /* Performance summary */
    char mtot[24], muse[24];
    fmt_bytes(perf.mem_total, mtot, sizeof(mtot));
    fmt_bytes(perf.mem_in_use, muse, sizeof(muse));
    printf("Performance: CPU=%.1f%% (%u cores), Mem=%s/%s (%.1f%%), Volumes=%zu, NICs=%zu\n",
           perf.cpu_total_pct, perf.cpu_cores, muse, mtot, perf.mem_pct, perf.volume_count, perf.nic_count);

    /* Startup Apps summary */
    printf("Startup Apps enumerated: %zu\n", sl.count);
    for (size_t i = 0; i < sl.count && i < 5; i++) {
        printf("  %-24s [%s] %-12s Pub=%s\n",
               sl.items[i].name,
               sl.items[i].enabled ? "Enabled" : "Disabled",
               sl.items[i].source_label,
               sl.items[i].publisher[0] ? sl.items[i].publisher : "-");
    }

    printf("Columns defined: %d\n", COL_COUNT);

    free(idx);
    startup_list_free(&sl);
    perf_shutdown();
    proc_list_free(&p1);
    proc_list_free(&p2);
    printf("SELF-TEST PASSED\n");
    return 0;
}

int main(int argc, char **argv) {
    enable_debug_privilege();

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            return run_self_test();
        }
    }

    if (!tui_init()) {
        fprintf(stderr, "Failed to initialize terminal TUI.\n");
        return 1;
    }

    ProcList proc_cur, proc_prev;
    proc_list_init(&proc_cur);
    proc_list_init(&proc_prev);

    PerfState perf;
    perf_init(&perf);

    StartupList startups;
    startup_list_init(&startups);

    UiState ui;
    ui_init(&ui);

    /* Initial data load */
    proc_list_refresh(&proc_cur, NULL);
    perf_update(&perf);
    startup_list_refresh(&startups);
    ui_sync_views(&ui, &proc_cur, &startups);
    ui_render(&ui, &proc_cur, &perf, &startups);

    uint64_t last_refresh = GetTickCount64();

    while (ui.running) {
        TuiEvent ev;
        bool dirty = false;

        if (tui_poll_event(&ev, 35)) {
            if (ev.type == TUI_KEY_F5) {
                ProcList tmp = proc_prev;
                proc_prev = proc_cur;
                proc_cur = tmp;
                proc_list_refresh(&proc_cur, &proc_prev);
                perf_update(&perf);
                startup_list_refresh(&startups);
                last_refresh = GetTickCount64();
                ui_sync_views(&ui, &proc_cur, &startups);
                dirty = true;
            } else if (ui_handle_event(&ui, &ev, &proc_cur, &perf, &startups)) {
                ui_sync_views(&ui, &proc_cur, &startups);
                dirty = true;
            }
        }

        uint64_t now = GetTickCount64();
        if (!ui.paused && (now - last_refresh >= 1000ULL)) {
            ProcList tmp = proc_prev;
            proc_prev = proc_cur;
            proc_cur = tmp;
            proc_list_refresh(&proc_cur, &proc_prev);
            perf_update(&perf);
            ui_sync_views(&ui, &proc_cur, &startups);
            last_refresh = now;
            dirty = true;
        }

        if (dirty) {
            ui_render(&ui, &proc_cur, &perf, &startups);
        }
    }

    ui_free(&ui);
    startup_list_free(&startups);
    perf_shutdown();
    proc_list_free(&proc_cur);
    proc_list_free(&proc_prev);
    tui_shutdown();
    return 0;
}

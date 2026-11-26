#include "ui.h"
#include <stdarg.h>

void ui_init(UiState *ui) {
    memset(ui, 0, sizeof(*ui));
    ui->tab = TAB_PROCESSES;
    ui->perf_sub = PERF_SUB_OVERVIEW;
    ui->modal = MODAL_NONE;
    ui->running = true;
    ui->search_scope = SCOPE_ALL;
    ui->filter_preset = FILTER_ALL;
    ui->sort_col = COL_CPU_PCT;
    ui->sort_desc = true;

    for (int i = 0; i < COL_COUNT; i++) {
        ui->col_visible[i] = g_proc_cols[i].default_visible;
    }

    ui->proc_view_cap = 1024;
    ui->proc_indices = (size_t *)malloc(ui->proc_view_cap * sizeof(size_t));

    ui->startup_view_cap = 256;
    ui->startup_indices = (size_t *)malloc(ui->startup_view_cap * sizeof(size_t));
}

void ui_free(UiState *ui) {
    free(ui->proc_indices);
    free(ui->startup_indices);
    memset(ui, 0, sizeof(*ui));
}

void ui_set_toast(UiState *ui, int color, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ui->toast, sizeof(ui->toast), fmt, ap);
    va_end(ap);
    ui->toast_color = color;
    ui->toast_expire_tick = GetTickCount64() + 4000ULL;
}

void ui_sync_views(UiState *ui, const ProcList *procs, const StartupList *startups) {
    if (procs->count > ui->proc_view_cap) {
        size_t nc = procs->count + 256;
        size_t *ni = (size_t *)realloc(ui->proc_indices, nc * sizeof(size_t));
        if (ni) {
            ui->proc_indices = ni;
            ui->proc_view_cap = nc;
        }
    }
    ui->proc_view_count = proc_filter_and_sort(
        procs, ui->proc_query, ui->search_scope, ui->filter_preset,
        ui->sort_col, ui->sort_desc, ui->proc_indices, ui->proc_view_cap);

    /* Preserve selection by (pid, create_time) if possible */
    if (ui->sel_pid != 0 && ui->proc_view_count > 0) {
        bool found = false;
        for (size_t i = 0; i < ui->proc_view_count; i++) {
            const ProcEntry *p = &procs->items[ui->proc_indices[i]];
            if (p->pid == ui->sel_pid && p->create_time == ui->sel_ctime) {
                ui->proc_sel = (int)i;
                found = true;
                break;
            }
        }
        if (!found && ui->proc_sel >= (int)ui->proc_view_count) {
            ui->proc_sel = (int)ui->proc_view_count - 1;
        }
    }
    if (ui->proc_view_count == 0) {
        ui->proc_sel = 0;
        ui->proc_scroll = 0;
    } else {
        ui->proc_sel = clamp_int(ui->proc_sel, 0, (int)ui->proc_view_count - 1);
        const ProcEntry *sp = &procs->items[ui->proc_indices[ui->proc_sel]];
        ui->sel_pid = sp->pid;
        ui->sel_ctime = sp->create_time;
    }

    if (startups->count > ui->startup_view_cap) {
        size_t nc = startups->count + 64;
        size_t *ni = (size_t *)realloc(ui->startup_indices, nc * sizeof(size_t));
        if (ni) {
            ui->startup_indices = ni;
            ui->startup_view_cap = nc;
        }
    }
    ui->startup_view_count = startup_filter_and_sort(
        startups, ui->startup_query, ui->startup_sort_col, ui->startup_sort_desc,
        ui->startup_indices, ui->startup_view_cap);
    if (ui->startup_view_count == 0) {
        ui->startup_sel = 0;
        ui->startup_scroll = 0;
    } else {
        ui->startup_sel = clamp_int(ui->startup_sel, 0, (int)ui->startup_view_count - 1);
    }
}

static int get_visible_cols(const UiState *ui, ProcColId *out_cols) {
    int n = 0;
    for (int i = 0; i < COL_COUNT; i++) {
        if (ui->col_visible[i]) out_cols[n++] = (ProcColId)i;
    }
    if (n == 0) out_cols[n++] = COL_NAME;
    return n;
}

static void render_header(const UiState *ui, const ProcList *procs, const PerfState *perf, int w) {
    tui_move(1, 1);
    tui_set_bg(TUI_COLOR_BLUE);
    tui_set_fg(TUI_COLOR_BRIGHT_WHITE);
    tui_fill_line(1, 1, w, ' ');

    tui_move(1, 2);
    tui_set_attr(true, false, false);
    tui_puts("TASKVIEW");
    tui_reset_style();
    tui_set_bg(TUI_COLOR_BLUE);
    tui_set_fg(TUI_COLOR_WHITE);
    tui_puts("  ");

    const char *tabs[3] = { "[1] Processes", "[2] Performance", "[3] Startup Apps" };
    for (int i = 0; i < 3; i++) {
        if ((int)ui->tab == i) {
            tui_set_bg(TUI_COLOR_CYAN);
            tui_set_fg(TUI_COLOR_BLACK);
            tui_set_attr(true, false, false);
            tui_printf(" %s ", tabs[i]);
            tui_reset_style();
            tui_set_bg(TUI_COLOR_BLUE);
            tui_set_fg(TUI_COLOR_WHITE);
        } else {
            tui_printf(" %s ", tabs[i]);
        }
        tui_puts(" ");
    }

    char right[128];
    snprintf(right, sizeof(right), "%sCPU: %.1f%% | MEM: %.1f%% | Procs: %zu ",
             ui->paused ? "[PAUSED] " : "",
             perf->cpu_total_pct, perf->mem_pct, procs->count);
    int rlen = (int)strlen(right);
    if (w - rlen > 52) {
        tui_move(1, w - rlen + 1);
        tui_set_fg(ui->paused ? TUI_COLOR_BRIGHT_YELLOW : TUI_COLOR_BRIGHT_WHITE);
        tui_puts(right);
    }
    tui_reset_style();
}

static void render_footer(const UiState *ui, int w, int h) {
    tui_move(h, 1);
    tui_set_bg(TUI_COLOR_BRIGHT_BLACK);
    tui_set_fg(TUI_COLOR_BRIGHT_WHITE);
    tui_fill_line(h, 1, w, ' ');

    tui_move(h, 2);
    if (ui->toast[0] != '\0' && GetTickCount64() < ui->toast_expire_tick) {
        tui_set_fg(ui->toast_color);
        tui_set_attr(true, false, false);
        tui_puts_trunc(ui->toast, w - 4);
    } else if (ui->editing_search) {
        tui_puts("Type to search | Backspace: Delete | Esc/Enter: Done | Prefixes: name: pid: pub: user:");
    } else if (ui->tab == TAB_PROCESSES) {
        tui_puts_trunc("/:Search  F4:Scope  f:Filter  s:Sort  r:Rev  c:Cols  </> :ColScroll  Enter:Inspect  Del/k:EndTask  p:Pause  ?:Help  q:Quit", w - 3);
    } else if (ui->tab == TAB_PERFORMANCE) {
        tui_puts_trunc("Left/Right:SubView (Overview/CPU/Mem/Disk/Net)  1-3:Tabs  p:Pause  F5:Refresh  ?:Help  q:Quit", w - 3);
    } else {
        tui_puts_trunc("/:Search  s:Sort  r:Rev  Space/Enter:Enable/Disable  F5:Refresh  1-3:Tabs  ?:Help  q:Quit", w - 3);
    }
    tui_reset_style();
}

static void render_processes(const UiState *ui, const ProcList *procs, int w, int h) {
    /* Row 2: Search & Filter bar */
    tui_move(2, 1);
    tui_set_bg(TUI_COLOR_BLACK);
    tui_fill_line(2, 1, w, ' ');
    tui_move(2, 2);
    tui_set_fg(ui->editing_search ? TUI_COLOR_BRIGHT_YELLOW : TUI_COLOR_CYAN);
    tui_printf("Search[/]: ");
    tui_set_fg(TUI_COLOR_BRIGHT_WHITE);
    tui_printf("%-18s", ui->proc_query);
    if (ui->editing_search) tui_puts("_");

    tui_set_fg(TUI_COLOR_BRIGHT_BLACK);
    tui_puts(" | ");
    tui_set_fg(TUI_COLOR_CYAN);
    tui_puts("Scope[F4]:");
    tui_set_fg(TUI_COLOR_WHITE);
    tui_printf("%-17s", proc_search_scope_str(ui->search_scope));

    tui_set_fg(TUI_COLOR_BRIGHT_BLACK);
    tui_puts(" | ");
    tui_set_fg(TUI_COLOR_CYAN);
    tui_puts("Filter[f]:");
    tui_set_fg(TUI_COLOR_WHITE);
    tui_printf("%-12s", proc_filter_preset_str(ui->filter_preset));

    tui_set_fg(TUI_COLOR_BRIGHT_BLACK);
    tui_puts(" | ");
    tui_set_fg(TUI_COLOR_CYAN);
    tui_puts("Sort[s/r]:");
    tui_set_fg(TUI_COLOR_BRIGHT_GREEN);
    tui_printf("%s %s (%zu/%zu)",
               g_proc_cols[ui->sort_col].short_hdr,
               ui->sort_desc ? "▼" : "▲",
               ui->proc_view_count, procs->count);
    tui_reset_style();

    /* Visible columns */
    ProcColId vcols[COL_COUNT];
    int vcount = get_visible_cols(ui, vcols);
    int cstart = clamp_int(ui->col_scroll, 0, max_int(0, vcount - 1));

    /* Row 3: Table header */
    tui_move(3, 1);
    tui_set_bg(TUI_COLOR_WHITE);
    tui_set_fg(TUI_COLOR_BLACK);
    tui_set_attr(true, false, false);
    tui_fill_line(3, 1, w, ' ');

    int x = 2;
    for (int ci = cstart; ci < vcount && x < w - 1; ci++) {
        ProcColId cid = vcols[ci];
        const ProcColDef *cd = &g_proc_cols[cid];
        int cw = min_int(cd->width, w - x);
        if (cw <= 1) break;

        char hdr[48];
        if (cid == ui->sort_col) {
            snprintf(hdr, sizeof(hdr), "%s%s", cd->short_hdr, ui->sort_desc ? "▼" : "▲");
            tui_set_fg(TUI_COLOR_BLUE);
        } else {
            str_copy(hdr, sizeof(hdr), cd->short_hdr);
            tui_set_fg(TUI_COLOR_BLACK);
        }
        tui_move(3, x);
        tui_puts_padded(hdr, cw, cd->right_align);
        x += cw + 1;
    }
    tui_reset_style();

    /* Rows 4 .. h-1 */
    int body_rows = h - 4;
    if (body_rows < 1) return;
    int scroll = ui->proc_scroll;
    if (ui->proc_sel < scroll) scroll = ui->proc_sel;
    if (ui->proc_sel >= scroll + body_rows) scroll = ui->proc_sel - body_rows + 1;
    if (scroll < 0) scroll = 0;

    for (int r = 0; r < body_rows; r++) {
        int row = 4 + r;
        size_t idx = (size_t)(scroll + r);
        tui_move(row, 1);
        if (idx >= ui->proc_view_count) {
            tui_fill_line(row, 1, w, ' ');
            continue;
        }

        const ProcEntry *p = &procs->items[ui->proc_indices[idx]];
        bool selected = ((int)idx == ui->proc_sel);
        if (selected) {
            tui_set_bg(TUI_COLOR_CYAN);
            tui_set_fg(TUI_COLOR_BLACK);
        }
        tui_fill_line(row, 1, w, ' ');

        x = 2;
        for (int ci = cstart; ci < vcount && x < w - 1; ci++) {
            ProcColId cid = vcols[ci];
            const ProcColDef *cd = &g_proc_cols[cid];
            int cw = min_int(cd->width, w - x);
            if (cw <= 1) break;

            char cell[512];
            proc_format_cell(p, cid, cell, sizeof(cell));

            if (!selected) {
                int fg = TUI_COLOR_WHITE;
                if (cid == COL_CPU_PCT) {
                    if (p->cpu_pct >= 50.0) fg = TUI_COLOR_BRIGHT_RED;
                    else if (p->cpu_pct >= 10.0) fg = TUI_COLOR_BRIGHT_YELLOW;
                    else if (p->cpu_pct >= 0.5) fg = TUI_COLOR_BRIGHT_GREEN;
                } else if (cid == COL_STATUS) {
                    if (p->status == PROC_STATUS_SUSPENDED) fg = TUI_COLOR_YELLOW;
                    else if (p->status == PROC_STATUS_EFFICIENCY) fg = TUI_COLOR_BRIGHT_GREEN;
                    else if (p->status == PROC_STATUS_NOT_RESPONDING) fg = TUI_COLOR_BRIGHT_RED;
                } else if (cid == COL_NAME && p->type == PROC_TYPE_APP) {
                    fg = TUI_COLOR_BRIGHT_CYAN;
                }
                tui_set_fg(fg);
            }

            tui_move(row, x);
            tui_puts_padded(cell, cw, cd->right_align);
            x += cw + 1;
        }
        tui_reset_style();
    }
}

static void render_performance(const UiState *ui, const PerfState *perf, int w, int h) {
    /* Row 2: Sub-tabs */
    tui_move(2, 1);
    tui_set_bg(TUI_COLOR_BLACK);
    tui_fill_line(2, 1, w, ' ');
    tui_move(2, 2);
    const char *subs[PERF_SUB_COUNT] = { "Overview", "CPU", "Memory", "Disk", "Network" };
    for (int i = 0; i < PERF_SUB_COUNT; i++) {
        if ((int)ui->perf_sub == i) {
            tui_set_bg(TUI_COLOR_WHITE);
            tui_set_fg(TUI_COLOR_BLACK);
            tui_set_attr(true, false, false);
            tui_printf(" %s ", subs[i]);
            tui_reset_style();
            tui_set_bg(TUI_COLOR_BLACK);
        } else {
            tui_set_fg(TUI_COLOR_CYAN);
            tui_printf(" %s ", subs[i]);
        }
        tui_puts(" ");
    }
    tui_reset_style();

    int body_top = 3;
    int body_h = h - 3;
    if (body_h < 10) return;

    if (ui->perf_sub == PERF_SUB_OVERVIEW) {
        int half_w = w / 2;
        int half_h = body_h / 2;
        int ch_h = max_int(3, half_h - 6);

        /* Box 1: CPU */
        tui_draw_box(body_top, 1, half_h, half_w, "CPU", TUI_COLOR_CYAN);
        tui_move(body_top + 1, 3);
        tui_set_attr(true, false, false);
        tui_printf("Utilization: %.1f%%  (%u cores @ %u MHz)", perf->cpu_total_pct, perf->cpu_cores, perf->cpu_mhz);
        tui_reset_style();
        tui_draw_chart(body_top + 2, 3, ch_h, half_w - 4, perf->hist_cpu, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_CYAN);
        char up[32];
        fmt_duration_ms(perf->uptime_ms, up, sizeof(up));
        tui_move(body_top + half_h - 3, 3);
        tui_puts_trunc(perf->cpu_name, half_w - 4);
        tui_move(body_top + half_h - 2, 3);
        tui_printf("Procs: %u  Threads: %u  Handles: %u  Up: %s",
                   perf->total_processes, perf->total_threads, perf->total_handles, up);

        /* Box 2: Memory */
        char m_use[24], m_tot[24], m_avail[24], m_com[24];
        fmt_bytes(perf->mem_in_use, m_use, sizeof(m_use));
        fmt_bytes(perf->mem_total, m_tot, sizeof(m_tot));
        fmt_bytes(perf->mem_avail, m_avail, sizeof(m_avail));
        fmt_bytes(perf->mem_committed, m_com, sizeof(m_com));

        tui_draw_box(body_top, half_w + 1, half_h, w - half_w, "Memory", TUI_COLOR_MAGENTA);
        tui_move(body_top + 1, half_w + 3);
        tui_set_attr(true, false, false);
        tui_printf("In Use: %s / %s (%.1f%%)", m_use, m_tot, perf->mem_pct);
        tui_reset_style();
        tui_draw_chart(body_top + 2, half_w + 3, ch_h, w - half_w - 4, perf->hist_mem, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_MAGENTA);
        tui_move(body_top + half_h - 2, half_w + 3);
        tui_printf("Available: %s   Committed: %s", m_avail, m_com);

        /* Box 3: Disk */
        int row2_top = body_top + half_h;
        int row2_h = body_h - half_h;
        int ch_h2 = max_int(3, row2_h - 6);
        char dr[24], dw[24];
        fmt_rate(perf->disk_read_bps, dr, sizeof(dr));
        fmt_rate(perf->disk_write_bps, dw, sizeof(dw));

        tui_draw_box(row2_top, 1, row2_h, half_w, "Disk (_Total)", TUI_COLOR_GREEN);
        tui_move(row2_top + 1, 3);
        tui_set_attr(true, false, false);
        tui_printf("Active: %.1f%%  R: %s  W: %s", perf->disk_active_pct, dr, dw);
        tui_reset_style();
        tui_draw_chart(row2_top + 2, 3, ch_h2, half_w - 4, perf->hist_disk, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_GREEN);
        if (perf->volume_count > 0) {
            char vt[24], vf[24];
            fmt_bytes(perf->volumes[0].total_bytes, vt, sizeof(vt));
            fmt_bytes(perf->volumes[0].free_bytes, vf, sizeof(vf));
            tui_move(row2_top + row2_h - 2, 3);
            tui_printf("%s (%s) Free: %s / %s (%.0f%% used)",
                       perf->volumes[0].letter, perf->volumes[0].fs, vf, vt, perf->volumes[0].used_pct);
        }

        /* Box 4: Network & GPU */
        char nr[24], nt[24];
        fmt_rate(perf->net_rx_bps, nr, sizeof(nr));
        fmt_rate(perf->net_tx_bps, nt, sizeof(nt));
        double max_net = 1024.0 * 100.0;
        for (int i = 0; i < perf->hist_len; i++) {
            if (perf->hist_net_rx[i] > max_net) max_net = perf->hist_net_rx[i];
            if (perf->hist_net_tx[i] > max_net) max_net = perf->hist_net_tx[i];
        }

        tui_draw_box(row2_top, half_w + 1, row2_h, w - half_w, "Network & GPU", TUI_COLOR_YELLOW);
        tui_move(row2_top + 1, half_w + 3);
        tui_set_attr(true, false, false);
        tui_printf("Recv: %s   Send: %s", nr, nt);
        tui_reset_style();
        tui_draw_chart(row2_top + 2, half_w + 3, ch_h2, w - half_w - 4, perf->hist_net_rx, perf->hist_len, max_net, TUI_COLOR_BRIGHT_YELLOW);
        tui_move(row2_top + row2_h - 3, half_w + 3);
        if (perf->nic_count > 0) {
            tui_printf("NIC: ");
            tui_puts_trunc(perf->nics[0].name, w - half_w - 10);
        } else {
            tui_puts("NIC: None active");
        }
        tui_move(row2_top + row2_h - 2, half_w + 3);
        if (perf->gpu_name[0]) {
            char gv[24];
            fmt_bytes(perf->gpu_vram_bytes, gv, sizeof(gv));
            tui_printf("GPU: ");
            tui_puts_trunc(perf->gpu_name, max_int(10, w - half_w - 24));
            if (perf->gpu_vram_bytes > 0) tui_printf(" (%s)", gv);
        }
    } else if (ui->perf_sub == PERF_SUB_CPU) {
        tui_draw_box(body_top, 1, body_h, w, "CPU Performance", TUI_COLOR_CYAN);
        tui_move(body_top + 1, 3);
        tui_set_attr(true, false, false);
        tui_printf("%s  |  Total: %.1f%%  |  %u Logical Cores @ %u MHz",
                   perf->cpu_name, perf->cpu_total_pct, perf->cpu_cores, perf->cpu_mhz);
        tui_reset_style();

        int ch_h = clamp_int(body_h / 3, 4, 10);
        tui_draw_chart(body_top + 2, 3, ch_h, w - 6, perf->hist_cpu, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_CYAN);

        int grid_top = body_top + 3 + ch_h;
        int cols = (w >= 110) ? 4 : ((w >= 75) ? 2 : 1);
        int cell_w = (w - 6) / cols;
        int max_rows = body_top + body_h - 2 - grid_top;
        for (uint32_t c = 0; c < perf->cpu_cores; c++) {
            int col_i = (int)(c % (uint32_t)cols);
            int row_i = (int)(c / (uint32_t)cols);
            if (row_i >= max_rows) break;
            int rx = 3 + col_i * cell_w;
            int ry = grid_top + row_i;
            tui_move(ry, rx);
            tui_printf("C%02u %5.1f%% ", c, perf->cpu_core_pct[c]);
            int bar_w = cell_w - 13;
            if (bar_w >= 4) {
                int fg = perf->cpu_core_pct[c] > 75.0 ? TUI_COLOR_BRIGHT_RED :
                         (perf->cpu_core_pct[c] > 35.0 ? TUI_COLOR_BRIGHT_YELLOW : TUI_COLOR_BRIGHT_CYAN);
                tui_draw_hbar(ry, rx + 11, bar_w, perf->cpu_core_pct[c], fg, TUI_COLOR_BRIGHT_BLACK);
            }
        }
    } else if (ui->perf_sub == PERF_SUB_MEMORY) {
        tui_draw_box(body_top, 1, body_h, w, "Memory Performance", TUI_COLOR_MAGENTA);
        int ch_h = clamp_int(body_h / 2 - 2, 5, 12);
        tui_draw_chart(body_top + 2, 3, ch_h, w - 6, perf->hist_mem, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_MAGENTA);

        int info_y = body_top + 3 + ch_h;
        tui_draw_hbar(info_y, 3, w - 6, perf->mem_pct, TUI_COLOR_BRIGHT_MAGENTA, TUI_COLOR_BRIGHT_BLACK);

        char s_tot[24], s_use[24], s_av[24], s_com[24], s_lim[24], s_cac[24], s_pg[24], s_npg[24];
        fmt_bytes(perf->mem_total, s_tot, sizeof(s_tot));
        fmt_bytes(perf->mem_in_use, s_use, sizeof(s_use));
        fmt_bytes(perf->mem_avail, s_av, sizeof(s_av));
        fmt_bytes(perf->mem_committed, s_com, sizeof(s_com));
        fmt_bytes(perf->mem_commit_limit, s_lim, sizeof(s_lim));
        fmt_bytes(perf->mem_cached, s_cac, sizeof(s_cac));
        fmt_bytes(perf->mem_paged_pool, s_pg, sizeof(s_pg));
        fmt_bytes(perf->mem_nonpaged_pool, s_npg, sizeof(s_npg));

        tui_move(info_y + 2, 3);
        tui_printf("Total Physical: %-12s   In Use: %-12s (%.1f%%)   Available: %-12s", s_tot, s_use, perf->mem_pct, s_av);
        tui_move(info_y + 3, 3);
        tui_printf("Committed:      %-12s / %-12s           Cached:    %-12s", s_com, s_lim, s_cac);
        tui_move(info_y + 4, 3);
        tui_printf("Paged Pool:     %-12s   Non-paged Pool: %-12s", s_pg, s_npg);
    } else if (ui->perf_sub == PERF_SUB_DISK) {
        tui_draw_box(body_top, 1, body_h, w, "Disk & Volumes", TUI_COLOR_GREEN);
        char dr[24], dw[24];
        fmt_rate(perf->disk_read_bps, dr, sizeof(dr));
        fmt_rate(perf->disk_write_bps, dw, sizeof(dw));
        tui_move(body_top + 1, 3);
        tui_printf("Active Time: %.1f%%   Read: %s   Write: %s", perf->disk_active_pct, dr, dw);

        int ch_h = clamp_int(body_h / 3, 4, 10);
        tui_draw_chart(body_top + 2, 3, ch_h, w - 6, perf->hist_disk, perf->hist_len, 100.0, TUI_COLOR_BRIGHT_GREEN);

        int vy = body_top + 4 + ch_h;
        for (size_t i = 0; i < perf->volume_count && vy < body_top + body_h - 1; i++, vy++) {
            const PerfVolume *v = &perf->volumes[i];
            char vt[24], vf[24];
            fmt_bytes(v->total_bytes, vt, sizeof(vt));
            fmt_bytes(v->free_bytes, vf, sizeof(vf));
            tui_move(vy, 3);
            tui_printf("%-3s %-14s %-6s Free: %-10s / %-10s (%5.1f%%) ",
                       v->letter, v->label[0] ? v->label : "(Local)", v->fs, vf, vt, v->used_pct);
            int bw = w - 62;
            if (bw >= 8) {
                tui_draw_hbar(vy, 60, bw, v->used_pct,
                              v->used_pct > 90.0 ? TUI_COLOR_BRIGHT_RED : TUI_COLOR_BRIGHT_GREEN,
                              TUI_COLOR_BRIGHT_BLACK);
            }
        }
    } else if (ui->perf_sub == PERF_SUB_NETWORK) {
        tui_draw_box(body_top, 1, body_h, w, "Network Adapters", TUI_COLOR_YELLOW);
        char nr[24], nt[24];
        fmt_rate(perf->net_rx_bps, nr, sizeof(nr));
        fmt_rate(perf->net_tx_bps, nt, sizeof(nt));
        tui_move(body_top + 1, 3);
        tui_printf("Total Receive: %s   Total Send: %s   Active Adapters: %zu", nr, nt, perf->nic_count);

        double max_n = 1024.0 * 100.0;
        for (int i = 0; i < perf->hist_len; i++) {
            if (perf->hist_net_rx[i] > max_n) max_n = perf->hist_net_rx[i];
            if (perf->hist_net_tx[i] > max_n) max_n = perf->hist_net_tx[i];
        }
        int ch_h = clamp_int(body_h / 3, 4, 10);
        tui_draw_chart(body_top + 2, 3, ch_h, w - 6, perf->hist_net_rx, perf->hist_len, max_n, TUI_COLOR_BRIGHT_YELLOW);

        int ny = body_top + 4 + ch_h;
        for (size_t i = 0; i < perf->nic_count && ny < body_top + body_h - 1; i++, ny++) {
            const PerfNic *nic = &perf->nics[i];
            char rxr[24], txr[24], rxt[24], txt[24];
            fmt_rate(nic->rx_bytes_sec, rxr, sizeof(rxr));
            fmt_rate(nic->tx_bytes_sec, txr, sizeof(txr));
            fmt_bytes(nic->rx_bytes_total, rxt, sizeof(rxt));
            fmt_bytes(nic->tx_bytes_total, txt, sizeof(txt));
            tui_move(ny, 3);
            tui_printf("%-20s  Rx: %-11s (Tot %-9s)  Tx: %-11s (Tot %-9s)",
                       nic->name, rxr, rxt, txr, txt);
        }
    }
}

static void render_startup(const UiState *ui, const StartupList *sl, int w, int h) {
    tui_move(2, 1);
    tui_set_bg(TUI_COLOR_BLACK);
    tui_fill_line(2, 1, w, ' ');
    tui_move(2, 2);
    tui_set_fg(ui->editing_search ? TUI_COLOR_BRIGHT_YELLOW : TUI_COLOR_CYAN);
    tui_puts("Search[/]: ");
    tui_set_fg(TUI_COLOR_BRIGHT_WHITE);
    tui_printf("%-20s", ui->startup_query);
    if (ui->editing_search) tui_puts("_");

    const char *snames[4] = { "Name", "Publisher", "Status", "Source" };
    tui_set_fg(TUI_COLOR_CYAN);
    tui_printf("  |  Sort[s/r]: %s %s  |  Items: %zu/%zu",
               snames[ui->startup_sort_col], ui->startup_sort_desc ? "▼" : "▲",
               ui->startup_view_count, sl->count);
    tui_reset_style();

    tui_move(3, 1);
    tui_set_bg(TUI_COLOR_WHITE);
    tui_set_fg(TUI_COLOR_BLACK);
    tui_set_attr(true, false, false);
    tui_fill_line(3, 1, w, ' ');
    tui_move(3, 2);
    tui_printf("%-26s %-20s %-10s %-14s %s", "Name", "Publisher", "Status", "Source", "Command");
    tui_reset_style();

    int body_rows = h - 4;
    if (body_rows < 1) return;
    int scroll = ui->startup_scroll;
    if (ui->startup_sel < scroll) scroll = ui->startup_sel;
    if (ui->startup_sel >= scroll + body_rows) scroll = ui->startup_sel - body_rows + 1;
    if (scroll < 0) scroll = 0;

    for (int r = 0; r < body_rows; r++) {
        int row = 4 + r;
        size_t idx = (size_t)(scroll + r);
        tui_move(row, 1);
        if (idx >= ui->startup_view_count) {
            tui_fill_line(row, 1, w, ' ');
            continue;
        }
        const StartupEntry *e = &sl->items[ui->startup_indices[idx]];
        bool sel = ((int)idx == ui->startup_sel);
        if (sel) {
            tui_set_bg(TUI_COLOR_CYAN);
            tui_set_fg(TUI_COLOR_BLACK);
        }
        tui_fill_line(row, 1, w, ' ');
        tui_move(row, 2);
        tui_puts_padded(e->name, 26, false);
        tui_puts(" ");
        tui_puts_padded(e->publisher[0] ? e->publisher : "-", 20, false);
        tui_puts(" ");
        if (!sel) tui_set_fg(e->enabled ? TUI_COLOR_BRIGHT_GREEN : TUI_COLOR_BRIGHT_RED);
        tui_puts_padded(e->enabled ? "Enabled" : "Disabled", 10, false);
        if (!sel) tui_set_fg(TUI_COLOR_WHITE);
        tui_puts(" ");
        tui_puts_padded(e->source_label, 14, false);
        tui_puts(" ");
        int rem = w - 76;
        if (rem > 4) tui_puts_trunc(e->command, rem);
        tui_reset_style();
    }
}

static void render_modal(const UiState *ui, const ProcList *procs, int w, int h) {
    if (ui->modal == MODAL_NONE) return;

    if (ui->modal == MODAL_COLUMNS || ui->modal == MODAL_SORT) {
        int mw = min_int(58, w - 4);
        int mh = min_int(26, h - 4);
        int mx = (w - mw) / 2 + 1;
        int my = (h - mh) / 2 + 1;
        const char *title = (ui->modal == MODAL_COLUMNS)
            ? "Columns (Space:Toggle  a:All  d:Defaults  Esc:Close)"
            : "Sort By (Enter:Select  r:Reverse  Esc:Close)";
        tui_draw_box(my, mx, mh, mw, title, TUI_COLOR_BRIGHT_CYAN);

        int list_h = mh - 2;
        int scroll = ui->modal_scroll;
        if (ui->modal_sel < scroll) scroll = ui->modal_sel;
        if (ui->modal_sel >= scroll + list_h) scroll = ui->modal_sel - list_h + 1;
        if (scroll < 0) scroll = 0;

        for (int r = 0; r < list_h; r++) {
            int ci = scroll + r;
            if (ci >= COL_COUNT) break;
            bool sel = (ci == ui->modal_sel);
            tui_move(my + 1 + r, mx + 2);
            if (sel) {
                tui_set_bg(TUI_COLOR_CYAN);
                tui_set_fg(TUI_COLOR_BLACK);
            }
            if (ui->modal == MODAL_COLUMNS) {
                tui_printf("[%c] %-24s %-12s",
                           ui->col_visible[ci] ? 'X' : ' ',
                           g_proc_cols[ci].name,
                           g_proc_cols[ci].category);
            } else {
                tui_printf(" %c  %-24s %-12s",
                           (ci == (int)ui->sort_col) ? '*' : ' ',
                           g_proc_cols[ci].name,
                           g_proc_cols[ci].category);
            }
            tui_reset_style();
        }
    } else if (ui->modal == MODAL_END_TASK) {
        int mw = min_int(64, w - 4);
        int mh = 11;
        int mx = (w - mw) / 2 + 1;
        int my = (h - mh) / 2 + 1;
        tui_draw_box(my, mx, mh, mw, "End Task Confirmation", TUI_COLOR_BRIGHT_RED);
        tui_move(my + 2, mx + 3);
        tui_set_attr(true, false, false);
        tui_printf("Process: %s (PID %u)", ui->target_name, ui->target_pid);
        tui_reset_style();
        tui_move(my + 3, mx + 3);
        tui_printf("Publisher: %s", ui->target_pub[0] ? ui->target_pub : "-");
        tui_move(my + 4, mx + 3);
        tui_puts_trunc(ui->target_path[0] ? ui->target_path : "", mw - 6);
        tui_move(my + 6, mx + 3);
        tui_set_fg(TUI_COLOR_BRIGHT_YELLOW);
        tui_puts("[Enter / 1] End Task (TerminateProcess)");
        tui_move(my + 7, mx + 3);
        tui_puts("[2] End Process Tree (Children + Process)");
        tui_move(my + 8, mx + 3);
        tui_puts("[3] Graceful Close (WM_CLOSE)    [Esc] Cancel");
        tui_reset_style();
    } else if (ui->modal == MODAL_INSPECT) {
        const ProcEntry *p = NULL;
        for (size_t i = 0; i < procs->count; i++) {
            if (procs->items[i].pid == ui->target_pid) { p = &procs->items[i]; break; }
        }
        int mw = min_int(76, w - 4);
        int mh = min_int(22, h - 4);
        int mx = (w - mw) / 2 + 1;
        int my = (h - mh) / 2 + 1;
        tui_draw_box(my, mx, mh, mw, "Process Inspector (Esc to close)", TUI_COLOR_BRIGHT_GREEN);
        if (p) {
            char m_act[24], m_ws[24], m_com[24], d_rate[24], c_tm[24];
            fmt_bytes(p->mem_active, m_act, sizeof(m_act));
            fmt_bytes(p->mem_ws, m_ws, sizeof(m_ws));
            fmt_bytes(p->mem_commit, m_com, sizeof(m_com));
            fmt_rate(p->disk_bytes_sec, d_rate, sizeof(d_rate));
            fmt_duration_ms(p->cpu_time_ms, c_tm, sizeof(c_tm));

            tui_move(my + 2, mx + 3); tui_printf("Name: %-24s  PID: %-8u  PPID: %u", p->name, p->pid, p->ppid);
            tui_move(my + 3, mx + 3); tui_printf("Status: %-14s  Type: %-10s  Session: %u", proc_status_str(p->status), proc_type_str(p->type), p->session_id);
            tui_move(my + 4, mx + 3); tui_printf("Publisher: %-24s  User: %s", p->publisher[0] ? p->publisher : "-", p->user[0] ? p->user : "-");
            tui_move(my + 5, mx + 3); tui_printf("Description: "); tui_puts_trunc(p->description[0] ? p->description : "-", mw - 18);
            tui_move(my + 7, mx + 3); tui_printf("CPU: %.1f%% (Time %s)   Disk: %s", p->cpu_pct, c_tm, d_rate);
            tui_move(my + 8, mx + 3); tui_printf("Memory Active: %s  WS: %s  Commit: %s", m_act, m_ws, m_com);
            tui_move(my + 9, mx + 3); tui_printf("Handles: %u  Threads: %u  GDI: %u  USER: %u", p->handle_count, p->thread_count, p->gdi_objects, p->user_objects);
            tui_move(my + 10, mx + 3); tui_printf("Arch: %s  Elevated: %s  Efficiency: %s",
                                                 p->arch[0] ? p->arch : "-",
                                                 p->elevated == 1 ? "Yes" : (p->elevated == 0 ? "No" : "-"),
                                                 p->efficiency_mode ? "On" : "Off");
            tui_move(my + 12, mx + 3); tui_puts("Path:");
            tui_move(my + 13, mx + 3); tui_puts_trunc(p->image_path[0] ? p->image_path : "-", mw - 6);
            tui_move(my + 15, mx + 3); tui_puts("Command Line:");
            tui_move(my + 16, mx + 3); tui_puts_trunc(p->cmdline[0] ? p->cmdline : "-", mw - 6);
        }
    } else if (ui->modal == MODAL_HELP) {
        int mw = min_int(68, w - 4);
        int mh = 18;
        int mx = (w - mw) / 2 + 1;
        int my = (h - mh) / 2 + 1;
        tui_draw_box(my, mx, mh, mw, "Taskview Help (Esc to close)", TUI_COLOR_BRIGHT_YELLOW);
        const char *lines[] = {
            "1 / 2 / 3        Switch tab: Processes / Performance / Startup Apps",
            "/                Start search (prefixes: name: pid: pub: user:)",
            "F4               Cycle search scope (All / Name / PID / Publisher)",
            "f                Cycle quick filter (Apps/Bg/Windows/Active/Susp/Elev)",
            "s / r            Open Sort picker / Reverse sort direction",
            "c                Open Column Picker (show/hide all 37 columns)",
            "Left / Right     Scroll columns horizontally (or Performance subviews)",
            "Enter / i        Inspect selected process details",
            "Del / k          End Task modal (Terminate / Tree / Graceful close)",
            "Space / Enter    Toggle Startup App Enabled/Disabled (Startup tab)",
            "p / F5 / q       Pause updates / Force refresh / Quit"
        };
        for (int i = 0; i < 11 && my + 2 + i < my + mh - 1; i++) {
            tui_move(my + 2 + i, mx + 3);
            tui_puts_trunc(lines[i], mw - 6);
        }
    }
}

void ui_render(const UiState *ui, const ProcList *procs, const PerfState *perf, const StartupList *startups) {
    int w = 120, h = 30;
    tui_get_size(&w, &h);

    tui_begin_frame();
    render_header(ui, procs, perf, w);
    if (ui->tab == TAB_PROCESSES) {
        render_processes(ui, procs, w, h);
    } else if (ui->tab == TAB_PERFORMANCE) {
        render_performance(ui, perf, w, h);
    } else {
        render_startup(ui, startups, w, h);
    }
    render_modal(ui, procs, w, h);
    render_footer(ui, w, h);
    tui_end_frame();
}

static bool handle_search_input(UiState *ui, const TuiEvent *ev) {
    char *q = (ui->tab == TAB_STARTUP) ? ui->startup_query : ui->proc_query;
    size_t cap = sizeof(ui->proc_query);
    if (ev->type == TUI_KEY_ESC || ev->type == TUI_KEY_ENTER) {
        ui->editing_search = false;
        return true;
    }
    if (ev->type == TUI_KEY_BACKSPACE) {
        size_t len = strlen(q);
        if (len > 0) q[len - 1] = '\0';
        return true;
    }
    if (ev->type == TUI_KEY_CHAR && ev->ch >= 32 && ev->ch < 127) {
        size_t len = strlen(q);
        if (len + 1 < cap) {
            q[len] = (char)ev->ch;
            q[len + 1] = '\0';
        }
        return true;
    }
    return false;
}

bool ui_handle_event(UiState *ui, const TuiEvent *ev, ProcList *procs, PerfState *perf, StartupList *startups) {
    (void)perf;
    if (!ev || ev->type == TUI_KEY_NONE) return false;
    if (ev->type == TUI_KEY_RESIZE) return true;

    /* Modal handling */
    if (ui->modal != MODAL_NONE) {
        if (ev->type == TUI_KEY_ESC || (ev->type == TUI_KEY_CHAR && (ev->ch == 'q' || ev->ch == '?'))) {
            ui->modal = MODAL_NONE;
            return true;
        }
        if (ui->modal == MODAL_COLUMNS || ui->modal == MODAL_SORT) {
            if (ev->type == TUI_KEY_UP) {
                if (ui->modal_sel > 0) ui->modal_sel--;
            } else if (ev->type == TUI_KEY_DOWN) {
                if (ui->modal_sel < COL_COUNT - 1) ui->modal_sel++;
            } else if (ev->type == TUI_KEY_PGUP) {
                ui->modal_sel = max_int(0, ui->modal_sel - 10);
            } else if (ev->type == TUI_KEY_PGDN) {
                ui->modal_sel = min_int(COL_COUNT - 1, ui->modal_sel + 10);
            } else if (ui->modal == MODAL_COLUMNS) {
                if (ev->type == TUI_KEY_CHAR && (ev->ch == ' ' || ev->ch == 'c')) {
                    if (ev->ch == 'c') { ui->modal = MODAL_NONE; return true; }
                    ui->col_visible[ui->modal_sel] = !ui->col_visible[ui->modal_sel];
                } else if (ev->type == TUI_KEY_ENTER) {
                    ui->col_visible[ui->modal_sel] = !ui->col_visible[ui->modal_sel];
                } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'a') {
                    for (int i = 0; i < COL_COUNT; i++) ui->col_visible[i] = true;
                } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'd') {
                    for (int i = 0; i < COL_COUNT; i++) ui->col_visible[i] = g_proc_cols[i].default_visible;
                }
            } else if (ui->modal == MODAL_SORT) {
                if (ev->type == TUI_KEY_ENTER) {
                    ui->sort_col = (ProcColId)ui->modal_sel;
                    ui->modal = MODAL_NONE;
                } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'r') {
                    ui->sort_desc = !ui->sort_desc;
                }
            }
            return true;
        }
        if (ui->modal == MODAL_END_TASK) {
            if (ev->type == TUI_KEY_ENTER || (ev->type == TUI_KEY_CHAR && ev->ch == '1')) {
                DWORD err = 0;
                if (proc_terminate(ui->target_pid, &err)) {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_GREEN, "Terminated %s (PID %u)", ui->target_name, ui->target_pid);
                } else {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_RED, "Failed to terminate PID %u (err %lu - try Admin)", ui->target_pid, (unsigned long)err);
                }
                ui->modal = MODAL_NONE;
            } else if (ev->type == TUI_KEY_CHAR && ev->ch == '2') {
                int killed = 0;
                DWORD err = 0;
                if (proc_terminate_tree(procs, ui->target_pid, &killed, &err)) {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_GREEN, "Terminated tree for %s (%d process(es))", ui->target_name, killed);
                } else {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_RED, "Tree terminate partial/failed (%d killed, err %lu)", killed, (unsigned long)err);
                }
                ui->modal = MODAL_NONE;
            } else if (ev->type == TUI_KEY_CHAR && ev->ch == '3') {
                int wins = 0;
                if (proc_close_graceful(ui->target_pid, &wins)) {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_GREEN, "Sent WM_CLOSE to %d window(s) of %s", wins, ui->target_name);
                } else {
                    ui_set_toast(ui, TUI_COLOR_BRIGHT_YELLOW, "No visible windows found for %s", ui->target_name);
                }
                ui->modal = MODAL_NONE;
            } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'n') {
                ui->modal = MODAL_NONE;
            }
            return true;
        }
        return true;
    }

    /* Search editing */
    if (ui->editing_search) {
        return handle_search_input(ui, ev);
    }

    /* Global keys */
    if (ev->type == TUI_KEY_CHAR) {
        switch (ev->ch) {
            case 'q': case 'Q': ui->running = false; return true;
            case '1': ui->tab = TAB_PROCESSES; return true;
            case '2': ui->tab = TAB_PERFORMANCE; return true;
            case '3': ui->tab = TAB_STARTUP; return true;
            case 'p': case 'P':
                ui->paused = !ui->paused;
                ui_set_toast(ui, TUI_COLOR_BRIGHT_YELLOW, ui->paused ? "Updates paused" : "Updates resumed");
                return true;
            case '?': ui->modal = MODAL_HELP; return true;
            case '/':
                if (ui->tab == TAB_PROCESSES || ui->tab == TAB_STARTUP) {
                    ui->editing_search = true;
                    return true;
                }
                break;
        }
    }
    if (ev->type == TUI_KEY_F1) { ui->modal = MODAL_HELP; return true; }
    if (ev->type == TUI_KEY_TAB) {
        ui->tab = (MainTab)((ui->tab + 1) % 3);
        return true;
    }
    if (ev->type == TUI_KEY_SHIFT_TAB) {
        ui->tab = (MainTab)((ui->tab + 2) % 3);
        return true;
    }

    int w = 120, h = 30;
    tui_get_size(&w, &h);
    int page = max_int(1, h - 5);

    if (ui->tab == TAB_PROCESSES) {
        if (ev->type == TUI_KEY_UP && ui->proc_sel > 0) {
            ui->proc_sel--;
        } else if (ev->type == TUI_KEY_DOWN && ui->proc_sel + 1 < (int)ui->proc_view_count) {
            ui->proc_sel++;
        } else if (ev->type == TUI_KEY_PGUP) {
            ui->proc_sel = max_int(0, ui->proc_sel - page);
        } else if (ev->type == TUI_KEY_PGDN) {
            ui->proc_sel = min_int(max_int(0, (int)ui->proc_view_count - 1), ui->proc_sel + page);
        } else if (ev->type == TUI_KEY_HOME) {
            ui->proc_sel = 0;
        } else if (ev->type == TUI_KEY_END && ui->proc_view_count > 0) {
            ui->proc_sel = (int)ui->proc_view_count - 1;
        } else if (ev->type == TUI_KEY_LEFT) {
            if (ui->col_scroll > 0) ui->col_scroll--;
        } else if (ev->type == TUI_KEY_RIGHT) {
            ProcColId tmp[COL_COUNT];
            int vc = get_visible_cols(ui, tmp);
            if (ui->col_scroll + 1 < vc) ui->col_scroll++;
        } else if (ev->type == TUI_KEY_F4) {
            ui->search_scope = (SearchScope)((ui->search_scope + 1) % 4);
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'f') {
            ui->filter_preset = (FilterPreset)((ui->filter_preset + 1) % FILTER_COUNT);
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'r') {
            ui->sort_desc = !ui->sort_desc;
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'c') {
            ui->modal = MODAL_COLUMNS;
            ui->modal_sel = 0;
            ui->modal_scroll = 0;
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 's') {
            ui->modal = MODAL_SORT;
            ui->modal_sel = (int)ui->sort_col;
            ui->modal_scroll = 0;
        } else if ((ev->type == TUI_KEY_ENTER || (ev->type == TUI_KEY_CHAR && ev->ch == 'i')) &&
                   ui->proc_view_count > 0) {
            const ProcEntry *p = &procs->items[ui->proc_indices[ui->proc_sel]];
            ui->target_pid = p->pid;
            ui->modal = MODAL_INSPECT;
        } else if ((ev->type == TUI_KEY_DELETE || (ev->type == TUI_KEY_CHAR && ev->ch == 'k')) &&
                   ui->proc_view_count > 0) {
            const ProcEntry *p = &procs->items[ui->proc_indices[ui->proc_sel]];
            ui->target_pid = p->pid;
            str_copy(ui->target_name, sizeof(ui->target_name), p->name);
            str_copy(ui->target_pub, sizeof(ui->target_pub), p->publisher);
            str_copy(ui->target_path, sizeof(ui->target_path), p->image_path);
            ui->modal = MODAL_END_TASK;
        } else if (ev->type == TUI_KEY_ESC && ui->proc_query[0] != '\0') {
            ui->proc_query[0] = '\0';
        }
        if (ui->proc_view_count > 0) {
            const ProcEntry *sp = &procs->items[ui->proc_indices[clamp_int(ui->proc_sel, 0, (int)ui->proc_view_count - 1)]];
            ui->sel_pid = sp->pid;
            ui->sel_ctime = sp->create_time;
        }
        return true;
    } else if (ui->tab == TAB_PERFORMANCE) {
        if (ev->type == TUI_KEY_LEFT) {
            ui->perf_sub = (PerfSubView)((ui->perf_sub + PERF_SUB_COUNT - 1) % PERF_SUB_COUNT);
            return true;
        } else if (ev->type == TUI_KEY_RIGHT) {
            ui->perf_sub = (PerfSubView)((ui->perf_sub + 1) % PERF_SUB_COUNT);
            return true;
        }
    } else if (ui->tab == TAB_STARTUP) {
        if (ev->type == TUI_KEY_UP && ui->startup_sel > 0) {
            ui->startup_sel--;
        } else if (ev->type == TUI_KEY_DOWN && ui->startup_sel + 1 < (int)ui->startup_view_count) {
            ui->startup_sel++;
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 's') {
            ui->startup_sort_col = (StartupSortCol)((ui->startup_sort_col + 1) % 4);
        } else if (ev->type == TUI_KEY_CHAR && ev->ch == 'r') {
            ui->startup_sort_desc = !ui->startup_sort_desc;
        } else if ((ev->type == TUI_KEY_ENTER || (ev->type == TUI_KEY_CHAR && ev->ch == ' ')) &&
                   ui->startup_view_count > 0) {
            StartupEntry *se = &startups->items[ui->startup_indices[ui->startup_sel]];
            DWORD err = 0;
            if (startup_toggle_enabled(se, &err)) {
                ui_set_toast(ui, TUI_COLOR_BRIGHT_GREEN, "%s is now %s",
                             se->name, se->enabled ? "Enabled" : "Disabled");
            } else {
                ui_set_toast(ui, TUI_COLOR_BRIGHT_RED, "Failed to toggle %s (err %lu - HKLM needs Admin)",
                             se->name, (unsigned long)err);
            }
        } else if (ev->type == TUI_KEY_ESC && ui->startup_query[0] != '\0') {
            ui->startup_query[0] = '\0';
        }
        return true;
    }
    return false;
}

#include "tui.h"
#include <stdarg.h>

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#ifndef DISABLE_NEWLINE_AUTO_WRAP
#define DISABLE_NEWLINE_AUTO_WRAP 0x0008
#endif

static HANDLE g_hOut = INVALID_HANDLE_VALUE;
static HANDLE g_hIn = INVALID_HANDLE_VALUE;
static DWORD g_orig_out_mode = 0;
static DWORD g_orig_in_mode = 0;
static UINT g_orig_out_cp = 0;
static bool g_tui_active = false;

static char *g_frame_buf = NULL;
static size_t g_frame_len = 0;
static size_t g_frame_cap = 0;

static void buf_reserve(size_t extra) {
    if (g_frame_len + extra <= g_frame_cap) return;
    size_t new_cap = g_frame_cap ? g_frame_cap : 65536;
    while (new_cap < g_frame_len + extra) {
        new_cap *= 2;
    }
    char *nb = (char *)realloc(g_frame_buf, new_cap);
    if (nb) {
        g_frame_buf = nb;
        g_frame_cap = new_cap;
    }
}

static void buf_append(const char *s, size_t n) {
    if (!s || n == 0) return;
    buf_reserve(n);
    if (g_frame_len + n <= g_frame_cap) {
        memcpy(g_frame_buf + g_frame_len, s, n);
        g_frame_len += n;
    }
}

static void buf_append_str(const char *s) {
    if (s) buf_append(s, strlen(s));
}

static BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) {
    (void)ctrl_type;
    tui_shutdown();
    return FALSE;
}

bool tui_init(void) {
    g_hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    g_hIn = GetStdHandle(STD_INPUT_HANDLE);
    if (g_hOut == INVALID_HANDLE_VALUE || g_hIn == INVALID_HANDLE_VALUE) {
        return false;
    }

    g_orig_out_cp = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    if (!GetConsoleMode(g_hOut, &g_orig_out_mode)) return false;
    if (!GetConsoleMode(g_hIn, &g_orig_in_mode)) return false;

    DWORD out_mode = g_orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | DISABLE_NEWLINE_AUTO_WRAP;
    if (!SetConsoleMode(g_hOut, out_mode)) {
        /* Fallback without DISABLE_NEWLINE_AUTO_WRAP if older host */
        out_mode = g_orig_out_mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        if (!SetConsoleMode(g_hOut, out_mode)) return false;
    }

    DWORD in_mode = (g_orig_in_mode | ENABLE_WINDOW_INPUT | ENABLE_EXTENDED_FLAGS) &
                    ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_QUICK_EDIT_MODE);
    SetConsoleMode(g_hIn, in_mode);

    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);

    const char *enter_seq = "\x1b[?1049h\x1b[?25l\x1b[2J\x1b[H";
    DWORD written = 0;
    WriteConsoleA(g_hOut, enter_seq, (DWORD)strlen(enter_seq), &written, NULL);

    g_tui_active = true;
    return true;
}

void tui_shutdown(void) {
    if (!g_tui_active) return;
    g_tui_active = false;

    const char *exit_seq = "\x1b[0m\x1b[?25h\x1b[?1049l";
    DWORD written = 0;
    WriteConsoleA(g_hOut, exit_seq, (DWORD)strlen(exit_seq), &written, NULL);

    SetConsoleMode(g_hOut, g_orig_out_mode);
    SetConsoleMode(g_hIn, g_orig_in_mode);
    if (g_orig_out_cp) SetConsoleOutputCP(g_orig_out_cp);

    free(g_frame_buf);
    g_frame_buf = NULL;
    g_frame_len = 0;
    g_frame_cap = 0;
}

void tui_get_size(int *width, int *height) {
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(g_hOut, &csbi)) {
        int w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
        int h = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
        if (width) *width = w > 0 ? w : 80;
        if (height) *height = h > 0 ? h : 25;
    } else {
        if (width) *width = 120;
        if (height) *height = 30;
    }
}

void tui_begin_frame(void) {
    g_frame_len = 0;
    buf_append_str("\x1b[H\x1b[0m");
}

void tui_end_frame(void) {
    if (!g_tui_active || g_frame_len == 0) return;
    DWORD written = 0;
    size_t offset = 0;
    while (offset < g_frame_len) {
        DWORD chunk = (DWORD)((g_frame_len - offset > 32768) ? 32768 : (g_frame_len - offset));
        if (!WriteConsoleA(g_hOut, g_frame_buf + offset, chunk, &written, NULL)) {
            break;
        }
        offset += written;
        if (written == 0) break;
    }
}

void tui_move(int row, int col) {
    char tmp[32];
    int n = snprintf(tmp, sizeof(tmp), "\x1b[%d;%dH", row < 1 ? 1 : row, col < 1 ? 1 : col);
    if (n > 0) buf_append(tmp, (size_t)n);
}

void tui_reset_style(void) {
    buf_append_str("\x1b[0m");
}

void tui_set_fg(int color) {
    char tmp[24];
    int n = 0;
    if (color < 0) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[39m");
    } else if (color < 8) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[%dm", 30 + color);
    } else if (color < 16) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[%dm", 90 + (color - 8));
    } else {
        n = snprintf(tmp, sizeof(tmp), "\x1b[38;5;%dm", color);
    }
    if (n > 0) buf_append(tmp, (size_t)n);
}

void tui_set_bg(int color) {
    char tmp[24];
    int n = 0;
    if (color < 0) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[49m");
    } else if (color < 8) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[%dm", 40 + color);
    } else if (color < 16) {
        n = snprintf(tmp, sizeof(tmp), "\x1b[%dm", 100 + (color - 8));
    } else {
        n = snprintf(tmp, sizeof(tmp), "\x1b[48;5;%dm", color);
    }
    if (n > 0) buf_append(tmp, (size_t)n);
}

void tui_set_attr(bool bold, bool dim, bool reverse) {
    if (bold) buf_append_str("\x1b[1m");
    if (dim) buf_append_str("\x1b[2m");
    if (reverse) buf_append_str("\x1b[7m");
}

void tui_puts(const char *s) {
    if (s) buf_append_str(s);
}

void tui_printf(const char *fmt, ...) {
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)n;
        if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
        buf_append(tmp, len);
    }
}

/* Count UTF-8 codepoints and return byte length for up to max_cp codepoints */
static size_t utf8_prefix_bytes(const char *s, int max_cp, int *out_cp) {
    size_t i = 0;
    int cp = 0;
    while (s[i] != '\0' && cp < max_cp) {
        unsigned char c = (unsigned char)s[i];
        if ((c & 0x80) == 0) {
            i += 1;
        } else if ((c & 0xE0) == 0xC0) {
            if (s[i + 1] == '\0') break;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (s[i + 1] == '\0' || s[i + 2] == '\0') break;
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (s[i + 1] == '\0' || s[i + 2] == '\0' || s[i + 3] == '\0') break;
            i += 4;
        } else {
            i += 1;
        }
        cp++;
    }
    if (out_cp) *out_cp = cp;
    return i;
}

static int utf8_count_cp(const char *s) {
    int cp = 0;
    size_t i = 0;
    while (s[i] != '\0') {
        unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) != 0x80) cp++;
        i++;
    }
    return cp;
}

void tui_puts_trunc(const char *s, int max_cols) {
    if (!s || max_cols <= 0) return;
    int total_cp = utf8_count_cp(s);
    if (total_cp <= max_cols) {
        buf_append_str(s);
        return;
    }
    if (max_cols == 1) {
        buf_append_str("~");
        return;
    }
    int out_cp = 0;
    size_t bytes = utf8_prefix_bytes(s, max_cols - 1, &out_cp);
    buf_append(s, bytes);
    buf_append_str("~");
}

void tui_puts_padded(const char *s, int width, bool right_align) {
    if (width <= 0) return;
    if (!s) s = "";
    int cp = utf8_count_cp(s);
    if (cp >= width) {
        tui_puts_trunc(s, width);
        return;
    }
    int pad = width - cp;
    if (right_align) {
        for (int i = 0; i < pad; i++) buf_append(" ", 1);
        buf_append_str(s);
    } else {
        buf_append_str(s);
        for (int i = 0; i < pad; i++) buf_append(" ", 1);
    }
}

void tui_fill_line(int row, int col, int width, char ch) {
    if (width <= 0) return;
    tui_move(row, col);
    for (int i = 0; i < width; i++) {
        buf_append(&ch, 1);
    }
}

void tui_draw_box(int row, int col, int height, int width, const char *title, int border_fg) {
    if (height < 2 || width < 2) return;
    tui_set_fg(border_fg);

    tui_move(row, col);
    buf_append_str("┌");
    for (int i = 0; i < width - 2; i++) buf_append_str("─");
    buf_append_str("┐");

    for (int r = 1; r < height - 1; r++) {
        tui_move(row + r, col);
        buf_append_str("│");
        for (int i = 0; i < width - 2; i++) buf_append(" ", 1);
        buf_append_str("│");
    }

    tui_move(row + height - 1, col);
    buf_append_str("└");
    for (int i = 0; i < width - 2; i++) buf_append_str("─");
    buf_append_str("┘");

    if (title && title[0] != '\0' && width > 6) {
        tui_move(row, col + 2);
        tui_set_attr(true, false, false);
        buf_append(" ", 1);
        tui_puts_trunc(title, width - 6);
        buf_append(" ", 1);
        tui_reset_style();
    }
    tui_reset_style();
}

void tui_draw_hbar(int row, int col, int width, double pct, int fill_fg, int empty_fg) {
    if (width <= 0) return;
    if (pct < 0.0) pct = 0.0;
    if (pct > 100.0) pct = 100.0;
    int filled = (int)((pct / 100.0) * width + 0.5);
    if (filled > width) filled = width;

    tui_move(row, col);
    tui_set_fg(fill_fg);
    for (int i = 0; i < filled; i++) buf_append_str("█");
    tui_set_fg(empty_fg);
    for (int i = filled; i < width; i++) buf_append_str("░");
    tui_reset_style();
}

static const char *SPARK_BLOCKS[9] = {
    " ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"
};

void tui_draw_sparkline(int row, int col, int width, const double *vals, int count, double max_val, int fg) {
    if (width <= 0 || max_val <= 0.0) return;
    tui_move(row, col);
    tui_set_fg(fg);
    int start = count > width ? count - width : 0;
    int pad = width - (count - start);
    for (int i = 0; i < pad; i++) buf_append(" ", 1);
    for (int i = start; i < count; i++) {
        double v = vals[i];
        if (v < 0.0) v = 0.0;
        if (v > max_val) v = max_val;
        int lvl = (int)((v / max_val) * 8.0 + 0.5);
        if (lvl < 0) lvl = 0;
        if (lvl > 8) lvl = 8;
        buf_append_str(SPARK_BLOCKS[lvl]);
    }
    tui_reset_style();
}

void tui_draw_chart(int row, int col, int height, int width, const double *vals, int count, double max_val, int fg) {
    if (height <= 0 || width <= 0 || max_val <= 0.0) return;
    int start = count > width ? count - width : 0;
    int pad = width - (count - start);

    tui_set_fg(fg);
    for (int r = 0; r < height; r++) {
        /* Top row is height-1, bottom row is 0 */
        int row_idx = height - 1 - r;
        double row_min = ((double)row_idx / (double)height) * max_val;
        double row_span = max_val / (double)height;

        tui_move(row + r, col);
        for (int i = 0; i < pad; i++) buf_append(" ", 1);
        for (int i = start; i < count; i++) {
            double v = vals[i];
            if (v < 0.0) v = 0.0;
            if (v > max_val) v = max_val;
            double local = (v - row_min) / row_span;
            if (local <= 0.0) {
                buf_append(" ", 1);
            } else if (local >= 1.0) {
                buf_append_str("█");
            } else {
                int lvl = (int)(local * 8.0 + 0.5);
                if (lvl < 1) lvl = 1;
                if (lvl > 8) lvl = 8;
                buf_append_str(SPARK_BLOCKS[lvl]);
            }
        }
    }
    tui_reset_style();
}

bool tui_poll_event(TuiEvent *ev, DWORD timeout_ms) {
    if (!ev) return false;
    memset(ev, 0, sizeof(*ev));

    DWORD wait = WaitForSingleObject(g_hIn, timeout_ms);
    if (wait != WAIT_OBJECT_0) return false;

    INPUT_RECORD rec;
    DWORD read = 0;
    while (PeekConsoleInputW(g_hIn, &rec, 1, &read) && read > 0) {
        if (!ReadConsoleInputW(g_hIn, &rec, 1, &read) || read == 0) break;

        if (rec.EventType == WINDOW_BUFFER_SIZE_EVENT) {
            ev->type = TUI_KEY_RESIZE;
            tui_get_size(&ev->width, &ev->height);
            return true;
        }
        if (rec.EventType == KEY_EVENT && rec.Event.KeyEvent.bKeyDown) {
            KEY_EVENT_RECORD *ke = &rec.Event.KeyEvent;
            DWORD state = ke->dwControlKeyState;
            ev->ctrl = (state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            ev->alt = (state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
            ev->shift = (state & SHIFT_PRESSED) != 0;

            switch (ke->wVirtualKeyCode) {
                case VK_UP:     ev->type = TUI_KEY_UP; return true;
                case VK_DOWN:   ev->type = TUI_KEY_DOWN; return true;
                case VK_LEFT:   ev->type = TUI_KEY_LEFT; return true;
                case VK_RIGHT:  ev->type = TUI_KEY_RIGHT; return true;
                case VK_PRIOR:  ev->type = TUI_KEY_PGUP; return true;
                case VK_NEXT:   ev->type = TUI_KEY_PGDN; return true;
                case VK_HOME:   ev->type = TUI_KEY_HOME; return true;
                case VK_END:    ev->type = TUI_KEY_END; return true;
                case VK_RETURN: ev->type = TUI_KEY_ENTER; return true;
                case VK_ESCAPE: ev->type = TUI_KEY_ESC; return true;
                case VK_BACK:   ev->type = TUI_KEY_BACKSPACE; return true;
                case VK_DELETE: ev->type = TUI_KEY_DELETE; return true;
                case VK_TAB:
                    ev->type = ev->shift ? TUI_KEY_SHIFT_TAB : TUI_KEY_TAB;
                    return true;
                case VK_F1:     ev->type = TUI_KEY_F1; return true;
                case VK_F2:     ev->type = TUI_KEY_F2; return true;
                case VK_F3:     ev->type = TUI_KEY_F3; return true;
                case VK_F4:     ev->type = TUI_KEY_F4; return true;
                case VK_F5:     ev->type = TUI_KEY_F5; return true;
                default:
                    if (ke->uChar.UnicodeChar != 0) {
                        ev->type = TUI_KEY_CHAR;
                        ev->ch = (uint32_t)ke->uChar.UnicodeChar;
                        return true;
                    }
                    break;
            }
        }
    }
    return false;
}

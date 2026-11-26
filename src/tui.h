#ifndef TASKVIEW_TUI_H
#define TASKVIEW_TUI_H

#include "common.h"

typedef enum {
    TUI_KEY_NONE = 0,
    TUI_KEY_CHAR,
    TUI_KEY_UP,
    TUI_KEY_DOWN,
    TUI_KEY_LEFT,
    TUI_KEY_RIGHT,
    TUI_KEY_PGUP,
    TUI_KEY_PGDN,
    TUI_KEY_HOME,
    TUI_KEY_END,
    TUI_KEY_ENTER,
    TUI_KEY_ESC,
    TUI_KEY_BACKSPACE,
    TUI_KEY_DELETE,
    TUI_KEY_TAB,
    TUI_KEY_SHIFT_TAB,
    TUI_KEY_F1,
    TUI_KEY_F2,
    TUI_KEY_F3,
    TUI_KEY_F4,
    TUI_KEY_F5,
    TUI_KEY_RESIZE
} TuiKeyType;

typedef struct {
    TuiKeyType type;
    uint32_t ch;     /* Unicode codepoint for TUI_KEY_CHAR */
    bool ctrl;
    bool alt;
    bool shift;
    int width;       /* Populated on TUI_KEY_RESIZE */
    int height;
} TuiEvent;

/* Standard 16/256 ANSI color helpers */
typedef enum {
    TUI_COLOR_DEFAULT = -1,
    TUI_COLOR_BLACK = 0,
    TUI_COLOR_RED = 1,
    TUI_COLOR_GREEN = 2,
    TUI_COLOR_YELLOW = 3,
    TUI_COLOR_BLUE = 4,
    TUI_COLOR_MAGENTA = 5,
    TUI_COLOR_CYAN = 6,
    TUI_COLOR_WHITE = 7,
    TUI_COLOR_BRIGHT_BLACK = 8,
    TUI_COLOR_BRIGHT_RED = 9,
    TUI_COLOR_BRIGHT_GREEN = 10,
    TUI_COLOR_BRIGHT_YELLOW = 11,
    TUI_COLOR_BRIGHT_BLUE = 12,
    TUI_COLOR_BRIGHT_MAGENTA = 13,
    TUI_COLOR_BRIGHT_CYAN = 14,
    TUI_COLOR_BRIGHT_WHITE = 15
} TuiColor;

bool tui_init(void);
void tui_shutdown(void);
void tui_get_size(int *width, int *height);

void tui_begin_frame(void);
void tui_end_frame(void);

void tui_move(int row, int col); /* 1-based row, col */
void tui_reset_style(void);
void tui_set_fg(int color);      /* -1 default, 0..15 standard, >=16 xterm-256 */
void tui_set_bg(int color);      /* -1 default, 0..15 standard, >=16 xterm-256 */
void tui_set_attr(bool bold, bool dim, bool reverse);

void tui_puts(const char *s);
void tui_printf(const char *fmt, ...);
void tui_puts_trunc(const char *s, int max_cols);
void tui_puts_padded(const char *s, int width, bool right_align);
void tui_fill_line(int row, int col, int width, char ch);

void tui_draw_box(int row, int col, int height, int width, const char *title, int border_fg);
void tui_draw_hbar(int row, int col, int width, double pct, int fill_fg, int empty_fg);
void tui_draw_sparkline(int row, int col, int width, const double *vals, int count, double max_val, int fg);
void tui_draw_chart(int row, int col, int height, int width, const double *vals, int count, double max_val, int fg);

bool tui_poll_event(TuiEvent *ev, DWORD timeout_ms);

#endif /* TASKVIEW_TUI_H */

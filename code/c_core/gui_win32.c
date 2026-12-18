#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <direct.h>

#include "gui_win32.h"
#include "maze_types.h"
#include "maze_utils.h"
#include "maze_gen.h"
#include "maze_solve.h"
#include "server_win.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

/* 自定义后台任务完成消息 */
#define WM_RL_SOLVE_DONE   (WM_APP + 10)
#define WM_BATCH_EXP_DONE  (WM_APP + 11)
#define TIMER_ID_PLAYBACK  1001

/* ============================================================================
 * 1. 主题配色系统（支持暗夜极光 Dark 与 学术浅色 Light 一键切换）
 * ============================================================================ */
typedef struct {
    COLORREF bg_base;
    COLORREF bg_topbar;
    COLORREF bg_card;
    COLORREF bg_card_alt;
    COLORREF bg_input;
    COLORREF border_subtle;
    COLORREF border_accent;
    COLORREF text_primary;
    COLORREF text_secondary;
    COLORREF text_muted;

    COLORREF accent_indigo;
    COLORREF accent_indigo_hover;
    COLORREF accent_cyan;
    COLORREF accent_emerald;
    COLORREF accent_amber;
    COLORREF accent_rose;
    COLORREF accent_violet;

    COLORREF maze_canvas_bg;
    COLORREF maze_wall;
    COLORREF maze_wall_hi;
    COLORREF maze_road;
    COLORREF maze_grid;
} ThemePalette;

static const ThemePalette THEME_DARK = {
    RGB(10, 12, 17),     /* bg_base - Obsidian Studio */
    RGB(14, 17, 23),     /* bg_topbar */
    RGB(18, 22, 30),     /* bg_card */
    RGB(25, 30, 41),     /* bg_card_alt */
    RGB(12, 15, 21),     /* bg_input */
    RGB(38, 45, 61),     /* border_subtle */
    RGB(99, 102, 241),   /* border_accent */
    RGB(241, 245, 249),  /* text_primary */
    RGB(148, 163, 184),  /* text_secondary */
    RGB(100, 116, 139),  /* text_muted */

    RGB(99, 102, 241),   /* accent_indigo */
    RGB(124, 127, 248),  /* accent_indigo_hover */
    RGB(20, 184, 166),   /* accent_cyan */
    RGB(16, 185, 129),   /* accent_emerald */
    RGB(245, 158, 11),   /* accent_amber */
    RGB(244, 63, 94),    /* accent_rose */
    RGB(139, 92, 246),   /* accent_violet */

    RGB(9, 12, 18),      /* maze_canvas_bg */
    RGB(30, 38, 54),     /* maze_wall */
    RGB(44, 55, 76),     /* maze_wall_hi */
    RGB(13, 17, 26),     /* maze_road */
    RGB(24, 31, 46)      /* maze_grid */
};

static const ThemePalette THEME_LIGHT = {
    RGB(246, 248, 251),  /* bg_base - Swiss Paper */
    RGB(255, 255, 255),  /* bg_topbar */
    RGB(255, 255, 255),  /* bg_card */
    RGB(241, 245, 249),  /* bg_card_alt */
    RGB(248, 250, 252),  /* bg_input */
    RGB(223, 230, 239),  /* border_subtle */
    RGB(79, 70, 229),    /* border_accent */
    RGB(15, 23, 42),     /* text_primary */
    RGB(71, 85, 105),    /* text_secondary */
    RGB(115, 130, 150),  /* text_muted */

    RGB(79, 70, 229),    /* accent_indigo */
    RGB(99, 90, 242),    /* accent_indigo_hover */
    RGB(13, 148, 136),   /* accent_cyan */
    RGB(5, 150, 105),    /* accent_emerald */
    RGB(217, 119, 6),    /* accent_amber */
    RGB(225, 29, 72),    /* accent_rose */
    RGB(124, 58, 237),   /* accent_violet */

    RGB(236, 240, 246),  /* maze_canvas_bg */
    RGB(45, 55, 72),     /* maze_wall */
    RGB(66, 79, 102),    /* maze_wall_hi */
    RGB(255, 255, 255),  /* maze_road */
    RGB(226, 232, 240)   /* maze_grid */
};

/* ============================================================================
 * 2. 界面视图与控件 ID 枚举
 * ============================================================================ */
typedef enum {
    VIEW_HUB         = 0,
    VIEW_ARENA       = 1,
    VIEW_EXPERIMENTS = 2,
    VIEW_REPORT      = 3
} StudioView;

typedef enum {
    ARENA_SOLVER_BFS = 0,
    ARENA_SOLVER_DFS = 1,
    ARENA_SOLVER_RL  = 2
} ArenaSolverTab;

enum {
    CMD_NONE = 0,
    CMD_NAV_HUB,
    CMD_NAV_ARENA,
    CMD_NAV_EXP,
    CMD_NAV_REPORT,
    CMD_TOGGLE_THEME,
    CMD_REFRESH_STATUS,

    CMD_JUMP_ALGO_BASE = 100, /* + 0..4 */
    CMD_SELECT_ALGO_BASE = 110, /* + 0..4 */

    CMD_GEN_ALGO_BASE = 120, /* + 0..2 */
    CMD_GEN_R_M5, CMD_GEN_R_M1, CMD_GEN_R_P1, CMD_GEN_R_P5,
    CMD_GEN_C_M5, CMD_GEN_C_M1, CMD_GEN_C_P1, CMD_GEN_C_P5,
    CMD_GEN_SEED_M1, CMD_GEN_SEED_P1, CMD_GEN_SEED_RND,
    CMD_GEN_PRESET_10, CMD_GEN_PRESET_20,
    CMD_DO_GENERATE,

    CMD_LOAD_PRESET_LOOP,
    CMD_LOAD_PRESET_UNREACH,
    CMD_LOAD_PRESET_TREE15,
    CMD_LOAD_PRESET_BRAID11,
    CMD_OPEN_FILE_DIALOG,
    CMD_SAVE_QUICK,
    CMD_SAVE_FILE_DIALOG,

    CMD_PLAY_PAUSE,
    CMD_STEP_ONCE,
    CMD_INSTANT_END,
    CMD_RESET_SEARCH,
    CMD_SCRUB_BAR,
    CMD_SPEED_BAR,
    CMD_COMPARE_ALL_C,

    CMD_RL_MODE_TOGGLE,
    CMD_RL_EP_M100, CMD_RL_EP_P100,
    CMD_RL_ALPHA_M, CMD_RL_ALPHA_P,
    CMD_RL_GAMMA_M, CMD_RL_GAMMA_P,
    CMD_RL_TOGGLE_HEAT,
    CMD_RL_TOGGLE_ARROW,
    CMD_RL_START_TRAIN,

    CMD_EXP_RUN_ALL,
    CMD_EXP_RUN_C,
    CMD_EXP_RUN_RL,
    CMD_EXP_LOAD_ROW_BASE = 300, /* + 0..19 */

    CMD_REP_RELOAD = 400,
    CMD_REP_TOC_BASE = 410 /* + 0..19 */
};

typedef enum {
    BTN_STYLE_CARD_GHOST = 0,
    BTN_STYLE_PRIMARY,
    BTN_STYLE_VIOLET,
    BTN_STYLE_DANGER,
    BTN_STYLE_NAV_PILL,
    BTN_STYLE_TAB
} BtnStyle;

typedef struct {
    int id;
    RECT rc;
    bool enabled;
} Hotspot;

#define MAX_HOTSPOTS 256

/* 同图多算法对比快照 */
typedef struct {
    bool has_run;
    SearchStatus status;
    int path_length;
    int expanded_count;
    double elapsed_us;
} SameMazeSnap;

/* 实验台解析后的单行记录 */
typedef struct {
    char label[96];
    char file[256];
    int room_rows, room_cols, seed;
    bool is_special;
    bool generated;
    bool tree_ok;
    int dead_ends;
    int shortest_dist;
    int len[3];  /* bfs, dfs, rl (-1=无路, -2=待实现) */
    int exp[3];
} BenchRow;

/* ============================================================================
 * 3. 全局 GUI 状态（单窗口线程安全）
 * ============================================================================ */
static struct {
    HWND hwnd;
    char project_root[512];
    bool dark_mode;
    StudioView view;

    /* 字体资源 */
    HFONT font_hero;
    HFONT font_h2;
    HFONT font_h3;
    HFONT font_body;
    HFONT font_bold;
    HFONT font_small;
    HFONT font_mono;
    HFONT font_kpi;
    HFONT font_rep_h1;
    HFONT font_rep_h2;
    HFONT font_rep_h3;
    HFONT font_rep_body;
    HFONT font_rep_bold;
    HFONT font_rep_table;
    HFONT font_rep_tbl_hdr;
    HFONT font_rep_mono;

    /* 模块实现探测缓存 */
    bool gen_impl[2];
    bool sol_impl[3]; /* 0: BFS, 1: DFS, 2: Python RL */

    /* 当前迷宫与拓扑 */
    Maze maze;
    MazeTopologyStats topo;
    char active_map_label[256];

    /* 生成器设置 */
    GenAlgoType gen_algo;
    int gen_rows;
    int gen_cols;
    int gen_seed;

    /* 寻路舞台状态 */
    ArenaSolverTab solver_tab;
    SearchTrace *trace;
    int current_step;
    bool is_playing;
    int steps_per_sec;
    SameMazeSnap same_maze[3];

    /* 迷宫画布几何与悬停坐标 */
    RECT maze_canvas_rc;
    int cell_px;
    int grid_ox, grid_oy;
    int hover_r, hover_c;

    /* 进度条与速度条几何 */
    RECT scrub_bar_rc;
    RECT speed_bar_rc;
    bool dragging_scrub;
    bool dragging_speed;

    /* Python RL 参数与可视化叠加数据 */
    int rl_mode; /* 0: q_learning, 1: sarsa */
    int rl_episodes;
    double rl_alpha;
    double rl_gamma;
    int rl_seed;
    bool rl_show_heat;
    bool rl_show_arrows;
    bool rl_has_overlay;
    bool rl_busy;
    double rl_v_heat[GRID_BUF_SIZE][GRID_BUF_SIZE];
    int rl_policy_dir[GRID_BUF_SIZE][GRID_BUF_SIZE];
    double rl_q_grid[GRID_BUF_SIZE][GRID_BUF_SIZE][4];
    double rl_rewards_ma[2048];
    int rl_rewards_cnt;
    int rl_conv_ep;
    double rl_train_ms;

    /* 批量实验控制台数据 */
    bool exp_busy;
    char exp_banner[320];
    BenchRow bench_rows[20];
    int bench_row_cnt;
    int exp_scroll_y;

    /* 实验报告展示中心数据 */
    char *report_raw;
    char report_source[128];
    int report_scroll_y;
    int report_content_h;
    RECT report_view_rc;
    char toc_titles[20][128];
    int toc_y_offsets[20];
    int toc_count;

    /* 顶部轻提示状态 */
    char toast_msg[512];
    DWORD toast_expire_tick;
    bool toast_is_err;

    /* 每帧热点按钮表 */
    Hotspot hotspots[MAX_HOTSPOTS];
    int hotspot_cnt;
    int hover_id;
    int active_id;
} G;

/* ============================================================================
 * 4. 底层绘图与字符串转换工具
 * ============================================================================ */
static const ThemePalette *theme(void) {
    return G.dark_mode ? &THEME_DARK : &THEME_LIGHT;
}

static void show_toast(const char *msg, bool is_err) {
    snprintf(G.toast_msg, sizeof(G.toast_msg), "%s", msg ? msg : "");
    G.toast_is_err = is_err;
    G.toast_expire_tick = GetTickCount() + 3600;
    if (G.hwnd) InvalidateRect(G.hwnd, NULL, FALSE);
}

static int utf8_to_wide(const char *utf8, wchar_t *wbuf, int wcap) {
    if (!utf8 || !wbuf || wcap <= 0) return 0;
    wbuf[0] = L'\0';
    return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wbuf, wcap);
}

static int wide_to_utf8(const wchar_t *wstr, char *ubuf, int ucap) {
    if (!wstr || !ubuf || ucap <= 0) return 0;
    ubuf[0] = '\0';
    return WideCharToMultiByte(CP_UTF8, 0, wstr, -1, ubuf, ucap, NULL, NULL);
}

static void fill_solid(HDC hdc, RECT rc, COLORREF col) {
    HBRUSH br = CreateSolidBrush(col);
    FillRect(hdc, &rc, br);
    DeleteObject(br);
}

static void draw_round_box(HDC hdc, RECT rc, int radius, COLORREF fill, COLORREF border, int border_w) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, border_w > 0 ? border_w : 1, border_w > 0 ? border : fill);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_accent_dot(HDC hdc, int cx, int cy, int r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);
}

static int draw_text_utf8(HDC hdc, const char *text, RECT rc, UINT fmt, HFONT font, COLORREF col) {
    if (!text || text[0] == '\0') return 0;
    wchar_t stack_w[1024];
    wchar_t *wptr = stack_w;
    int need = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    if (need > 1020) {
        wptr = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
        if (!wptr) return 0;
    }
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wptr, need);

    HGDIOBJ old_f = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, col);
    int h = DrawTextW(hdc, wptr, -1, &rc, fmt | DT_NOPREFIX);
    SelectObject(hdc, old_f);
    if (wptr != stack_w) free(wptr);
    return h;
}

static void draw_pill_tag(HDC hdc, int x, int y, const char *text, COLORREF bg, COLORREF fg, int *out_w) {
    wchar_t wbuf[128];
    utf8_to_wide(text, wbuf, 128);
    HGDIOBJ old_f = SelectObject(hdc, G.font_small);
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(hdc, wbuf, (int)wcslen(wbuf), &sz);
    SelectObject(hdc, old_f);

    int w = sz.cx + 18;
    int h = 22;
    RECT rc = { x, y, x + w, y + h };
    draw_round_box(hdc, rc, 11, bg, fg, 1);
    draw_text_utf8(hdc, text, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_small, fg);
    if (out_w) *out_w = w;
}

static void register_hotspot(int id, RECT rc, bool enabled) {
    if (id <= CMD_NONE || G.hotspot_cnt >= MAX_HOTSPOTS) return;
    G.hotspots[G.hotspot_cnt].id = id;
    G.hotspots[G.hotspot_cnt].rc = rc;
    G.hotspots[G.hotspot_cnt].enabled = enabled;
    G.hotspot_cnt++;
}

static COLORREF blend_rgb(COLORREF c1, COLORREF c2, double t) {
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    int r = (int)(GetRValue(c1) + (GetRValue(c2) - GetRValue(c1)) * t);
    int g = (int)(GetGValue(c1) + (GetGValue(c2) - GetGValue(c1)) * t);
    int b = (int)(GetBValue(c1) + (GetBValue(c2) - GetBValue(c1)) * t);
    return RGB(r, g, b);
}

static void draw_ui_button(HDC hdc, int id, RECT rc, const char *label, BtnStyle style, bool active, bool enabled) {
    const ThemePalette *T = theme();
    bool hovered = enabled && (G.hover_id == id);
    bool pressed = enabled && (G.active_id == id);

    COLORREF fill = T->bg_card_alt;
    COLORREF border = T->border_subtle;
    COLORREF fg = T->text_primary;
    int radius = 9;

    if (style == BTN_STYLE_PRIMARY) {
        fill = hovered ? T->accent_indigo_hover : T->accent_indigo;
        border = fill;
        fg = RGB(255, 255, 255);
    } else if (style == BTN_STYLE_VIOLET) {
        fill = hovered ? blend_rgb(T->accent_violet, RGB(255,255,255), 0.14) : T->accent_violet;
        border = fill;
        fg = RGB(255, 255, 255);
    } else if (style == BTN_STYLE_DANGER) {
        fill = hovered ? blend_rgb(T->bg_card_alt, T->accent_rose, 0.30)
                       : blend_rgb(T->bg_card, T->accent_rose, 0.16);
        border = T->accent_rose;
        fg = T->accent_rose;
    } else if (style == BTN_STYLE_NAV_PILL) {
        radius = 16;
        if (active) {
            fill = T->accent_indigo;
            border = T->accent_indigo;
            fg = RGB(255, 255, 255);
        } else {
            fill = hovered ? T->bg_card_alt : T->bg_topbar;
            border = hovered ? T->border_accent : T->bg_topbar;
            fg = hovered ? T->text_primary : T->text_secondary;
        }
    } else if (style == BTN_STYLE_TAB) {
        if (active) {
            fill = T->accent_indigo;
            border = T->accent_indigo;
            fg = RGB(255, 255, 255);
        } else {
            fill = hovered ? blend_rgb(T->bg_card_alt, T->accent_indigo, 0.18) : T->bg_card_alt;
            border = hovered ? T->border_accent : T->border_subtle;
            fg = hovered ? T->text_primary : T->text_secondary;
        }
    } else { /* BTN_STYLE_CARD_GHOST */
        if (active) {
            fill = blend_rgb(T->bg_card_alt, T->accent_indigo, 0.26);
            border = T->accent_indigo;
            fg = T->text_primary;
        } else if (hovered) {
            fill = blend_rgb(T->bg_card_alt, T->accent_indigo, 0.15);
            border = T->border_accent;
        }
    }

    if (!enabled) {
        fill = T->bg_card;
        border = T->border_subtle;
        fg = T->text_muted;
    } else if (pressed) {
        OffsetRect(&rc, 0, 1);
    }

    draw_round_box(hdc, rc, radius, fill, border, 1);
    draw_text_utf8(hdc, label, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_bold, fg);
    register_hotspot(id, rc, enabled);
}

static void apply_dwm_titlebar_theme(HWND hwnd, bool dark) {
    HMODULE hDwm = LoadLibraryA("dwmapi.dll");
    if (!hDwm) return;
    typedef HRESULT (WINAPI *PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
    PFN_DwmSetWindowAttribute fn = NULL;
    FARPROC raw_fn = GetProcAddress(hDwm, "DwmSetWindowAttribute");
    memcpy(&fn, &raw_fn, sizeof(fn));
    if (fn) {
        BOOL val = dark ? TRUE : FALSE;
        fn(hwnd, 20, &val, sizeof(val)); /* DWMWA_USE_IMMERSIVE_DARK_MODE */
        fn(hwnd, 19, &val, sizeof(val)); /* 兼容早期 Win10 版本 */
    }
    FreeLibrary(hDwm);
}

/* ============================================================================
 * 5. 文件读取与轻量级 JSON 提取（用于读取 Python RL 结果与实验基准结果）
 * ============================================================================ */
static char *load_text_file(const char *path) {
    FILE *fp = maze_fopen_utf8(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > 8 * 1024 * 1024) { fclose(fp); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[n] = '\0';
    return buf;
}

static const char *find_json_field(const char *src, const char *end_limit, const char *key) {
    if (!src || !key) return NULL;
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(src, pat);
    while (p && (!end_limit || p < end_limit)) {
        const char *q = p + strlen(pat);
        while (*q && isspace((unsigned char)*q)) q++;
        if (*q == ':') {
            q++;
            while (*q && isspace((unsigned char)*q)) q++;
            return q;
        }
        p = strstr(p + 1, pat);
    }
    return NULL;
}

static int parse_json_int_in(const char *src, const char *end_limit, const char *key, int def_val) {
    const char *v = find_json_field(src, end_limit, key);
    if (!v) return def_val;
    return (int)strtol(v, NULL, 10);
}

static double parse_json_double_in(const char *src, const char *end_limit, const char *key, double def_val) {
    const char *v = find_json_field(src, end_limit, key);
    if (!v) return def_val;
    return strtod(v, NULL);
}

static bool parse_json_bool_in(const char *src, const char *end_limit, const char *key, bool def_val) {
    const char *v = find_json_field(src, end_limit, key);
    if (!v) return def_val;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return def_val;
}

static void parse_json_str_in(const char *src, const char *end_limit, const char *key, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    const char *v = find_json_field(src, end_limit, key);
    if (!v || *v != '"') return;
    v++;
    size_t i = 0;
    while (*v && *v != '"' && i + 1 < cap) {
        if (*v == '\\' && *(v + 1)) {
            v++;
            if (*v == 'n') out[i++] = ' ';
            else out[i++] = *v;
        } else {
            out[i++] = *v;
        }
        v++;
    }
    out[i] = '\0';
}

/* 静默启动外部进程（无黑框闪烁，兼容任意 Windows 环境） */
static int run_silent_command(const char *cmdline) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    char mutable_cmd[4096];
    snprintf(mutable_cmd, sizeof(mutable_cmd), "%s", cmdline);

    if (!CreateProcessA(NULL, mutable_cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, G.project_root, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)exit_code;
}

static int run_python_script_silent(const char *args) {
    char cmd[4096];
    snprintf(cmd, sizeof(cmd), "python %s", args);
    int rc = run_silent_command(cmd);
    if (rc != 0) {
        snprintf(cmd, sizeof(cmd), "py -3 %s", args);
        rc = run_silent_command(cmd);
    }
    return rc;
}

/* ============================================================================
 * 6. 状态探测、搜索重置、地图切换与报告/实验数据加载
 * ============================================================================ */
static void probe_all_implementations(void) {
    G.gen_impl[0] = is_generator_implemented(GEN_ALGO_BACKTRACKER);
    G.gen_impl[1] = is_generator_implemented(GEN_ALGO_PRIM);

    G.sol_impl[0] = is_solver_implemented(SOLVE_ALGO_BFS);
    G.sol_impl[1] = is_solver_implemented(SOLVE_ALGO_DFS);

    char rl_path[1024];
    snprintf(rl_path, sizeof(rl_path), "%s/code/rl/rl_agent.py", G.project_root);
    char *rl_src = load_text_file(rl_path);
    G.sol_impl[2] = (rl_src && strstr(rl_src, "IS_RL_IMPLEMENTED = True") != NULL);
    if (rl_src) free(rl_src);
}

static void stop_playback_timer(void) {
    if (G.is_playing && G.hwnd) {
        KillTimer(G.hwnd, TIMER_ID_PLAYBACK);
    }
    G.is_playing = false;
}

/* 严格遵循任务书 2.1.4：重置保留迷宫，清除路径、访问记录和统计 */
static void reset_search_state(bool clear_rl_overlay) {
    stop_playback_timer();
    if (G.trace) {
        trace_init(G.trace);
    }
    G.current_step = 0;
    if (clear_rl_overlay) {
        G.rl_has_overlay = false;
    }
    if (G.hwnd) InvalidateRect(G.hwnd, NULL, FALSE);
}

static void set_active_maze(const Maze *m, const char *label) {
    G.maze = *m;
    maze_analyze_topology(&G.maze, &G.topo);
    snprintf(G.active_map_label, sizeof(G.active_map_label), "%s", label ? label : "自定义迷宫");
    memset(G.same_maze, 0, sizeof(G.same_maze));
    G.hover_r = -1;
    G.hover_c = -1;
    reset_search_state(true);
}

static void select_solver_tab(ArenaSolverTab tab) {
    G.solver_tab = tab;
    /* 任务书 2.1.4：切换算法时必须清除旧搜索状态 */
    reset_search_state(false);
}

static void reload_report_and_bench_files(void) {
    /* 1. 加载总实验报告（按优先级依次探测工作区 report/、提交包根目录、自动实验汇总表） */
    if (G.report_raw) {
        free(G.report_raw);
        G.report_raw = NULL;
    }
    G.report_source[0] = '\0';

    char p1[1024], p2[1024], p3[1024];
    snprintf(p1, sizeof(p1), "%s/report/实验报告.md", G.project_root);
    snprintf(p2, sizeof(p2), "%s/实验报告.md", G.project_root);
    snprintf(p3, sizeof(p3), "%s/datas/experiment_tables.md", G.project_root);

    char *rep_txt = load_text_file(p1);
    if (rep_txt) {
        snprintf(G.report_source, sizeof(G.report_source), "已载入 · report/实验报告.md");
    } else if ((rep_txt = load_text_file(p2)) != NULL) {
        snprintf(G.report_source, sizeof(G.report_source), "已载入 · 实验报告.md");
    } else if ((rep_txt = load_text_file(p3)) != NULL) {
        snprintf(G.report_source, sizeof(G.report_source), "已载入 · datas/experiment_tables.md");
    }

    if (rep_txt) {
        G.report_raw = rep_txt;
    } else {
        G.report_raw = (char *)malloc(256);
        if (G.report_raw) {
            strcpy(G.report_raw, "# 实验报告未找到\n请检查 report/实验报告.md 或 datas/experiment_tables.md 文件。");
        }
        snprintf(G.report_source, sizeof(G.report_source), "未找到报告文件");
    }

    /* 2. 解析 datas/benchmark_results.json 或 datas/c_benchmark_results.json 供实验控制台图表使用 */
    G.bench_row_cnt = 0;
    char bpath[1024];
    snprintf(bpath, sizeof(bpath), "%s/datas/benchmark_results.json", G.project_root);
    char *bjson = load_text_file(bpath);
    if (!bjson) {
        snprintf(bpath, sizeof(bpath), "%s/datas/c_benchmark_results.json", G.project_root);
        bjson = load_text_file(bpath);
    }
    if (!bjson) return;

    const char *sol_keys[3] = { "bfs", "dfs", "rl" };
    const char *p = bjson;
    while (G.bench_row_cnt < 20 && (p = strstr(p, "\"solvers\"")) != NULL) {
        /* 向前找到所属对象的 '{'，向后找到配对块结尾 */
        const char *obj_start = p;
        while (obj_start > bjson && !(obj_start[0] == '{' && strstr(obj_start, "\"file\"") < p)) {
            obj_start--;
        }
        const char *sol_end = strchr(p, ']');
        const char *next_sol = strstr(p + 9, "\"solvers\"");
        const char *limit = next_sol ? next_sol : (bjson + strlen(bjson));
        (void)sol_end;

        BenchRow *row = &G.bench_rows[G.bench_row_cnt];
        memset(row, 0, sizeof(*row));
        parse_json_str_in(obj_start, p, "file", row->file, sizeof(row->file));

        char gen_name[64] = "";
        parse_json_str_in(obj_start, p, "generator_name", gen_name, sizeof(gen_name));
        if (gen_name[0] != '\0') {
            row->is_special = false;
            row->room_rows = parse_json_int_in(obj_start, p, "room_rows", 10);
            row->room_cols = parse_json_int_in(obj_start, p, "room_cols", 10);
            row->seed = parse_json_int_in(obj_start, p, "seed", 1);
            row->generated = parse_json_bool_in(obj_start, p, "generated", false);
            bool conn = parse_json_bool_in(obj_start, p, "all_connected", false);
            bool acyc = parse_json_bool_in(obj_start, p, "is_acyclic", false);
            row->tree_ok = conn && acyc;
            row->dead_ends = parse_json_int_in(obj_start, p, "dead_end_rooms", 0);
            row->shortest_dist = parse_json_int_in(p, limit, "shortest_distance", -1);
            snprintf(row->label, sizeof(row->label), "%s", gen_name);
        } else {
            row->is_special = true;
            row->generated = true;
            row->room_rows = parse_json_int_in(obj_start, p, "height", 5);
            row->room_cols = parse_json_int_in(obj_start, p, "width", 5);
            parse_json_str_in(obj_start, p, "label", row->label, sizeof(row->label));
        }

        for (int k = 0; k < 3; ++k) {
            const char *sk = find_json_field(p, limit, sol_keys[k]);
            if (!sk) {
                row->len[k] = -2;
                row->exp[k] = 0;
            } else {
                const char *sk_end = strchr(sk, '}');
                if (!sk_end || sk_end > limit) sk_end = limit;
                int st = parse_json_int_in(sk, sk_end, "status", -1);
                bool fnd = parse_json_bool_in(sk, sk_end, "found", false);
                row->exp[k] = parse_json_int_in(sk, sk_end, "expanded_count", 0);
                if (st == -1) row->len[k] = -2;
                else if (!fnd) row->len[k] = -1;
                else row->len[k] = parse_json_int_in(sk, sk_end, "path_length", 0);
            }
        }

        G.bench_row_cnt++;
        p += 9;
    }

    if (G.bench_row_cnt > 0 && G.exp_banner[0] == '\0') {
        snprintf(G.exp_banner, sizeof(G.exp_banner),
                 "✓ 已导入实测基准数据（%d 组对照）与完整总实验报告（%s），可直接载入回放或查阅报告",
                 G.bench_row_cnt, G.report_source[0] ? G.report_source : "就绪");
    }

    free(bjson);
}

/* ============================================================================
 * 7. Python RL 结果解析与后台异步工作线程（保证训练与批量实验时界面 0 卡顿）
 * ============================================================================ */
static bool parse_rl_json_into_state(const char *json_path) {
    trace_init(G.trace);
    char *txt = load_text_file(json_path);
    if (!txt) return false;

    const char *tr_sec = find_json_field(txt, NULL, "trace");
    if (!tr_sec) {
        char err[192] = "";
        parse_json_str_in(txt, NULL, "error", err, sizeof(err));
        G.trace->status = SEARCH_INVALID_MAZE;
        snprintf(G.trace->message, sizeof(G.trace->message), "%s", err[0] ? err : "RL 输出解析失败");
        free(txt);
        return false;
    }

    int st_code = parse_json_int_in(tr_sec, NULL, "status_code", -1);
    G.trace->status = (SearchStatus)st_code;
    G.trace->path_length = parse_json_int_in(tr_sec, NULL, "path_length", -1);
    G.trace->expanded_count = parse_json_int_in(tr_sec, NULL, "expanded_count", 0);
    G.trace->elapsed_us = parse_json_double_in(tr_sec, NULL, "elapsed_us", 0.0);
    G.trace->path_valid = parse_json_bool_in(tr_sec, NULL, "found", false);
    parse_json_str_in(tr_sec, NULL, "message", G.trace->message, sizeof(G.trace->message));

    if (G.trace->status == SEARCH_NOT_IMPLEMENTED) {
        free(txt);
        return true;
    }

    /* 解析 steps 数组中的每个 "cell": [r, c] */
    const char *steps_p = find_json_field(tr_sec, NULL, "steps");
    const char *path_p  = find_json_field(tr_sec, NULL, "path");
    if (steps_p) {
        const char *cp = steps_p;
        while ((cp = strstr(cp, "\"cell\"")) != NULL && (!path_p || cp < path_p)) {
            const char *br = strchr(cp, '[');
            if (!br) break;
            int r = 0, c = 0;
            if (sscanf(br, "[%d,%d]", &r, &c) == 2 || sscanf(br, "[%d, %d]", &r, &c) == 2) {
                if (G.trace->step_count < MAX_CELLS) {
                    TraceStep *st = &G.trace->steps[G.trace->step_count++];
                    st->cell.r = r;
                    st->cell.c = c;
                    st->discovered_count = 0;
                }
            }
            cp = br + 2;
        }
    }

    /* 解析 path 数组 [[r,c], ...] */
    if (path_p && *path_p == '[') {
        const char *pp = path_p + 1;
        while (*pp && *pp != ']') {
            if (*pp == '[') {
                int r = 0, c = 0;
                if (sscanf(pp, "[%d,%d]", &r, &c) == 2 || sscanf(pp, "[%d, %d]", &r, &c) == 2) {
                    trace_append_path_cell(G.trace, r, c);
                }
                const char *close_b = strchr(pp, ']');
                if (!close_b) break;
                pp = close_b + 1;
            } else {
                pp++;
            }
        }
    }

    /* 解析 training 收敛曲线 rewards_ma */
    G.rl_rewards_cnt = 0;
    const char *train_p = find_json_field(txt, NULL, "training");
    if (train_p && strncmp(train_p, "null", 4) != 0) {
        G.rl_conv_ep = parse_json_int_in(train_p, NULL, "convergence_episode", 0);
        G.rl_train_ms = parse_json_double_in(train_p, NULL, "train_elapsed_ms", 0.0);
        const char *rma = find_json_field(train_p, NULL, "rewards_ma");
        if (rma && *rma == '[') {
            const char *q = rma + 1;
            while (*q && *q != ']' && G.rl_rewards_cnt < 2048) {
                while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
                if (*q == ']' || *q == '\0') break;
                char *endp = NULL;
                double v = strtod(q, &endp);
                if (endp == q) break;
                G.rl_rewards_ma[G.rl_rewards_cnt++] = v;
                q = endp;
            }
        }
    }

    /* 解析 rl_overlay (v_heatmap & policy_actions & q_grid) */
    G.rl_has_overlay = false;
    const char *ov_p = find_json_field(txt, NULL, "rl_overlay");
    if (ov_p && strncmp(ov_p, "null", 4) != 0) {
        const char *vh = find_json_field(ov_p, NULL, "v_heatmap");
        if (vh && *vh == '[') {
            const char *q = vh + 1;
            for (int r = 0; r < G.maze.height; ++r) {
                q = strchr(q, '[');
                if (!q) break;
                q++;
                for (int c = 0; c < G.maze.width; ++c) {
                    while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
                    char *endp = NULL;
                    G.rl_v_heat[r][c] = strtod(q, &endp);
                    if (endp == q) break;
                    q = endp;
                }
            }
            G.rl_has_overlay = true;
        }

        const char *pa = find_json_field(ov_p, NULL, "policy_actions");
        if (pa && *pa == '[') {
            const char *q = pa + 1;
            for (int r = 0; r < G.maze.height; ++r) {
                q = strchr(q, '[');
                if (!q) break;
                q++;
                for (int c = 0; c < G.maze.width; ++c) {
                    while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
                    char *endp = NULL;
                    G.rl_policy_dir[r][c] = (int)strtol(q, &endp, 10);
                    if (endp == q) break;
                    q = endp;
                }
            }
        }

        const char *qg = find_json_field(ov_p, NULL, "q_grid");
        if (qg && *qg == '[') {
            const char *q = qg + 1;
            for (int r = 0; r < G.maze.height; ++r) {
                q = strchr(q, '[');
                if (!q) break;
                q++;
                for (int c = 0; c < G.maze.width; ++c) {
                    q = strchr(q, '[');
                    if (!q) break;
                    q++;
                    for (int a = 0; a < 4; ++a) {
                        while (*q && (isspace((unsigned char)*q) || *q == ',')) q++;
                        char *endp = NULL;
                        G.rl_q_grid[r][c][a] = strtod(q, &endp);
                        if (endp == q) break;
                        q = endp;
                    }
                    q = strchr(q, ']');
                    if (!q) break;
                    q++;
                }
            }
        }
    }

    free(txt);
    return true;
}

static DWORD WINAPI rl_worker_thread(LPVOID param) {
    (void)param;
    char dir1[1024], dir2[1024], map_f[1024], out_f[1024];
    snprintf(dir1, sizeof(dir1), "%s/datas", G.project_root);
    snprintf(dir2, sizeof(dir2), "%s/datas/runtime", G.project_root);
    _mkdir(dir1);
    _mkdir(dir2);

    snprintf(map_f, sizeof(map_f), "%s/datas/runtime/active_maze.txt", G.project_root);
    snprintf(out_f, sizeof(out_f), "%s/datas/runtime/rl_result.json", G.project_root);
    maze_save_file(&G.maze, map_f, NULL, 0);
    remove(out_f);

    char args[3072];
    snprintf(args, sizeof(args),
             "\"%s/code/rl/rl_runner.py\" --map \"%s\" --out \"%s\" --mode %s "
             "--episodes %d --alpha %.4f --gamma %.4f --seed %d",
             G.project_root, map_f, out_f,
             (G.rl_mode == 0 ? "q_learning" : "sarsa"),
             G.rl_episodes, G.rl_alpha, G.rl_gamma, G.rl_seed);

    int rc = run_python_script_silent(args);
    PostMessageW(G.hwnd, WM_RL_SOLVE_DONE, (WPARAM)rc, 0);
    return 0;
}

static DWORD WINAPI batch_exp_worker_thread(LPVOID param) {
    int mode = (int)(INT_PTR)param; /* 0: all, 1: c_only, 2: rl_only */
    char msg[256] = "";
    if (mode == 0 || mode == 1) {
        run_c_benchmark_suite(G.project_root, msg, sizeof(msg));
    }
    int py_rc = -1;
    if (mode == 0 || mode == 2) {
        char args[2048];
        snprintf(args, sizeof(args), "\"%s/code/experiments/run_experiments.py\" --scope %s",
                 G.project_root, (mode == 2 ? "rl_only" : "all"));
        py_rc = run_python_script_silent(args);
    }
    snprintf(G.exp_banner, sizeof(G.exp_banner),
             "✓ 实验运行完成！%s %s",
             msg, (py_rc == 0 ? "（Python RL 同图对比与消融数据已同步更新至 datas/）" : ""));
    PostMessageW(G.hwnd, WM_BATCH_EXP_DONE, 0, 0);
    return 0;
}

/* ============================================================================
 * 8. 四个主界面视图渲染器（总控大厅 / 探路展厅 / 实验控制台 / 总实验报告）
 * ============================================================================ */

/* 顶部全局导航栏 */
static void paint_topbar(HDC hdc, int W) {
    const ThemePalette *T = theme();
    RECT bar = { 0, 0, W, 58 };
    fill_solid(hdc, bar, T->bg_topbar);
    RECT line = { 0, 57, W, 58 };
    fill_solid(hdc, line, T->border_subtle);

    /* 左侧极简品牌标识 */
    RECT icon_rc = { 22, 12, 54, 44 };
    draw_round_box(hdc, icon_rc, 9, T->accent_indigo, T->accent_indigo, 1);
    draw_text_utf8(hdc, "M", icon_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_h3, RGB(255,255,255));
    register_hotspot(CMD_NAV_HUB, icon_rc, true);

    RECT title_rc = { 64, 10, 320, 31 };
    draw_text_utf8(hdc, "MazeLab Studio", title_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_h3, T->text_primary);
    RECT sub_rc = { 64, 31, 320, 48 };
    draw_text_utf8(hdc, "C11 Core Engine · Python RL", sub_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_muted);

    /* 中央四大视图极简分段胶囊导航 */
    int item_w = 112;
    int item_gap = 6;
    int nav_w = item_w * 4 + item_gap * 3 + 12;
    int nav_x = (W - nav_w) / 2;
    if (nav_x < 330) nav_x = 330;

    RECT nav_shell = { nav_x, 11, nav_x + nav_w, 47 };
    draw_round_box(hdc, nav_shell, 18, T->bg_input, T->border_subtle, 1);

    const char *nav_labels[4] = { "总控大厅", "算法舞台", "实验中心", "实验报告" };
    int nav_cmds[4] = { CMD_NAV_HUB, CMD_NAV_ARENA, CMD_NAV_EXP, CMD_NAV_REPORT };
    for (int i = 0; i < 4; ++i) {
        RECT nrc = { nav_x + 6 + i * (item_w + item_gap), 15,
                     nav_x + 6 + i * (item_w + item_gap) + item_w, 43 };
        draw_ui_button(hdc, nav_cmds[i], nrc, nav_labels[i], BTN_STYLE_NAV_PILL, (int)G.view == i, true);
    }

    /* 右侧就绪状态徽章与主题切换 */
    int ready_cnt = 0;
    for (int i = 0; i < 2; ++i) if (G.gen_impl[i]) ready_cnt++;
    for (int i = 0; i < 3; ++i) if (G.sol_impl[i]) ready_cnt++;

    char ready_str[64];
    snprintf(ready_str, sizeof(ready_str), "  %d / 5 就绪", ready_cnt);
    RECT badge_rc = { W - 262, 15, W - 156, 43 };
    COLORREF st_col = (ready_cnt == 5) ? T->accent_emerald : T->accent_amber;
    draw_round_box(hdc, badge_rc, 14, T->bg_card_alt, T->border_subtle, 1);
    draw_accent_dot(hdc, badge_rc.left + 16, (badge_rc.top + badge_rc.bottom) / 2, 4, st_col, st_col);
    draw_text_utf8(hdc, ready_str, (RECT){ badge_rc.left + 20, badge_rc.top, badge_rc.right - 8, badge_rc.bottom },
                   DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_small, st_col);

    RECT sync_rc = { W - 148, 14, W - 88, 44 };
    draw_ui_button(hdc, CMD_REFRESH_STATUS, sync_rc, "↻ 刷新", BTN_STYLE_CARD_GHOST, false, true);

    RECT theme_rc = { W - 80, 14, W - 20, 44 };
    draw_ui_button(hdc, CMD_TOGGLE_THEME, theme_rc, G.dark_mode ? "浅色" : "暗夜", BTN_STYLE_CARD_GHOST, false, true);
}

/* 视图 1：总控大厅 (极简 2x2 工作室门户) */
static void paint_view_hub(HDC hdc, int W, int H) {
    const ThemePalette *T = theme();
    int pad = 28;
    int content_w = W - pad * 2;

    /* 1. 顶部主横幅卡片 */
    RECT hero = { pad, 76, W - pad, 234 };
    draw_round_box(hdc, hero, 14, T->bg_card, T->border_subtle, 1);
    fill_solid(hdc, (RECT){ hero.left + 1, hero.top + 14, hero.left + 4, hero.bottom - 14 }, T->accent_indigo);

    draw_pill_tag(hdc, hero.left + 26, hero.top + 18,
                  "ZJU C PROGRAMMING · MAZELAB STUDIO",
                  blend_rgb(T->bg_card, T->accent_indigo, 0.16), T->accent_indigo, NULL);

    RECT ht = { hero.left + 26, hero.top + 48, hero.right - 356, hero.top + 82 };
    draw_text_utf8(hdc, "迷宫生成与多策略智能寻路工作台", ht, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_hero, T->text_primary);

    RECT hd = { hero.left + 26, hero.top + 86, hero.right - 356, hero.top + 112 };
    draw_text_utf8(hdc, "纯 C11 原生驱动随机回溯、随机化 Prim、BFS 与 DFS；无缝桥接 Python 强化学习（Q-Learning / SARSA）在线训练与热力图可视化。",
                   hd, DT_LEFT | DT_WORDBREAK, G.font_body, T->text_secondary);

    RECT cta1 = { hero.left + 26, hero.bottom - 46, hero.left + 196, hero.bottom - 14 };
    RECT cta2 = { hero.left + 208, hero.bottom - 46, hero.left + 364, hero.bottom - 14 };
    RECT cta3 = { hero.left + 376, hero.bottom - 46, hero.left + 532, hero.bottom - 14 };
    draw_ui_button(hdc, CMD_NAV_ARENA, cta1, "▶ 进入算法舞台", BTN_STYLE_PRIMARY, false, true);
    draw_ui_button(hdc, CMD_NAV_EXP, cta2, "批量实验中心", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_NAV_REPORT, cta3, "查阅实验报告", BTN_STYLE_CARD_GHOST, false, true);

    /* 右侧实时遥测卡片 */
    int stat_x = hero.right - 324;
    RECT st_box = { stat_x, hero.top + 18, hero.right - 22, hero.bottom - 18 };
    draw_round_box(hdc, st_box, 10, T->bg_card_alt, T->border_subtle, 1);

    char line1[320], line2[128], line3[128];
    snprintf(line1, sizeof(line1), "当前地图 · %s", G.active_map_label);
    snprintf(line2, sizeof(line2), "网格尺寸 · %d × %d（可通行 %d 格）", G.maze.height, G.maze.width, G.topo.walkable_cells);
    int c_done = (G.gen_impl[0]?1:0)+(G.gen_impl[1]?1:0)+(G.sol_impl[0]?1:0)+(G.sol_impl[1]?1:0);
    snprintf(line3, sizeof(line3), "核心引擎 · C %d/4  |  Python RL %s", c_done, G.sol_impl[2] ? "就绪" : "待补充");

    RECT sl1 = { st_box.left + 16, st_box.top + 16, st_box.right - 14, st_box.top + 40 };
    RECT sl2 = { st_box.left + 16, st_box.top + 48, st_box.right - 14, st_box.top + 72 };
    RECT sl3 = { st_box.left + 16, st_box.top + 80, st_box.right - 14, st_box.top + 104 };
    draw_text_utf8(hdc, line1, sl1, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_bold, T->text_primary);
    draw_text_utf8(hdc, line2, sl2, DT_LEFT | DT_SINGLELINE, G.font_small, T->text_secondary);
    draw_text_utf8(hdc, line3, sl3, DT_LEFT | DT_SINGLELINE, G.font_small, T->accent_emerald);

    /* 2. 四大核心功能 2×2 平衡卡片矩阵 */
    RECT sec_t = { pad, 250, W - pad, 276 };
    draw_text_utf8(hdc, "核心模块入口", sec_t, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_h3, T->text_primary);
    draw_text_utf8(hdc, "点击任意卡片直达交互式单步舞台或迷宫工坊",
                   (RECT){ pad + 110, 250, W - pad, 276 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_muted);

    const struct {
        const char *tag;
        const char *title;
        const char *desc;
        const char *meta;
        const char *btn;
        int cmd;
        bool ready;
        COLORREF accent;
        bool is_rl;
    } cards[4] = {
        { "C11 · 基础必做", "BFS 广度优先搜索",
          "采用循环队列按层向外波纹扩展，严格按上、右、下、左顺序考察四邻接格子，在等权迷宫上保证返回最短路径。",
          "数据结构：FIFO 队列  ·  最优性：保证最短路",
          "进入 BFS 探路舞台 →", CMD_JUMP_ALGO_BASE + 0, G.sol_impl[0], T->accent_indigo, false },
        { "C11 · 基础必做", "DFS 深度优先搜索",
          "使用保存 (r, c, next_dir) 的显式帧栈精确模拟递归回溯，直观呈现单路深入、死胡同退回与有环绕行特征。",
          "数据结构：显式帧栈  ·  特征：深度探索与回溯",
          "进入 DFS 探路舞台 →", CMD_JUMP_ALGO_BASE + 1, G.sol_impl[1], T->accent_cyan, false },
        { "Python · 自主拓展", "强化学习智能体 (RL)",
          "支持 Q-Learning 与 SARSA 在线交互训练，实时绘制平滑奖励收敛曲线，并叠加 V(s) 状态价值热力图与策略箭头场。",
          "交互接口：code/rl/rl_agent.py  ·  可视化：热力图 + Q 值探针",
          "进入 RL 训练实验室 →", CMD_JUMP_ALGO_BASE + 2, G.sol_impl[2], T->accent_violet, true },
        { "C11 · 迷宫生成", "迷宫生成与拓扑体检工坊",
          "支持随机回溯与随机化 Prim（前沿边）生成 2×2 ~ 50×50 迷宫，实时检验连通无环树性质（E = V - 1）与死胡同数。",
          "文件读写：.txt 导入 / 保存  ·  同种子 100% 可复现",
          "打开迷宫生成工坊 →", CMD_NAV_ARENA, G.gen_impl[0] && G.gen_impl[1], T->accent_emerald, false }
    };

    int gap = 18;
    int cw = (content_w - gap) / 2;
    int top_y = 286;
    int avail_h = H - top_y - 108;
    int ch = (avail_h - gap) / 2;
    if (ch < 150) ch = 150;

    for (int i = 0; i < 4; ++i) {
        int r = i / 2, c = i % 2;
        int x = pad + c * (cw + gap);
        int y = top_y + r * (ch + gap);
        RECT crc = { x, y, x + cw, y + ch };

        draw_round_box(hdc, crc, 13, T->bg_card, T->border_subtle, 1);
        fill_solid(hdc, (RECT){ crc.left + 18, crc.top + 1, crc.left + 84, crc.top + 4 }, cards[i].accent);

        draw_pill_tag(hdc, x + 20, y + 16, cards[i].tag, blend_rgb(T->bg_card, cards[i].accent, 0.16), cards[i].accent, NULL);

        const char *st_txt = cards[i].ready ? "✓ 就绪" : "待补充";
        COLORREF st_col = cards[i].ready ? T->accent_emerald : T->accent_amber;
        draw_pill_tag(hdc, crc.right - 84, y + 16, st_txt, blend_rgb(T->bg_card, st_col, 0.16), st_col, NULL);

        RECT ct = { x + 20, y + 48, crc.right - 20, y + 74 };
        draw_text_utf8(hdc, cards[i].title, ct, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_h2, T->text_primary);

        RECT cd = { x + 20, y + 78, crc.right - 20, crc.bottom - 68 };
        draw_text_utf8(hdc, cards[i].desc, cd, DT_LEFT | DT_WORDBREAK, G.font_body, T->text_secondary);

        RECT cm = { x + 20, crc.bottom - 64, crc.right - 20, crc.bottom - 46 };
        draw_text_utf8(hdc, cards[i].meta, cm, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_small, T->text_muted);

        RECT cb = { x + 20, crc.bottom - 40, crc.right - 20, crc.bottom - 12 };
        draw_ui_button(hdc, cards[i].cmd, cb, cards[i].btn,
                       cards[i].is_rl ? BTN_STYLE_VIOLET : BTN_STYLE_CARD_GHOST, false, true);
    }

    /* 3. 底部双横幅：实验中心与总报告入口 */
    int bot_y = top_y + ch * 2 + gap + 16;
    if (bot_y + 72 < H - 12) {
        int bw = (content_w - gap) / 2;
        RECT b1 = { pad, bot_y, pad + bw, H - 18 };
        RECT b2 = { pad + bw + gap, bot_y, W - pad, H - 18 };
        draw_round_box(hdc, b1, 12, T->bg_card, T->border_subtle, 1);
        draw_round_box(hdc, b2, 12, T->bg_card, T->border_subtle, 1);
        fill_solid(hdc, (RECT){ b1.left + 1, b1.top + 12, b1.left + 4, b1.bottom - 12 }, T->accent_cyan);
        fill_solid(hdc, (RECT){ b2.left + 1, b2.top + 12, b2.left + 4, b2.bottom - 12 }, T->accent_indigo);

        RECT b1t = { b1.left + 20, b1.top + 12, b1.right - 166, b1.bottom - 12 };
        draw_text_utf8(hdc, "12 图标准对比实验 & RL 超参消融中心\n同文件对比 BFS / DFS / Python RL，一键生成数据表",
                       b1t, DT_LEFT | DT_WORDBREAK, G.font_small, T->text_secondary);
        RECT b1btn = { b1.right - 154, (b1.top + b1.bottom)/2 - 16, b1.right - 18, (b1.top + b1.bottom)/2 + 16 };
        draw_ui_button(hdc, CMD_NAV_EXP, b1btn, "进入实验中心 →", BTN_STYLE_CARD_GHOST, false, true);

        RECT b2t = { b2.left + 20, b2.top + 12, b2.right - 166, b2.bottom - 12 };
        draw_text_utf8(hdc, "总实验报告与实测数据展示中心\n内置渲染《实验报告.md》、章节导航与最新实验明细表",
                       b2t, DT_LEFT | DT_WORDBREAK, G.font_small, T->text_secondary);
        RECT b2btn = { b2.right - 154, (b2.top + b2.bottom)/2 - 16, b2.right - 18, (b2.top + b2.bottom)/2 + 16 };
        draw_ui_button(hdc, CMD_NAV_REPORT, b2btn, "查看实验报告 →", BTN_STYLE_PRIMARY, false, true);
    }
}

/* 辅助绘制迷宫网格、前沿、扩展波纹、最终路径与 RL Q 值热力图/箭头场 */
static void paint_maze_stage_canvas(HDC hdc, RECT stage_rc) {
    const ThemePalette *T = theme();
    draw_round_box(hdc, stage_rc, 12, T->maze_canvas_bg, T->border_subtle, 1);
    G.maze_canvas_rc = stage_rc;

    int H = G.maze.height;
    int W = G.maze.width;
    if (H < 3 || W < 3) return;

    int avail_w = (stage_rc.right - stage_rc.left) - 24;
    int avail_h = (stage_rc.bottom - stage_rc.top) - 24;
    int cs = avail_w / W;
    if (avail_h / H < cs) cs = avail_h / H;
    if (cs < 3) cs = 3;

    int total_w = cs * W;
    int total_h = cs * H;
    int ox = stage_rc.left + ((stage_rc.right - stage_rc.left) - total_w) / 2;
    int oy = stage_rc.top + ((stage_rc.bottom - stage_rc.top) - total_h) / 2;

    G.cell_px = cs;
    G.grid_ox = ox;
    G.grid_oy = oy;

    HBRUSH br_wall = CreateSolidBrush(T->maze_wall);
    HBRUSH br_wall_hi = CreateSolidBrush(T->maze_wall_hi);
    HBRUSH br_road = CreateSolidBrush(T->maze_road);
    HPEN pen_grid = CreatePen(PS_SOLID, 1, T->maze_grid);

    /* 1. 绘制底层墙体与道路 */
    for (int r = 0; r < H; ++r) {
        for (int c = 0; c < W; ++c) {
            RECT cell = { ox + c * cs, oy + r * cs, ox + (c + 1) * cs, oy + (r + 1) * cs };
            if (G.maze.grid[r][c] == CELL_WALL) {
                FillRect(hdc, &cell, br_wall);
                if (cs >= 10) {
                    RECT bevel = { cell.left + 1, cell.top + 1, cell.right - 1, cell.top + (cs >= 18 ? 3 : 2) };
                    FillRect(hdc, &bevel, br_wall_hi);
                }
            } else {
                FillRect(hdc, &cell, br_road);
                if (cs >= 9) {
                    HGDIOBJ op = SelectObject(hdc, pen_grid);
                    HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                    Rectangle(hdc, cell.left, cell.top, cell.right, cell.bottom);
                    SelectObject(hdc, op);
                    SelectObject(hdc, ob);
                }
            }
        }
    }

    /* 2. RL 状态价值 V(s) 热力图叠加层 */
    bool draw_heat = (G.solver_tab == ARENA_SOLVER_RL) && G.rl_has_overlay && G.rl_show_heat;
    if (draw_heat) {
        for (int r = 0; r < H; ++r) {
            for (int c = 0; c < W; ++c) {
                double v = G.rl_v_heat[r][c];
                if (v >= 0.0 && G.maze.grid[r][c] != CELL_WALL) {
                    COLORREF hc = (v < 0.5)
                        ? blend_rgb(RGB(14, 116, 144), RGB(16, 185, 129), v * 2.0)
                        : blend_rgb(RGB(16, 185, 129), RGB(245, 158, 11), (v - 0.5) * 2.0);
                    hc = blend_rgb(T->maze_road, hc, 0.55);
                    RECT cell = { ox + c * cs + 1, oy + r * cs + 1, ox + (c + 1) * cs - 1, oy + (r + 1) * cs - 1 };
                    fill_solid(hdc, cell, hc);
                }
            }
        }
    }

    /* 3. 搜索单步轨迹叠加：候选前沿 + 已扩展波纹 + 当前焦点格 + 最终路径 */
    if (G.trace && G.current_step > 0 && G.trace->step_count > 0) {
        int limit = G.current_step;
        if (limit > G.trace->step_count) limit = G.trace->step_count;

        static int exp_idx[GRID_BUF_SIZE][GRID_BUF_SIZE];
        static bool in_front[GRID_BUF_SIZE][GRID_BUF_SIZE];
        for (int r = 0; r < H; ++r) {
            for (int c = 0; c < W; ++c) {
                exp_idx[r][c] = -1;
                in_front[r][c] = false;
            }
        }

        for (int i = 0; i < limit; ++i) {
            TraceStep *st = &G.trace->steps[i];
            exp_idx[st->cell.r][st->cell.c] = i;
            in_front[st->cell.r][st->cell.c] = false;
            for (int j = 0; j < st->discovered_count; ++j) {
                int dr = st->discovered[j].r, dc = st->discovered[j].c;
                if (exp_idx[dr][dc] < 0) in_front[dr][dc] = true;
            }
        }

        /* 绘制青色前沿格 */
        COLORREF front_fill = blend_rgb(T->maze_road, T->accent_cyan, 0.36);
        for (int r = 0; r < H; ++r) {
            for (int c = 0; c < W; ++c) {
                if (in_front[r][c]) {
                    RECT cell = { ox + c * cs + 1, oy + r * cs + 1, ox + (c + 1) * cs - 1, oy + (r + 1) * cs - 1 };
                    draw_round_box(hdc, cell, 3, front_fill, T->accent_cyan, 1);
                }
            }
        }

        /* 绘制靛蓝->紫罗兰渐变已扩展格 */
        int denom = (limit > 1) ? (limit - 1) : 1;
        for (int r = 0; r < H; ++r) {
            for (int c = 0; c < W; ++c) {
                if (exp_idx[r][c] >= 0) {
                    double ratio = (double)exp_idx[r][c] / (double)denom;
                    COLORREF wave = blend_rgb(T->accent_indigo, T->accent_violet, ratio);
                    COLORREF base = draw_heat ? blend_rgb(T->maze_road, wave, 0.35)
                                              : blend_rgb(T->maze_road, wave, 0.62);
                    int p = (cs >= 8) ? 1 : 0;
                    RECT cell = { ox + c * cs + p, oy + r * cs + p, ox + (c + 1) * cs - p, oy + (r + 1) * cs - p };
                    fill_solid(hdc, cell, base);
                }
            }
        }

        /* 仅当到达最后一步且寻路成功时，绘制最终路径光轨 */
        if (limit == G.trace->step_count && G.trace->status == SEARCH_FOUND && G.trace->path_count > 0) {
            COLORREF pfill = blend_rgb(T->maze_road, T->accent_emerald, 0.45);
            for (int i = 0; i < G.trace->path_count; ++i) {
                int pr = G.trace->path[i].r, pc = G.trace->path[i].c;
                RECT cell = { ox + pc * cs + 1, oy + pr * cs + 1, ox + (pc + 1) * cs - 1, oy + (pr + 1) * cs - 1 };
                fill_solid(hdc, cell, pfill);
            }

            int pw = cs / 4;
            if (pw < 2) pw = 2;
            HPEN path_pen = CreatePen(PS_SOLID, pw, RGB(52, 211, 153));
            HGDIOBJ old_p = SelectObject(hdc, path_pen);
            for (int i = 0; i < G.trace->path_count; ++i) {
                int cx = ox + G.trace->path[i].c * cs + cs / 2;
                int cy = oy + G.trace->path[i].r * cs + cs / 2;
                if (i == 0) MoveToEx(hdc, cx, cy, NULL);
                else LineTo(hdc, cx, cy);
            }
            SelectObject(hdc, old_p);
            DeleteObject(path_pen);
        }

        /* 高亮当前单步焦点格（琥珀金框） */
        Point cur = G.trace->steps[limit - 1].cell;
        RECT ac = { ox + cur.c * cs + 1, oy + cur.r * cs + 1, ox + (cur.c + 1) * cs - 1, oy + (cur.r + 1) * cs - 1 };
        draw_round_box(hdc, ac, 4, blend_rgb(T->maze_road, T->accent_amber, 0.55), RGB(251, 191, 36), 2);
    }

    /* 4. RL 策略方向箭头叠加层 (↑ → ↓ ←) */
    if (G.solver_tab == ARENA_SOLVER_RL && G.rl_has_overlay && G.rl_show_arrows && cs >= 14) {
        const char *arrows[4] = { "↑", "→", "↓", "←" };
        for (int r = 0; r < H; ++r) {
            for (int c = 0; c < W; ++c) {
                if ((r == G.maze.start_r && c == G.maze.start_c) ||
                    (r == G.maze.target_r && c == G.maze.target_c)) continue;
                int act = G.rl_policy_dir[r][c];
                if (act >= 0 && act < 4 && G.maze.grid[r][c] != CELL_WALL) {
                    RECT cell = { ox + c * cs, oy + r * cs, ox + (c + 1) * cs, oy + (r + 1) * cs };
                    draw_text_utf8(hdc, arrows[act], cell, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                                   G.font_small, T->text_primary);
                }
            }
        }
    }

    /* 5. 顶层醒目绘制起点 S 与终点 T */
    int pad_ep = (cs >= 12) ? 2 : 0;
    RECT s_rc = { ox + G.maze.start_c * cs + pad_ep, oy + G.maze.start_r * cs + pad_ep,
                  ox + (G.maze.start_c + 1) * cs - pad_ep, oy + (G.maze.start_r + 1) * cs - pad_ep };
    RECT t_rc = { ox + G.maze.target_c * cs + pad_ep, oy + G.maze.target_r * cs + pad_ep,
                  ox + (G.maze.target_c + 1) * cs - pad_ep, oy + (G.maze.target_r + 1) * cs - pad_ep };
    draw_round_box(hdc, s_rc, 5, T->accent_emerald, RGB(255,255,255), cs >= 14 ? 1 : 0);
    draw_round_box(hdc, t_rc, 5, T->accent_rose, RGB(255,255,255), cs >= 14 ? 1 : 0);
    if (cs >= 11) {
        draw_text_utf8(hdc, "S", s_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_bold, RGB(255,255,255));
        draw_text_utf8(hdc, "T", t_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_bold, RGB(255,255,255));
    }

    DeleteObject(br_wall);
    DeleteObject(br_wall_hi);
    DeleteObject(br_road);
    DeleteObject(pen_grid);
}

/* 绘制 RL 奖励收敛折线迷你图 */
static void paint_line_chart_box(HDC hdc, RECT rc, const double *vals, int n, COLORREF line_col, const char *empty_hint) {
    const ThemePalette *T = theme();
    draw_round_box(hdc, rc, 8, T->bg_input, T->border_subtle, 1);
    if (!vals || n < 2) {
        draw_text_utf8(hdc, empty_hint, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_muted);
        return;
    }

    double min_v = vals[0], max_v = vals[0];
    for (int i = 1; i < n; ++i) {
        if (vals[i] < min_v) min_v = vals[i];
        if (vals[i] > max_v) max_v = vals[i];
    }
    if (fabs(max_v - min_v) < 1e-6) { max_v += 1.0; min_v -= 1.0; }

    int pl = rc.left + 44, pr = rc.right - 10, pt = rc.top + 12, pb = rc.bottom - 14;
    int pw = pr - pl, ph = pb - pt;
    if (pw < 20 || ph < 20) return;

    HPEN grid_p = CreatePen(PS_DOT, 1, T->border_subtle);
    HGDIOBJ op = SelectObject(hdc, grid_p);
    MoveToEx(hdc, pl, pt, NULL); LineTo(hdc, pr, pt);
    MoveToEx(hdc, pl, (pt + pb)/2, NULL); LineTo(hdc, pr, (pt + pb)/2);
    MoveToEx(hdc, pl, pb, NULL); LineTo(hdc, pr, pb);
    SelectObject(hdc, op);
    DeleteObject(grid_p);

    char lbl_top[32], lbl_bot[32];
    snprintf(lbl_top, sizeof(lbl_top), "%.0f", max_v);
    snprintf(lbl_bot, sizeof(lbl_bot), "%.0f", min_v);
    RECT rt = { rc.left + 4, pt - 6, pl - 4, pt + 12 };
    RECT rb = { rc.left + 4, pb - 8, pl - 4, pb + 10 };
    draw_text_utf8(hdc, lbl_top, rt, DT_RIGHT | DT_SINGLELINE, G.font_small, T->text_muted);
    draw_text_utf8(hdc, lbl_bot, rb, DT_RIGHT | DT_SINGLELINE, G.font_small, T->text_muted);

    HPEN lp = CreatePen(PS_SOLID, 2, line_col);
    op = SelectObject(hdc, lp);
    for (int i = 0; i < n; ++i) {
        int x = pl + (int)((double)i / (double)(n - 1) * pw);
        int y = pt + (int)((max_v - vals[i]) / (max_v - min_v) * ph);
        if (i == 0) MoveToEx(hdc, x, y, NULL);
        else LineTo(hdc, x, y);
    }
    SelectObject(hdc, op);
    DeleteObject(lp);
}

/* 视图 2：算法探路展厅 (3 栏交互舞台) */
static void paint_view_arena(HDC hdc, int W, int H) {
    const ThemePalette *T = theme();
    int pad = 16;
    int left_w = 296;
    int right_w = 330;
    int top_y = 74;
    int bot_y = H - 14;

    RECT left_rc  = { pad, top_y, pad + left_w, bot_y };
    RECT right_rc = { W - pad - right_w, top_y, W - pad, bot_y };
    RECT mid_rc   = { left_rc.right + 14, top_y, right_rc.left - 14, bot_y };

    /* ---------------- 左栏：迷宫生成、文件加载保存与拓扑体检 ---------------- */
    draw_round_box(hdc, left_rc, 14, T->bg_card, T->border_subtle, 1);
    int lx = left_rc.left + 14, rx = left_rc.right - 14, y = left_rc.top + 14;

    RECT t1 = { lx, y, rx, y + 22 };
    draw_text_utf8(hdc, "迷宫生成设置 (C11)", t1, DT_LEFT | DT_SINGLELINE, G.font_h3, T->text_primary);
    y += 28;

    const char *gen_names[2] = { "随机回溯", "随机化 Prim" };
    int gw = (rx - lx - 6) / 2;
    for (int i = 0; i < 2; ++i) {
        RECT grc = { lx + i * (gw + 6), y, lx + i * (gw + 6) + gw, y + 28 };
        draw_ui_button(hdc, CMD_GEN_ALGO_BASE + i, grc, gen_names[i], BTN_STYLE_TAB, (int)G.gen_algo == i, true);
    }
    y += 36;

    /* 房间行 R / 列 C / 种子 Seed 步进器 */
    char buf[96];
    snprintf(buf, sizeof(buf), "房间行 R = %d", G.gen_rows);
    RECT rl_rc = { lx, y, lx + 112, y + 26 };
    draw_text_utf8(hdc, buf, rl_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_body, T->text_secondary);
    draw_ui_button(hdc, CMD_GEN_R_M5, (RECT){ rx - 148, y, rx - 114, y + 26 }, "-5", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_R_M1, (RECT){ rx - 110, y, rx - 78,  y + 26 }, "-1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_R_P1, (RECT){ rx - 74,  y, rx - 40,  y + 26 }, "+1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_R_P5, (RECT){ rx - 36,  y, rx,       y + 26 }, "+5", BTN_STYLE_CARD_GHOST, false, true);
    y += 32;

    snprintf(buf, sizeof(buf), "房间列 C = %d", G.gen_cols);
    RECT cl_rc = { lx, y, lx + 112, y + 26 };
    draw_text_utf8(hdc, buf, cl_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_body, T->text_secondary);
    draw_ui_button(hdc, CMD_GEN_C_M5, (RECT){ rx - 148, y, rx - 114, y + 26 }, "-5", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_C_M1, (RECT){ rx - 110, y, rx - 78,  y + 26 }, "-1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_C_P1, (RECT){ rx - 74,  y, rx - 40,  y + 26 }, "+1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_C_P5, (RECT){ rx - 36,  y, rx,       y + 26 }, "+5", BTN_STYLE_CARD_GHOST, false, true);
    y += 32;

    snprintf(buf, sizeof(buf), "随机种子 = %d", G.gen_seed);
    RECT sl_rc = { lx, y, lx + 122, y + 26 };
    draw_text_utf8(hdc, buf, sl_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_body, T->text_secondary);
    draw_ui_button(hdc, CMD_GEN_SEED_M1,  (RECT){ rx - 134, y, rx - 100, y + 26 }, "-1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_SEED_P1,  (RECT){ rx - 96,  y, rx - 62,  y + 26 }, "+1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_SEED_RND, (RECT){ rx - 58,  y, rx,       y + 26 }, "随机", BTN_STYLE_CARD_GHOST, false, true);
    y += 32;

    int hw = (rx - lx - 6) / 2;
    draw_ui_button(hdc, CMD_GEN_PRESET_10, (RECT){ lx, y, lx + hw, y + 26 }, "10×10 · 种子 1", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_GEN_PRESET_20, (RECT){ lx + hw + 6, y, rx, y + 26 }, "20×20 · 种子 1", BTN_STYLE_CARD_GHOST, false, true);
    y += 32;

    draw_ui_button(hdc, CMD_DO_GENERATE, (RECT){ lx, y, rx, y + 34 }, "生成并显示迷宫", BTN_STYLE_PRIMARY, false, true);
    y += 44;

    fill_solid(hdc, (RECT){ lx, y, rx, y + 1 }, T->border_subtle);
    y += 10;

    /* 地图加载与保存模块 */
    draw_text_utf8(hdc, "地图加载与保存 (.txt)", (RECT){ lx, y, rx, y + 22 }, DT_LEFT | DT_SINGLELINE, G.font_h3, T->text_primary);
    y += 26;

    draw_ui_button(hdc, CMD_LOAD_PRESET_LOOP,    (RECT){ lx, y, lx + hw, y + 27 }, "5×7 官方有环", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_LOAD_PRESET_UNREACH, (RECT){ lx + hw + 6, y, rx, y + 27 }, "5×5 官方不可达", BTN_STYLE_CARD_GHOST, false, true);
    y += 32;
    draw_ui_button(hdc, CMD_LOAD_PRESET_TREE15,  (RECT){ lx, y, lx + hw, y + 27 }, "15×15 无环示范", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_LOAD_PRESET_BRAID11, (RECT){ lx + hw + 6, y, rx, y + 27 }, "11×11 多环示范", BTN_STYLE_CARD_GHOST, false, true);
    y += 33;

    draw_ui_button(hdc, CMD_OPEN_FILE_DIALOG, (RECT){ lx, y, rx, y + 30 }, "打开本地 .txt 地图...", BTN_STYLE_CARD_GHOST, false, true);
    y += 35;
    draw_ui_button(hdc, CMD_SAVE_QUICK,       (RECT){ lx, y, lx + hw, y + 30 }, "快速保存", BTN_STYLE_CARD_GHOST, false, true);
    draw_ui_button(hdc, CMD_SAVE_FILE_DIALOG, (RECT){ lx + hw + 6, y, rx, y + 30 }, "另存为 .txt...", BTN_STYLE_CARD_GHOST, false, true);
    y += 40;

    fill_solid(hdc, (RECT){ lx, y, rx, y + 1 }, T->border_subtle);
    y += 10;

    /* 迷宫拓扑实时体检面板 */
    draw_text_utf8(hdc, "迷宫拓扑实时体检", (RECT){ lx, y, rx, y + 22 }, DT_LEFT | DT_SINGLELINE, G.font_h3, T->text_primary);
    y += 26;

    char kv[5][96];
    snprintf(kv[0], sizeof(kv[0]), "字符网格：%d × %d (可行走 %d 格)", G.maze.height, G.maze.width, G.topo.walkable_cells);
    if (G.topo.is_standard_room_grid) {
        snprintf(kv[1], sizeof(kv[1]), "逻辑房间：%d × %d (V = %d)", G.topo.room_rows, G.topo.room_cols, G.topo.total_rooms);
        snprintf(kv[2], sizeof(kv[2]), "打通通道：E = %d 条", G.topo.open_passages);
        snprintf(kv[3], sizeof(kv[3]), "拓扑性质：%s · %s",
                 G.topo.all_rooms_connected ? "全连通" : "非连通",
                 G.topo.is_acyclic_tree ? "✓ 无环树" : "含环/非树");
        snprintf(kv[4], sizeof(kv[4]), "逻辑死胡同：%d 个房间", G.topo.dead_end_rooms);
    } else {
        snprintf(kv[1], sizeof(kv[1]), "房间布局：自由导入字符图");
        snprintf(kv[2], sizeof(kv[2]), "起点终点：S(%d,%d) -> T(%d,%d)", G.maze.start_r, G.maze.start_c, G.maze.target_r, G.maze.target_c);
        snprintf(kv[3], sizeof(kv[3]), "拓扑性质：允许任意有环/不可达");
        snprintf(kv[4], sizeof(kv[4]), "死胡同数：仅标准房间图统计");
    }
    for (int i = 0; i < 5 && y + 24 <= left_rc.bottom - 8; ++i) {
        RECT krc = { lx, y, rx, y + 23 };
        draw_round_box(hdc, krc, 6, T->bg_card_alt, T->bg_card_alt, 0);
        RECT trc = { lx + 8, y, rx - 6, y + 23 };
        draw_text_utf8(hdc, kv[i], trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);
        y += 26;
    }

    /* ---------------- 中栏：算法选项卡 + 迷宫画布 + 图例 + 播放控制坞 ---------------- */
    RECT tab_bar = { mid_rc.left, mid_rc.top, mid_rc.right, mid_rc.top + 46 };
    draw_round_box(hdc, tab_bar, 12, T->bg_card, T->border_subtle, 1);

    const char *sol_tabs[3] = { "BFS 广度优先 (C)", "DFS 深度优先 (C)", "RL 强化学习 (Py)" };
    int tw = (tab_bar.right - tab_bar.left - 118 - 22) / 3;
    if (tw > 186) tw = 186;
    for (int i = 0; i < 3; ++i) {
        RECT trc = { tab_bar.left + 8 + i * (tw + 6), tab_bar.top + 8,
                     tab_bar.left + 8 + i * (tw + 6) + tw, tab_bar.bottom - 8 };
        draw_ui_button(hdc, CMD_SELECT_ALGO_BASE + i, trc, sol_tabs[i],
                       (i == 2 && G.solver_tab == ARENA_SOLVER_RL) ? BTN_STYLE_VIOLET : BTN_STYLE_TAB,
                       (int)G.solver_tab == i, true);
    }
    draw_ui_button(hdc, CMD_NAV_HUB,
                   (RECT){ tab_bar.right - 102, tab_bar.top + 8, tab_bar.right - 8, tab_bar.bottom - 8 },
                   "← 返回总览", BTN_STYLE_CARD_GHOST, false, true);

    /* 画布外框与顶部坐标悬停条 */
    RECT stage_card = { mid_rc.left, tab_bar.bottom + 10, mid_rc.right, bot_y - 102 };
    draw_round_box(hdc, stage_card, 14, T->bg_card, T->border_subtle, 1);

    char map_head[300];
    snprintf(map_head, sizeof(map_head), "当前地图：%s", G.active_map_label);
    draw_text_utf8(hdc, map_head,
                   (RECT){ stage_card.left + 14, stage_card.top + 8, (stage_card.left + stage_card.right)/2, stage_card.top + 30 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_bold, T->text_primary);

    char hover_str[256] = "鼠标悬停迷宫格子可查看 (行, 列) 坐标与 Q 值";
    if (G.hover_r >= 0 && G.hover_r < G.maze.height && G.hover_c >= 0 && G.hover_c < G.maze.width) {
        char ch = G.maze.grid[G.hover_r][G.hover_c];
        const char *cname = (ch == '#') ? "墙 #" : (ch == 'S') ? "起点 S" : (ch == 'T') ? "终点 T" : "道路 .";
        if (G.solver_tab == ARENA_SOLVER_RL && G.rl_has_overlay && ch != '#') {
            double *q = G.rl_q_grid[G.hover_r][G.hover_c];
            snprintf(hover_str, sizeof(hover_str), "坐标 (%d, %d) %s | Q[↑%.1f →%.1f ↓%.1f ←%.1f]",
                     G.hover_r, G.hover_c, cname, q[0], q[1], q[2], q[3]);
        } else {
            snprintf(hover_str, sizeof(hover_str), "坐标 (%d, %d) · %s", G.hover_r, G.hover_c, cname);
        }
    }
    draw_text_utf8(hdc, hover_str,
                   (RECT){ (stage_card.left + stage_card.right)/2 - 20, stage_card.top + 8, stage_card.right - 14, stage_card.top + 30 },
                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE, G.font_mono, T->text_secondary);

    /* 迷宫渲染区 */
    RECT canvas_rc = { stage_card.left + 12, stage_card.top + 34, stage_card.right - 12, stage_card.bottom - 36 };
    paint_maze_stage_canvas(hdc, canvas_rc);

    /* 图例条（任务书 2.1.1 规定必有） */
    const struct { COLORREF col; const char *name; } legends[8] = {
        { T->maze_wall, "墙(#)" },
        { T->maze_road, "道路(.)" },
        { T->accent_emerald, "起点(S)" },
        { T->accent_rose, "终点(T)" },
        { T->accent_cyan, "候选前沿" },
        { T->accent_indigo, "已扩展格" },
        { T->accent_amber, "当前单步格" },
        { RGB(52, 211, 153), "最终路径" }
    };
    int lg_total_w = 8 * 76;
    int lg_x = (stage_card.left + stage_card.right - lg_total_w) / 2;
    if (lg_x < stage_card.left + 12) lg_x = stage_card.left + 12;
    int lg_y = stage_card.bottom - 26;
    for (int i = 0; i < 8; ++i) {
        RECT sw = { lg_x, lg_y + 3, lg_x + 13, lg_y + 16 };
        draw_round_box(hdc, sw, 3, legends[i].col, T->border_subtle, 1);
        draw_text_utf8(hdc, legends[i].name, (RECT){ lg_x + 16, lg_y, lg_x + 76, lg_y + 19 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);
        lg_x += 76;
    }

    /* 底部播放与单步控制坞（开始/暂停、单步、直达、重置、进度拖拽、速度拖拽） */
    RECT dock = { mid_rc.left, stage_card.bottom + 10, mid_rc.right, bot_y };
    draw_round_box(hdc, dock, 12, T->bg_card, T->border_subtle, 1);

    int dx = dock.left + 12, dy = dock.top + 10;
    draw_ui_button(hdc, CMD_PLAY_PAUSE,   (RECT){ dx, dy, dx + 86, dy + 32 },
                   G.is_playing ? "⏸ 暂停" : "▶ 开始", BTN_STYLE_PRIMARY, false, !G.rl_busy);
    draw_ui_button(hdc, CMD_STEP_ONCE,    (RECT){ dx + 92, dy, dx + 174, dy + 32 },
                   "单步 →", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
    draw_ui_button(hdc, CMD_INSTANT_END,  (RECT){ dx + 180, dy, dx + 266, dy + 32 },
                   "直达结果", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
    draw_ui_button(hdc, CMD_RESET_SEARCH, (RECT){ dx + 272, dy, dx + 346, dy + 32 },
                   "↺ 重置", BTN_STYLE_DANGER, false, !G.rl_busy);

    draw_text_utf8(hdc, "Space 播放 · N 单步 · R 重置 · 1-3 切换",
                   (RECT){ dx + 356, dy, dock.right - 14, dy + 32 },
                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_muted);

    /* 进度滑条 & 速度滑条（带圆形触控把手） */
    int total_steps = (G.trace && G.trace->step_count > 0) ? G.trace->step_count : 0;
    char prog_lbl[96], spd_lbl[64];
    snprintf(prog_lbl, sizeof(prog_lbl), "单步进度: %d / %d", G.current_step, total_steps);
    snprintf(spd_lbl, sizeof(spd_lbl), "速度: %d 步/秒", G.steps_per_sec);

    int bar_y = dock.top + 54;
    draw_text_utf8(hdc, prog_lbl, (RECT){ dx, bar_y, dx + 135, bar_y + 22 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);

    RECT sbar = { dx + 138, bar_y + 7, dock.right - 220, bar_y + 15 };
    G.scrub_bar_rc = (RECT){ sbar.left, bar_y, sbar.right, bar_y + 22 };
    draw_round_box(hdc, sbar, 4, T->bg_input, T->border_subtle, 1);
    int s_knob_x = sbar.left;
    if (total_steps > 0 && G.current_step > 0) {
        int fw = (int)((double)G.current_step / (double)total_steps * (sbar.right - sbar.left));
        if (fw > 4) draw_round_box(hdc, (RECT){ sbar.left, sbar.top, sbar.left + fw, sbar.bottom }, 4, T->accent_indigo, T->accent_indigo, 0);
        s_knob_x = sbar.left + fw;
    }
    if (total_steps > 0) {
        draw_accent_dot(hdc, s_knob_x, (sbar.top + sbar.bottom) / 2, 6, RGB(255, 255, 255), T->accent_indigo);
    }
    register_hotspot(CMD_SCRUB_BAR, G.scrub_bar_rc, total_steps > 0);

    draw_text_utf8(hdc, spd_lbl, (RECT){ dock.right - 210, bar_y, dock.right - 118, bar_y + 22 },
                   DT_RIGHT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);
    RECT vbar = { dock.right - 110, bar_y + 7, dock.right - 14, bar_y + 15 };
    G.speed_bar_rc = (RECT){ vbar.left, bar_y, vbar.right, bar_y + 22 };
    draw_round_box(hdc, vbar, 4, T->bg_input, T->border_subtle, 1);
    int vfw = (int)((double)(G.steps_per_sec - 1) / 119.0 * (vbar.right - vbar.left));
    if (vfw < 4) vfw = 4;
    draw_round_box(hdc, (RECT){ vbar.left, vbar.top, vbar.left + vfw, vbar.bottom }, 4, T->accent_cyan, T->accent_cyan, 0);
    draw_accent_dot(hdc, vbar.left + vfw, (vbar.top + vbar.bottom) / 2, 6, RGB(255, 255, 255), T->accent_cyan);
    register_hotspot(CMD_SPEED_BAR, G.speed_bar_rc, true);

    /* ---------------- 右栏：核心统计指标、RL 训练台与同图多算法对比 ---------------- */
    draw_round_box(hdc, right_rc, 14, T->bg_card, T->border_subtle, 1);
    int rlx = right_rc.left + 14, rrx = right_rc.right - 14, ry = right_rc.top + 14;

    const char *cur_algo_names[3] = { "BFS 广度优先 (C)", "DFS 深度优先 (C)", "RL 强化学习 (Py)" };
    draw_text_utf8(hdc, "搜索状态与统计", (RECT){ rlx, ry, rrx - 118, ry + 22 }, DT_LEFT | DT_SINGLELINE, G.font_h3, T->text_primary);
    draw_pill_tag(hdc, rrx - 122, ry, cur_algo_names[G.solver_tab],
                  blend_rgb(T->bg_card, T->accent_indigo, 0.18), T->accent_indigo, NULL);
    ry += 28;

    /* 状态提示横幅 */
    char status_msg[300];
    COLORREF st_border = T->accent_indigo;
    const char *kpi_found = "未开始";
    char kpi_len[32] = "-";
    char kpi_exp[32] = "0";
    char kpi_time[32] = "-";

    if (G.rl_busy) {
        snprintf(status_msg, sizeof(status_msg), "⏳ 正在后台运行 Python RL 智能体训练 (%d 回合)...", G.rl_episodes);
        st_border = T->accent_violet;
        kpi_found = "训练中...";
    } else if (!G.trace || (G.trace->step_count == 0 && G.trace->status == SEARCH_NOT_IMPLEMENTED && G.trace->message[0] == '\0')) {
        snprintf(status_msg, sizeof(status_msg), "就绪：点击“开始”或“单步”执行 [%s]", cur_algo_names[G.solver_tab]);
    } else if (G.trace->status == SEARCH_NOT_IMPLEMENTED) {
        snprintf(status_msg, sizeof(status_msg), "%s", G.trace->message);
        st_border = T->accent_amber;
        kpi_found = "待补充";
    } else {
        int tot = G.trace->step_count;
        if (G.trace->elapsed_us >= 1000.0) snprintf(kpi_time, sizeof(kpi_time), "%.2f ms", G.trace->elapsed_us / 1000.0);
        else snprintf(kpi_time, sizeof(kpi_time), "%.1f us", G.trace->elapsed_us);

        if (G.current_step < tot) {
            kpi_found = "搜索中...";
            snprintf(kpi_exp, sizeof(kpi_exp), "%d", G.current_step);
            if (G.current_step > 0) {
                Point cp = G.trace->steps[G.current_step - 1].cell;
                snprintf(status_msg, sizeof(status_msg), "单步演示第 %d/%d 步：正在处理格子 (%d, %d)",
                         G.current_step, tot, cp.r, cp.c);
            } else {
                snprintf(status_msg, sizeof(status_msg), "轨迹已就绪（共 %d 步），请点“单步”或“开始”", tot);
            }
        } else {
            snprintf(kpi_exp, sizeof(kpi_exp), "%d", G.trace->expanded_count);
            snprintf(status_msg, sizeof(status_msg), "%s", G.trace->message);
            if (G.trace->status == SEARCH_FOUND) {
                kpi_found = "✓ 已找到";
                snprintf(kpi_len, sizeof(kpi_len), "%d", G.trace->path_length);
                st_border = T->accent_emerald;
            } else if (G.trace->status == SEARCH_NO_PATH) {
                kpi_found = "✗ 无路可达";
                strcpy(kpi_len, "无路");
                st_border = T->accent_rose;
            } else if (G.trace->status == SEARCH_INVALID_MAZE) {
                kpi_found = "✗ 运行异常";
                strcpy(kpi_len, "异常");
                st_border = T->accent_rose;
            } else {
                kpi_found = "⚠ 达上限";
                st_border = T->accent_amber;
            }
        }
    }

    RECT sban = { rlx, ry, rrx, ry + 44 };
    draw_round_box(hdc, sban, 8, T->bg_card_alt, st_border, 1);
    draw_text_utf8(hdc, status_msg, (RECT){ rlx + 10, ry + 4, rrx - 8, ry + 40 },
                   DT_LEFT | DT_WORDBREAK, G.font_small, T->text_primary);
    ry += 50;

    /* 2x2 核心统计大字卡片（是否找到路径、路径长度、扩展格子数、纯算法耗时） */
    int kw = (rrx - rlx - 8) / 2;
    const char *k_titles[4] = { "是否找到路径", "路径长度 (移动步数)", "已扩展格子数", "纯算法耗时" };
    const char *k_vals[4]   = { kpi_found, kpi_len, kpi_exp, kpi_time };
    for (int i = 0; i < 4; ++i) {
        int r = i / 2, c = i % 2;
        RECT kbox = { rlx + c * (kw + 8), ry + r * 58, rlx + c * (kw + 8) + kw, ry + r * 58 + 52 };
        draw_round_box(hdc, kbox, 9, T->bg_card_alt, T->border_subtle, 1);
        draw_text_utf8(hdc, k_titles[i], (RECT){ kbox.left + 10, kbox.top + 5, kbox.right - 6, kbox.top + 21 },
                       DT_LEFT | DT_SINGLELINE, G.font_small, T->text_secondary);
        draw_text_utf8(hdc, k_vals[i], (RECT){ kbox.left + 10, kbox.top + 22, kbox.right - 6, kbox.bottom - 4 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE, (i == 0 ? G.font_h3 : G.font_kpi), T->text_primary);
    }
    ry += 122;

    /* 当选中 Python RL 时展示专属训练与热力图控制台 */
    if (G.solver_tab == ARENA_SOLVER_RL) {
        RECT rl_box = { rlx, ry, rrx, ry + 266 };
        draw_round_box(hdc, rl_box, 11, blend_rgb(T->bg_card, T->accent_violet, 0.10), T->accent_violet, 1);
        int ix = rlx + 10, irx = rrx - 10, iy = ry + 8;

        draw_text_utf8(hdc, "Python 强化学习训练台", (RECT){ ix, iy, irx - 92, iy + 22 },
                       DT_LEFT | DT_SINGLELINE, G.font_bold, T->text_primary);
        draw_ui_button(hdc, CMD_RL_MODE_TOGGLE, (RECT){ irx - 94, iy, irx, iy + 22 },
                       G.rl_mode == 0 ? "Q-Learning" : "SARSA", BTN_STYLE_VIOLET, false, !G.rl_busy);
        iy += 27;

        char rbuf[96];
        snprintf(rbuf, sizeof(rbuf), "回合数 = %d", G.rl_episodes);
        draw_text_utf8(hdc, rbuf, (RECT){ ix, iy, ix + 130, iy + 23 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);
        draw_ui_button(hdc, CMD_RL_EP_M100, (RECT){ irx - 94, iy, irx - 49, iy + 23 }, "-100", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        draw_ui_button(hdc, CMD_RL_EP_P100, (RECT){ irx - 45, iy, irx,      iy + 23 }, "+100", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        iy += 26;

        snprintf(rbuf, sizeof(rbuf), "学习率 α=%.2f  折扣 γ=%.2f", G.rl_alpha, G.rl_gamma);
        draw_text_utf8(hdc, rbuf, (RECT){ ix, iy, ix + 168, iy + 23 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small, T->text_secondary);
        draw_ui_button(hdc, CMD_RL_ALPHA_M, (RECT){ irx - 112, iy, irx - 86, iy + 23 }, "α-", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        draw_ui_button(hdc, CMD_RL_ALPHA_P, (RECT){ irx - 83,  iy, irx - 57, iy + 23 }, "α+", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        draw_ui_button(hdc, CMD_RL_GAMMA_M, (RECT){ irx - 54,  iy, irx - 28, iy + 23 }, "γ-", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        draw_ui_button(hdc, CMD_RL_GAMMA_P, (RECT){ irx - 25,  iy, irx,      iy + 23 }, "γ+", BTN_STYLE_CARD_GHOST, false, !G.rl_busy);
        iy += 27;

        int hbw = (irx - ix - 6) / 2;
        draw_ui_button(hdc, CMD_RL_TOGGLE_HEAT,  (RECT){ ix, iy, ix + hbw, iy + 24 },
                       G.rl_show_heat ? "✓ V(s)热力图" : "○ V(s)热力图", BTN_STYLE_CARD_GHOST, G.rl_show_heat, true);
        draw_ui_button(hdc, CMD_RL_TOGGLE_ARROW, (RECT){ ix + hbw + 6, iy, irx, iy + 24 },
                       G.rl_show_arrows ? "✓ 策略箭头" : "○ 策略箭头", BTN_STYLE_CARD_GHOST, G.rl_show_arrows, true);
        iy += 28;

        draw_ui_button(hdc, CMD_RL_START_TRAIN, (RECT){ ix, iy, irx, iy + 30 },
                       G.rl_busy ? "训练执行中..." : "▶ 启动 RL 训练并推演路径", BTN_STYLE_VIOLET, false, !G.rl_busy);
        iy += 35;

        paint_line_chart_box(hdc, (RECT){ ix, iy, irx, rl_box.bottom - 8 },
                             G.rl_rewards_ma, G.rl_rewards_cnt, T->accent_violet,
                             "点击上方训练后绘制平滑回合奖励收敛曲线");
        ry += 274;
    } else {
        fill_solid(hdc, (RECT){ rlx, ry, rrx, ry + 1 }, T->border_subtle);
        ry += 10;
    }

    /* 当前迷宫同图多算法对比表 */
    if (ry + 70 < right_rc.bottom - 8) {
        draw_text_utf8(hdc, "当前迷宫同图对比", (RECT){ rlx, ry, rrx - 105, ry + 24 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_bold, T->text_primary);
        draw_ui_button(hdc, CMD_COMPARE_ALL_C, (RECT){ rrx - 104, ry, rrx, ry + 24 },
                       "同图跑 BFS/DFS", BTN_STYLE_CARD_GHOST, false, true);
        ry += 28;

        const char *short_n[3] = { "BFS (C)", "DFS (C)", "RL (Py)" };
        for (int i = 0; i < 3 && ry + 22 <= right_rc.bottom - 8; ++i) {
            RECT rrc = { rlx, ry, rrx, ry + 21 };
            draw_round_box(hdc, rrc, 5, T->bg_card_alt, T->bg_card_alt, 0);
            char row_s[128];
            if (!G.same_maze[i].has_run) {
                snprintf(row_s, sizeof(row_s), "%-9s  未在此图运行", short_n[i]);
            } else if (G.same_maze[i].status == SEARCH_FOUND) {
                snprintf(row_s, sizeof(row_s), "%-9s  ✓ 长度=%-4d 扩展=%d",
                         short_n[i], G.same_maze[i].path_length, G.same_maze[i].expanded_count);
            } else if (G.same_maze[i].status == SEARCH_NO_PATH) {
                snprintf(row_s, sizeof(row_s), "%-9s  × 无路可达 (扩展=%d)", short_n[i], G.same_maze[i].expanded_count);
            } else {
                snprintf(row_s, sizeof(row_s), "%-9s  未收敛/截断", short_n[i]);
            }
            draw_text_utf8(hdc, row_s, (RECT){ rlx + 8, ry, rrx - 6, ry + 21 },
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_mono,
                           G.same_maze[i].has_run ? T->text_primary : T->text_muted);
            ry += 23;
        }
    }
}

/* 视图 3：自动化实验控制台 */
static void paint_view_experiments(HDC hdc, int W, int H) {
    const ThemePalette *T = theme();
    int pad = 24;

    RECT head = { pad, 74, W - pad, 162 };
    draw_round_box(hdc, head, 13, T->bg_card, T->border_subtle, 1);
    fill_solid(hdc, (RECT){ head.left + 1, head.top + 12, head.left + 4, head.bottom - 12 }, T->accent_cyan);

    draw_text_utf8(hdc, "批量对比实验与强化学习超参消融中心",
                   (RECT){ head.left + 22, head.top + 14, head.right - 360, head.top + 40 },
                   DT_LEFT | DT_SINGLELINE, G.font_h2, T->text_primary);
    draw_text_utf8(hdc, "一键完成 12 张标准生成地图（随机回溯 vs Prim × 10×10、20×20 × 种子 1,2,3）同图对比（BFS / DFS / Python RL），以及多种子 α/γ/ε 消融实验。",
                   (RECT){ head.left + 22, head.top + 44, head.right - 360, head.bottom - 10 },
                   DT_LEFT | DT_WORDBREAK, G.font_body, T->text_secondary);

    draw_ui_button(hdc, CMD_EXP_RUN_ALL, (RECT){ head.right - 336, head.top + 14, head.right - 18, head.top + 46 },
                   G.exp_busy ? "后台执行中..." : "▶ 一键运行全套对比实验 (C + RL)",
                   BTN_STYLE_PRIMARY, false, !G.exp_busy);
    draw_ui_button(hdc, CMD_EXP_RUN_C,   (RECT){ head.right - 336, head.top + 52, head.right - 182, head.bottom - 10 },
                   "仅运行 C 12图基准", BTN_STYLE_CARD_GHOST, false, !G.exp_busy);
    draw_ui_button(hdc, CMD_EXP_RUN_RL,  (RECT){ head.right - 174, head.top + 52, head.right - 18,  head.bottom - 10 },
                   "仅运行 RL 消融实验", BTN_STYLE_VIOLET, false, !G.exp_busy);

    RECT ban = { pad, 172, W - pad, 202 };
    draw_round_box(hdc, ban, 8, T->bg_card_alt, T->border_subtle, 1);
    draw_text_utf8(hdc, G.exp_banner[0] ? G.exp_banner : "点击右上角按钮自动采集实测数据，全部生成地图与 Markdown / CSV / JSON 汇总表将同步落盘至 dataset/ 与 datas/。",
                   (RECT){ ban.left + 14, ban.top, ban.right - 14, ban.bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_small, T->accent_cyan);

    /* 明细数据表格卡片（精简为宽敞 9 列，点击载入直达舞台回放） */
    RECT tbl = { pad, 212, W - pad, H - 16 };
    draw_round_box(hdc, tbl, 13, T->bg_card, T->border_subtle, 1);

    draw_text_utf8(hdc, "12 张标准生成地图与特殊核验图实验明细（点击“载入”进入舞台单步回放）",
                   (RECT){ tbl.left + 16, tbl.top + 10, tbl.right - 180, tbl.top + 36 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_bold, T->text_primary);
    draw_ui_button(hdc, CMD_NAV_REPORT, (RECT){ tbl.right - 168, tbl.top + 8, tbl.right - 16, tbl.top + 36 },
                   "打开总实验报告 →", BTN_STYLE_PRIMARY, false, true);

    int tx = tbl.left + 14, trx = tbl.right - 14, ty = tbl.top + 44;
    RECT th = { tx, ty, trx, ty + 28 };
    draw_round_box(hdc, th, 6, T->bg_card_alt, T->border_subtle, 1);

    int col_x[9];
    int tw = trx - tx;
    const double ratios[9] = { 0.00, 0.24, 0.32, 0.38, 0.48, 0.56, 0.68, 0.80, 0.91 };
    for (int c = 0; c < 9; ++c) col_x[c] = tx + (int)(tw * ratios[c]);

    const char *headers[9] = { "生成策略 / 地图", "尺寸", "种子", "拓扑", "死胡同", "BFS (长/扩)", "DFS (长/扩)", "RL (长)", "操作" };
    for (int c = 0; c < 9; ++c) {
        int r_edge = (c < 8) ? col_x[c + 1] - 4 : trx - 4;
        draw_text_utf8(hdc, headers[c], (RECT){ col_x[c] + 6, ty, r_edge, ty + 28 },
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_bold, T->text_secondary);
    }
    ty += 32;

    if (G.bench_row_cnt == 0) {
        draw_text_utf8(hdc, "暂无实验记录，请点击右上角“一键运行全套对比实验”采集数据",
                       (RECT){ tx, ty + 40, trx, ty + 80 }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, G.font_body, T->text_muted);
        return;
    }

    for (int i = 0; i < G.bench_row_cnt && ty + 27 <= tbl.bottom - 10; ++i) {
        BenchRow *r = &G.bench_rows[i];
        if (i % 2 == 1) {
            fill_solid(hdc, (RECT){ tx, ty, trx, ty + 26 }, blend_rgb(T->bg_card, T->bg_card_alt, 0.45));
        }

        char c_sz[32], c_sd[16], c_tp[32], c_de[24];
        snprintf(c_sz, sizeof(c_sz), "%d×%d", r->room_rows, r->room_cols);
        if (r->is_special) {
            strcpy(c_sd, "-");
            strcpy(c_tp, "特殊测试");
            strcpy(c_de, "-");
        } else {
            snprintf(c_sd, sizeof(c_sd), "%d", r->seed);
            strcpy(c_tp, !r->generated ? "待生成" : (r->tree_ok ? "✓ 无环树" : "× 异常"));
            if (r->generated) snprintf(c_de, sizeof(c_de), "%d", r->dead_ends);
            else strcpy(c_de, "-");
        }

        draw_text_utf8(hdc, r->label, (RECT){ col_x[0] + 6, ty, col_x[1] - 4, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_small, T->text_primary);
        draw_text_utf8(hdc, c_sz,     (RECT){ col_x[1] + 6, ty, col_x[2] - 4, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_mono, T->text_secondary);
        draw_text_utf8(hdc, c_sd,     (RECT){ col_x[2] + 6, ty, col_x[3] - 4, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_mono, T->text_secondary);
        draw_text_utf8(hdc, c_tp,     (RECT){ col_x[3] + 6, ty, col_x[4] - 4, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_small,
                       (!r->is_special && r->generated && r->tree_ok) ? T->accent_emerald : T->text_secondary);
        draw_text_utf8(hdc, c_de,     (RECT){ col_x[4] + 6, ty, col_x[5] - 4, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_mono, T->text_primary);

        for (int k = 0; k < 3; ++k) {
            char sc[32];
            COLORREF scol = T->text_primary;
            if (!r->generated || r->len[k] == -2) { strcpy(sc, "-"); scol = T->text_muted; }
            else if (r->len[k] == -1) { snprintf(sc, sizeof(sc), "无路(%d)", r->exp[k]); scol = T->accent_rose; }
            else if (k == 2) { snprintf(sc, sizeof(sc), "%d", r->len[k]); scol = T->accent_violet; }
            else { snprintf(sc, sizeof(sc), "%d / %d", r->len[k], r->exp[k]); }

            int cx1 = col_x[5 + k] + 4;
            int cx2 = col_x[6 + k] - 4;
            draw_text_utf8(hdc, sc, (RECT){ cx1, ty, cx2, ty + 26 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_mono, scol);
        }

        if (r->generated && r->file[0] != '\0') {
            draw_ui_button(hdc, CMD_EXP_LOAD_ROW_BASE + i,
                           (RECT){ col_x[8] + 2, ty + 2, trx - 4, ty + 24 },
                           "载入", BTN_STYLE_CARD_GHOST, false, true);
        }
        ty += 27;
    }
}

/* 将行内 Markdown 与常见 LaTeX 数学记号清理为原生 GDI 易读 Unicode 文本 */
static void format_md_clean_line(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }

    static const struct { const char *tex; const char *uni; } tex_map[] = {
        { "\\varepsilon", "ε" },
        { "\\approx",     "≈" },
        { "\\alpha",      "α" },
        { "\\gamma",      "γ" },
        { "\\times",      "×" },
        { "\\dots",       "…" },
        { "\\sim",        "~" },
        { "\\to",         "→" },
        { "\\in",         "∈" },
        { "\\le",         "≤" },
        { "\\ge",         "≥" },
        { "\\pm",         "±" }
    };

    size_t oi = 0;
    const char *p = src;
    while (*p && oi + 5 < cap) {
        if (p[0] == '*' && p[1] == '*') {
            p += 2;
            continue;
        }
        if (*p == '`' || *p == '$') {
            p++;
            continue;
        }
        if (strncmp(p, "\\text{", 6) == 0) {
            p += 6;
            while (*p && *p != '}' && oi + 2 < cap) dst[oi++] = *p++;
            if (*p == '}') p++;
            continue;
        }
        if (*p == '\\') {
            bool matched = false;
            for (size_t k = 0; k < sizeof(tex_map) / sizeof(tex_map[0]); ++k) {
                size_t tl = strlen(tex_map[k].tex);
                if (strncmp(p, tex_map[k].tex, tl) == 0) {
                    size_t ul = strlen(tex_map[k].uni);
                    if (oi + ul < cap) {
                        memcpy(dst + oi, tex_map[k].uni, ul);
                        oi += ul;
                    }
                    p += tl;
                    matched = true;
                    break;
                }
            }
            if (matched) continue;
        }
        dst[oi++] = *p++;
    }
    dst[oi] = '\0';
}

/* 视图 4：总实验报告展示中心（原生 Markdown 章节导航 + 表格/代码块排版 + 滚轮浏览） */
static void paint_view_report(HDC hdc, int W, int H) {
    const ThemePalette *T = theme();
    int pad = 24;
    int side_w = 264;

    /* 左侧章节大纲栏 */
    RECT side = { pad, 74, pad + side_w, H - 16 };
    draw_round_box(hdc, side, 13, T->bg_card, T->border_subtle, 1);

    int sx = side.left + 14, srx = side.right - 14, sy = side.top + 14;
    draw_text_utf8(hdc, "实验报告章节导航", (RECT){ sx, sy, srx, sy + 24 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_h3, T->text_primary);
    sy += 28;

    RECT src_pill = { sx, sy, srx, sy + 24 };
    draw_round_box(hdc, src_pill, 6, T->bg_card_alt, T->border_subtle, 1);
    draw_text_utf8(hdc, G.report_source[0] ? G.report_source : "报告就绪",
                   (RECT){ sx + 8, sy, srx - 8, sy + 24 },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_small, T->accent_emerald);
    sy += 30;

    draw_ui_button(hdc, CMD_REP_RELOAD, (RECT){ sx, sy, srx, sy + 30 },
                   "↻ 重新加载最新报告", BTN_STYLE_PRIMARY, false, true);
    sy += 38;

    /* 右侧报告正文阅读画卷（先计算排版高度并提取章节目录） */
    RECT paper = { side.right + 16, 74, W - pad, H - 16 };
    draw_round_box(hdc, paper, 13, T->bg_card, T->border_subtle, 1);

    RECT clip_rc = { paper.left + 26, paper.top + 18, paper.right - 26, paper.bottom - 18 };
    G.report_view_rc = paper;

    HRGN hrgn = CreateRectRgn(clip_rc.left, clip_rc.top, clip_rc.right, clip_rc.bottom);
    SelectClipRgn(hdc, hrgn);

    int doc_y = clip_rc.top - G.report_scroll_y;
    int doc_w = clip_rc.right - clip_rc.left;
    G.toc_count = 0;

    if (G.report_raw) {
        const char *p = G.report_raw;
        bool in_code = false;
        bool in_table = false;
        int table_row_idx = 0;

        while (*p) {
            const char *eol = strchr(p, '\n');
            size_t len = eol ? (size_t)(eol - p) : strlen(p);
            if (len > 0 && p[len - 1] == '\r') len--;

            char line[1024];
            size_t cpy = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
            memcpy(line, p, cpy);
            line[cpy] = '\0';

            const char *trim = line;
            while (*trim == ' ' || *trim == '\t') trim++;

            if (trim[0] != '|') {
                in_table = false;
                table_row_idx = 0;
            }

            if (strncmp(trim, "```", 3) == 0) {
                in_code = !in_code;
                doc_y += 8;
            } else if (in_code) {
                if (doc_y + 28 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    RECT cb = { clip_rc.left + 8, doc_y, clip_rc.right - 8, doc_y + 26 };
                    fill_solid(hdc, cb, T->bg_input);
                    draw_text_utf8(hdc, line, (RECT){ cb.left + 12, doc_y, cb.right - 8, doc_y + 26 },
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_rep_mono, T->accent_cyan);
                }
                doc_y += 26;
            } else if (strncmp(trim, "# ", 2) == 0) {
                char clean[512];
                format_md_clean_line(trim + 2, clean, sizeof(clean));
                doc_y += 10;
                if (doc_y + 48 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + 44 },
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_rep_h1, T->text_primary);
                    fill_solid(hdc, (RECT){ clip_rc.left, doc_y + 46, clip_rc.right, doc_y + 47 }, T->border_subtle);
                }
                doc_y += 58;
            } else if (strncmp(trim, "## ", 3) == 0) {
                char clean[512];
                format_md_clean_line(trim + 3, clean, sizeof(clean));
                doc_y += 18;
                if (G.toc_count < 20) {
                    snprintf(G.toc_titles[G.toc_count], sizeof(G.toc_titles[0]), "%.127s", clean);
                    G.toc_y_offsets[G.toc_count] = (doc_y + G.report_scroll_y) - clip_rc.top;
                    G.toc_count++;
                }
                if (doc_y + 40 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + 36 },
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_rep_h2, T->accent_cyan);
                }
                doc_y += 44;
            } else if (strncmp(trim, "### ", 4) == 0) {
                char clean[512];
                format_md_clean_line(trim + 4, clean, sizeof(clean));
                doc_y += 12;
                if (doc_y + 34 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + 32 },
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_rep_h3, T->text_primary);
                }
                doc_y += 38;
            } else if (strncmp(trim, "#### ", 5) == 0) {
                char clean[512];
                format_md_clean_line(trim + 5, clean, sizeof(clean));
                doc_y += 8;
                if (doc_y + 30 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + 28 },
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE, G.font_rep_bold, T->accent_indigo);
                }
                doc_y += 32;
            } else if (strncmp(trim, "---", 3) == 0) {
                if (doc_y >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    fill_solid(hdc, (RECT){ clip_rc.left, doc_y + 8, clip_rc.right, doc_y + 9 }, T->border_subtle);
                }
                doc_y += 20;
            } else if (trim[0] == '|') {
                /* Markdown 表格行美观分栏绘制（表头行与数据行区分样式） */
                bool is_sep = (strstr(trim, "---") != NULL);
                if (!is_sep) {
                    bool is_header = !in_table;
                    in_table = true;
                    if (doc_y + 36 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                        char cells[12][160];
                        int ncell = 0;
                        const char *cp = trim + 1;
                        while (*cp && ncell < 12) {
                            const char *bar = strchr(cp, '|');
                            if (!bar) break;
                            size_t clen = (size_t)(bar - cp);
                            while (clen > 0 && (cp[0] == ' ')) { cp++; clen--; }
                            while (clen > 0 && (cp[clen - 1] == ' ')) clen--;
                            char raw_c[160];
                            if (clen >= sizeof(raw_c)) clen = sizeof(raw_c) - 1;
                            memcpy(raw_c, cp, clen);
                            raw_c[clen] = '\0';
                            format_md_clean_line(raw_c, cells[ncell], sizeof(cells[ncell]));
                            ncell++;
                            cp = bar + 1;
                        }
                        if (ncell > 0) {
                            int cw = doc_w / ncell;
                            COLORREF row_bg = is_header
                                ? blend_rgb(T->bg_card_alt, T->accent_indigo, 0.16)
                                : ((table_row_idx % 2 == 1) ? T->bg_card_alt : T->bg_card);
                            HFONT row_font = is_header ? G.font_rep_tbl_hdr : G.font_rep_table;
                            for (int k = 0; k < ncell; ++k) {
                                RECT crc = { clip_rc.left + k * cw, doc_y, clip_rc.left + (k + 1) * cw, doc_y + 34 };
                                draw_round_box(hdc, crc, 0, row_bg, T->border_subtle, 1);
                                draw_text_utf8(hdc, cells[k],
                                               (RECT){ crc.left + 8, doc_y + 2, crc.right - 6, doc_y + 32 },
                                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                               row_font, T->text_primary);
                            }
                        }
                    }
                    table_row_idx++;
                    doc_y += 34;
                }
            } else if (trim[0] == '>') {
                const char *qt = trim + 1;
                if (*qt == ' ') qt++;
                char clean[1024];
                format_md_clean_line(qt, clean, sizeof(clean));
                RECT mrc = { clip_rc.left + 18, 0, clip_rc.right - 14, 1200 };
                int th = draw_text_utf8(hdc, clean, mrc, DT_LEFT | DT_WORDBREAK | DT_CALCRECT, G.font_rep_body, T->text_secondary);
                if (th < 28) th = 28;
                if (doc_y + th + 16 >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    fill_solid(hdc, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + th + 14 }, T->bg_card_alt);
                    fill_solid(hdc, (RECT){ clip_rc.left, doc_y, clip_rc.left + 4, doc_y + th + 14 }, T->accent_indigo);
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left + 16, doc_y + 7, clip_rc.right - 12, doc_y + th + 10 },
                                   DT_LEFT | DT_WORDBREAK, G.font_rep_body, T->text_secondary);
                }
                doc_y += th + 22;
            } else if (trim[0] == '\0') {
                doc_y += 10;
            } else {
                char clean[1024];
                format_md_clean_line(trim, clean, sizeof(clean));
                RECT mrc = { clip_rc.left, 0, clip_rc.right, 1200 };
                int th = draw_text_utf8(hdc, clean, mrc, DT_LEFT | DT_WORDBREAK | DT_CALCRECT, G.font_rep_body, T->text_primary);
                if (th < 28) th = 28;
                if (doc_y + th >= clip_rc.top && doc_y <= clip_rc.bottom) {
                    COLORREF pcol = strstr(trim, "##YOUR WRITING HERE##") ? T->accent_amber : T->text_primary;
                    draw_text_utf8(hdc, clean, (RECT){ clip_rc.left, doc_y, clip_rc.right, doc_y + th },
                                   DT_LEFT | DT_WORDBREAK, G.font_rep_body, pcol);
                }
                doc_y += th + 10;
            }

            if (!eol) break;
            p = eol + 1;
        }
    }

    G.report_content_h = (doc_y + G.report_scroll_y) - clip_rc.top + 40;
    SelectClipRgn(hdc, NULL);
    DeleteObject(hrgn);

    /* 右侧滚动指示条 */
    int view_h = clip_rc.bottom - clip_rc.top;
    if (G.report_content_h > view_h && view_h > 40) {
        int sb_h = (int)((double)view_h / (double)G.report_content_h * view_h);
        if (sb_h < 28) sb_h = 28;
        int max_sc = G.report_content_h - view_h;
        int sb_y = clip_rc.top + (int)((double)G.report_scroll_y / (double)max_sc * (view_h - sb_h));
        RECT sb = { paper.right - 12, sb_y, paper.right - 6, sb_y + sb_h };
        draw_round_box(hdc, sb, 3, T->border_accent, T->border_accent, 0);
    }

    /* 绘制左侧提取到的目录跳转按钮 */
    for (int i = 0; i < G.toc_count && sy + 34 <= side.bottom - 44; ++i) {
        RECT trc = { sx, sy, srx, sy + 31 };
        draw_ui_button(hdc, CMD_REP_TOC_BASE + i, trc, G.toc_titles[i], BTN_STYLE_CARD_GHOST, false, true);
        sy += 35;
    }

    draw_ui_button(hdc, CMD_NAV_HUB, (RECT){ sx, side.bottom - 42, srx, side.bottom - 12 },
                   "← 返回总控大厅", BTN_STYLE_CARD_GHOST, false, true);
}

/* 顶部悬浮 Toast 提示 */
static void paint_toast_overlay(HDC hdc, int W, int H) {
    if (G.toast_msg[0] == '\0' || GetTickCount() > G.toast_expire_tick) return;
    const ThemePalette *T = theme();
    int tw = 520;
    if (tw > W - 40) tw = W - 40;
    RECT rc = { W - tw - 24, H - 58, W - 24, H - 18 };
    COLORREF brd = G.toast_is_err ? T->accent_rose : T->accent_emerald;
    draw_round_box(hdc, rc, 10, T->bg_topbar, brd, 2);
    draw_text_utf8(hdc, G.toast_msg, (RECT){ rc.left + 14, rc.top, rc.right - 14, rc.bottom },
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, G.font_bold, T->text_primary);
}

/* ============================================================================
 * 9. 命令执行与交互逻辑处理
 * ============================================================================ */
static bool ensure_current_trace_ready(void) {
    /* 若已有非空有效轨迹则直接复用 */
    if (G.trace && G.trace->step_count > 0 && G.trace->status != SEARCH_NOT_IMPLEMENTED) {
        return true;
    }

    if (G.solver_tab == ARENA_SOLVER_RL) {
        if (G.rl_busy) return false;
        G.rl_busy = true;
        InvalidateRect(G.hwnd, NULL, FALSE);
        HANDLE ht = CreateThread(NULL, 0, rl_worker_thread, NULL, 0, NULL);
        if (ht) CloseHandle(ht);
        return false; /* 异步训练完成后自动触发视图更新 */
    }

    SolveAlgoType c_algos[2] = { SOLVE_ALGO_BFS, SOLVE_ALGO_DFS };
    SolveAlgoType alg = c_algos[(int)G.solver_tab];
    SearchStatus st = run_c_solver(alg, &G.maze, G.trace);
    if (st == SEARCH_NOT_IMPLEMENTED) {
        show_toast(G.trace->message, true);
        InvalidateRect(G.hwnd, NULL, FALSE);
        return false;
    }

    int idx = (int)G.solver_tab;
    G.same_maze[idx].has_run = true;
    G.same_maze[idx].status = G.trace->status;
    G.same_maze[idx].path_length = G.trace->path_length;
    G.same_maze[idx].expanded_count = G.trace->expanded_count;
    G.same_maze[idx].elapsed_us = G.trace->elapsed_us;
    G.current_step = 0;
    return true;
}

static void start_auto_play(void) {
    if (!ensure_current_trace_ready()) return;
    if (G.current_step >= G.trace->step_count) {
        G.current_step = 0;
    }
    G.is_playing = true;
    UINT interval = (UINT)(1000 / (G.steps_per_sec > 0 ? G.steps_per_sec : 25));
    if (interval < 12) interval = 12;
    SetTimer(G.hwnd, TIMER_ID_PLAYBACK, interval, NULL);
    InvalidateRect(G.hwnd, NULL, FALSE);
}

static void step_once_action(void) {
    stop_playback_timer();
    if (!ensure_current_trace_ready()) return;
    /* 任务书 2.1.4：“单步”指一次最多处理一个尚未处理的格子 */
    if (G.current_step < G.trace->step_count) {
        G.current_step++;
    } else {
        show_toast("已到达搜索末尾（如需重新单步，请点击“重置”）", false);
    }
    InvalidateRect(G.hwnd, NULL, FALSE);
}

static void load_preset_rel_file(const char *rel_path, const char *fallback_label, int builtin_kind) {
    char full[1024], err[256] = "";
    snprintf(full, sizeof(full), "%s/%s", G.project_root, rel_path);
    Maze m;
    if (maze_load_file(&m, full, err, sizeof(err))) {
        set_active_maze(&m, rel_path);
        show_toast("已成功加载地图", false);
    } else if (builtin_kind == 1) {
        maze_load_builtin_loop_demo(&m);
        set_active_maze(&m, fallback_label);
    } else if (builtin_kind == 2) {
        maze_load_builtin_unreachable_demo(&m);
        set_active_maze(&m, fallback_label);
    } else {
        show_toast(err[0] ? err : "无法加载地图文件", true);
    }
}

static void open_file_dialog_load(void) {
    wchar_t wfile[MAX_PATH] = L"";
    wchar_t winit[MAX_PATH] = L"";
    char init_dir[1024];
    snprintf(init_dir, sizeof(init_dir), "%s\\dataset", G.project_root);
    utf8_to_wide(init_dir, winit, MAX_PATH);

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = G.hwnd;
    ofn.lpstrFilter = L"文本迷宫地图 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = wfile;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = winit;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) {
        char utf8_path[1024], err[256] = "";
        wide_to_utf8(wfile, utf8_path, sizeof(utf8_path));
        Maze m;
        if (!maze_load_file(&m, utf8_path, err, sizeof(err))) {
            char msg[320];
            snprintf(msg, sizeof(msg), "地图格式校验未通过：%s", err);
            show_toast(msg, true);
            MessageBoxUTF8_Safe: ;
            wchar_t werr[320];
            utf8_to_wide(msg, werr, 320);
            MessageBoxW(G.hwnd, werr, L"地图加载失败", MB_OK | MB_ICONWARNING);
            (void)&&MessageBoxUTF8_Safe;
            return;
        }
        const char *base = strrchr(utf8_path, '\\');
        set_active_maze(&m, base ? (base + 1) : utf8_path);
        show_toast("已导入外部迷宫地图！", false);
    }
}

static void save_file_dialog_action(bool quick_default) {
    char target_path[1024], err[256] = "";
    if (quick_default) {
        char dir_m[1024];
        snprintf(dir_m, sizeof(dir_m), "%s/dataset/manual", G.project_root);
        _mkdir(dir_m);
        snprintf(target_path, sizeof(target_path), "%s/dataset/manual/saved_maze.txt", G.project_root);
    } else {
        wchar_t wfile[MAX_PATH] = L"saved_maze.txt";
        OPENFILENAMEW ofn;
        memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = G.hwnd;
        ofn.lpstrFilter = L"文本迷宫地图 (*.txt)\0*.txt\0";
        ofn.lpstrFile = wfile;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"txt";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&ofn)) return;
        wide_to_utf8(wfile, target_path, sizeof(target_path));
    }

    if (maze_save_file(&G.maze, target_path, err, sizeof(err))) {
        char ok_msg[300];
        snprintf(ok_msg, sizeof(ok_msg), "迷宫已保存至：%s", quick_default ? "dataset/manual/saved_maze.txt" : target_path);
        show_toast(ok_msg, false);
    } else {
        show_toast(err, true);
    }
}

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void dispatch_command(int cmd) {
    if (cmd == CMD_NAV_HUB)    { G.view = VIEW_HUB; InvalidateRect(G.hwnd, NULL, FALSE); return; }
    if (cmd == CMD_NAV_ARENA)  { G.view = VIEW_ARENA; InvalidateRect(G.hwnd, NULL, FALSE); return; }
    if (cmd == CMD_NAV_EXP)    { reload_report_and_bench_files(); G.view = VIEW_EXPERIMENTS; InvalidateRect(G.hwnd, NULL, FALSE); return; }
    if (cmd == CMD_NAV_REPORT) { reload_report_and_bench_files(); G.view = VIEW_REPORT; InvalidateRect(G.hwnd, NULL, FALSE); return; }

    if (cmd == CMD_TOGGLE_THEME) {
        G.dark_mode = !G.dark_mode;
        apply_dwm_titlebar_theme(G.hwnd, G.dark_mode);
        InvalidateRect(G.hwnd, NULL, FALSE);
        return;
    }
    if (cmd == CMD_REFRESH_STATUS) {
        probe_all_implementations();
        reload_report_and_bench_files();
        show_toast("已重新探测全部 C / Python 模块状态", false);
        return;
    }

    if (cmd >= CMD_JUMP_ALGO_BASE && cmd < CMD_JUMP_ALGO_BASE + 3) {
        select_solver_tab((ArenaSolverTab)(cmd - CMD_JUMP_ALGO_BASE));
        G.view = VIEW_ARENA;
        InvalidateRect(G.hwnd, NULL, FALSE);
        return;
    }
    if (cmd >= CMD_SELECT_ALGO_BASE && cmd < CMD_SELECT_ALGO_BASE + 3) {
        select_solver_tab((ArenaSolverTab)(cmd - CMD_SELECT_ALGO_BASE));
        return;
    }
    if (cmd >= CMD_GEN_ALGO_BASE && cmd < CMD_GEN_ALGO_BASE + 2) {
        G.gen_algo = (GenAlgoType)(cmd - CMD_GEN_ALGO_BASE);
        InvalidateRect(G.hwnd, NULL, FALSE);
        return;
    }

    switch (cmd) {
        case CMD_GEN_R_M5: G.gen_rows = clamp_int(G.gen_rows - 5, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_R_M1: G.gen_rows = clamp_int(G.gen_rows - 1, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_R_P1: G.gen_rows = clamp_int(G.gen_rows + 1, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_R_P5: G.gen_rows = clamp_int(G.gen_rows + 5, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_C_M5: G.gen_cols = clamp_int(G.gen_cols - 5, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_C_M1: G.gen_cols = clamp_int(G.gen_cols - 1, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_C_P1: G.gen_cols = clamp_int(G.gen_cols + 1, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_C_P5: G.gen_cols = clamp_int(G.gen_cols + 5, MIN_ROOMS, MAX_ROOMS); break;
        case CMD_GEN_SEED_M1: G.gen_seed = clamp_int(G.gen_seed - 1, 0, 999999); break;
        case CMD_GEN_SEED_P1: G.gen_seed = clamp_int(G.gen_seed + 1, 0, 999999); break;
        case CMD_GEN_SEED_RND: G.gen_seed = (int)(GetTickCount() % 90000) + 1; break;
        case CMD_GEN_PRESET_10: G.gen_rows = 10; G.gen_cols = 10; G.gen_seed = 1; break;
        case CMD_GEN_PRESET_20: G.gen_rows = 20; G.gen_cols = 20; G.gen_seed = 1; break;

        case CMD_DO_GENERATE: {
            Maze nm;
            double us = 0.0;
            char err[256] = "";
            GenStatus st = run_c_generator(G.gen_algo, &nm, G.gen_rows, G.gen_cols, (uint32_t)G.gen_seed, &us, err, sizeof(err));
            if (st != GEN_OK) {
                show_toast(err, true);
            } else {
                char lbl[128];
                snprintf(lbl, sizeof(lbl), "%s [%d×%d, Seed=%d]",
                         generator_display_name(G.gen_algo), G.gen_rows, G.gen_cols, G.gen_seed);
                set_active_maze(&nm, lbl);
                show_toast("迷宫生成成功！", false);
            }
            break;
        }

        case CMD_LOAD_PRESET_LOOP:    load_preset_rel_file("dataset/examples/official_loop_5x7.txt", "题面有环示例图 (5x7)", 1); break;
        case CMD_LOAD_PRESET_UNREACH: load_preset_rel_file("dataset/examples/official_unreachable_5x5.txt", "题面不可达示例图 (5x5)", 2); break;
        case CMD_LOAD_PRESET_TREE15:  load_preset_rel_file("dataset/examples/demo_acyclic_15x15.txt", "15x15 无环示范图", 0); break;
        case CMD_LOAD_PRESET_BRAID11: load_preset_rel_file("dataset/examples/demo_braided_11x11.txt", "11x11 多环示范图", 0); break;
        case CMD_OPEN_FILE_DIALOG:    open_file_dialog_load(); break;
        case CMD_SAVE_QUICK:          save_file_dialog_action(true); break;
        case CMD_SAVE_FILE_DIALOG:    save_file_dialog_action(false); break;

        case CMD_PLAY_PAUSE:
            if (G.is_playing) stop_playback_timer();
            else start_auto_play();
            break;
        case CMD_STEP_ONCE:
            step_once_action();
            break;
        case CMD_INSTANT_END:
            stop_playback_timer();
            if (ensure_current_trace_ready()) {
                G.current_step = G.trace->step_count;
            }
            break;
        case CMD_RESET_SEARCH:
            reset_search_state(false);
            show_toast("已重置搜索路径、访问标记与统计（迷宫保持不变）", false);
            break;

        case CMD_COMPARE_ALL_C: {
            stop_playback_timer();
            SolveAlgoType ca[2] = { SOLVE_ALGO_BFS, SOLVE_ALGO_DFS };
            SearchTrace *tmp = (SearchTrace *)calloc(1, sizeof(SearchTrace));
            if (tmp) {
                int ran = 0;
                for (int i = 0; i < 2; ++i) {
                    if (run_c_solver(ca[i], &G.maze, tmp) != SEARCH_NOT_IMPLEMENTED) {
                        G.same_maze[i].has_run = true;
                        G.same_maze[i].status = tmp->status;
                        G.same_maze[i].path_length = tmp->path_length;
                        G.same_maze[i].expanded_count = tmp->expanded_count;
                        G.same_maze[i].elapsed_us = tmp->elapsed_us;
                        ran++;
                    }
                }
                free(tmp);
                show_toast(ran > 0 ? "已完成当前迷宫上 BFS / DFS 的同图对比"
                                   : "当前 C 寻路算法未就绪", ran == 0);
            }
            break;
        }

        case CMD_RL_MODE_TOGGLE: G.rl_mode = 1 - G.rl_mode; break;
        case CMD_RL_EP_M100:     G.rl_episodes = clamp_int(G.rl_episodes - 100, 50, 5000); break;
        case CMD_RL_EP_P100:     G.rl_episodes = clamp_int(G.rl_episodes + 100, 50, 5000); break;
        case CMD_RL_ALPHA_M:     G.rl_alpha = (G.rl_alpha > 0.06) ? (G.rl_alpha - 0.05) : 0.05; break;
        case CMD_RL_ALPHA_P:     G.rl_alpha = (G.rl_alpha < 0.85) ? (G.rl_alpha + 0.05) : 0.90; break;
        case CMD_RL_GAMMA_M:     G.rl_gamma = (G.rl_gamma > 0.81) ? (G.rl_gamma - 0.02) : 0.80; break;
        case CMD_RL_GAMMA_P:     G.rl_gamma = (G.rl_gamma < 0.98) ? (G.rl_gamma + 0.02) : 0.99; break;
        case CMD_RL_TOGGLE_HEAT:  G.rl_show_heat = !G.rl_show_heat; break;
        case CMD_RL_TOGGLE_ARROW: G.rl_show_arrows = !G.rl_show_arrows; break;
        case CMD_RL_START_TRAIN:
            reset_search_state(true);
            ensure_current_trace_ready();
            break;

        case CMD_EXP_RUN_ALL:
        case CMD_EXP_RUN_C:
        case CMD_EXP_RUN_RL: {
            if (!G.exp_busy) {
                G.exp_busy = true;
                int mode = (cmd == CMD_EXP_RUN_C) ? 1 : (cmd == CMD_EXP_RUN_RL ? 2 : 0);
                strcpy(G.exp_banner, "⏳ 正在后台运行批量基准与消融实验，窗口保持流畅可操作，请稍候...");
                HANDLE ht = CreateThread(NULL, 0, batch_exp_worker_thread, (LPVOID)(INT_PTR)mode, 0, NULL);
                if (ht) CloseHandle(ht);
            }
            break;
        }

        case CMD_REP_RELOAD:
            reload_report_and_bench_files();
            show_toast("已重新加载《实验报告.md》与最新实验数据表", false);
            break;

        default:
            if (cmd >= CMD_EXP_LOAD_ROW_BASE && cmd < CMD_EXP_LOAD_ROW_BASE + 20) {
                int ridx = cmd - CMD_EXP_LOAD_ROW_BASE;
                if (ridx >= 0 && ridx < G.bench_row_cnt) {
                    load_preset_rel_file(G.bench_rows[ridx].file, G.bench_rows[ridx].label, 0);
                    G.view = VIEW_ARENA;
                }
            } else if (cmd >= CMD_REP_TOC_BASE && cmd < CMD_REP_TOC_BASE + 20) {
                int tidx = cmd - CMD_REP_TOC_BASE;
                if (tidx >= 0 && tidx < G.toc_count) {
                    G.report_scroll_y = G.toc_y_offsets[tidx];
                    if (G.report_scroll_y < 0) G.report_scroll_y = 0;
                }
            }
            break;
    }

    InvalidateRect(G.hwnd, NULL, FALSE);
}

/* ============================================================================
 * 10. Win32 窗口过程 WndProc（双缓冲零闪烁渲染 + 鼠标/滚轮/键盘事件）
 * ============================================================================ */
static void update_slider_from_mouse(int mx) {
    if (G.dragging_scrub && G.trace && G.trace->step_count > 0) {
        int w = G.scrub_bar_rc.right - G.scrub_bar_rc.left;
        if (w > 4) {
            double t = (double)(mx - G.scrub_bar_rc.left) / (double)w;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            stop_playback_timer();
            G.current_step = (int)round(t * G.trace->step_count);
            InvalidateRect(G.hwnd, NULL, FALSE);
        }
    } else if (G.dragging_speed) {
        int w = G.speed_bar_rc.right - G.speed_bar_rc.left;
        if (w > 4) {
            double t = (double)(mx - G.speed_bar_rc.left) / (double)w;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
            G.steps_per_sec = 1 + (int)round(t * 119.0);
            if (G.is_playing) {
                UINT interval = (UINT)(1000 / G.steps_per_sec);
                if (interval < 12) interval = 12;
                SetTimer(G.hwnd, TIMER_ID_PLAYBACK, interval, NULL);
            }
            InvalidateRect(G.hwnd, NULL, FALSE);
        }
    }
}

static int hit_test_hotspot(int mx, int my) {
    POINT pt = { mx, my };
    for (int i = G.hotspot_cnt - 1; i >= 0; --i) {
        if (G.hotspots[i].enabled && PtInRect(&G.hotspots[i].rc, pt)) {
            return G.hotspots[i].id;
        }
    }
    return CMD_NONE;
}

static LRESULT CALLBACK StudioWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1; /* 双缓冲接管全部背景重绘，彻底消除闪烁 */

        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = 1120;
            mmi->ptMinTrackSize.y = 730;
            return 0;
        }

        case WM_TIMER:
            if (wParam == TIMER_ID_PLAYBACK && G.is_playing && G.trace) {
                if (G.current_step < G.trace->step_count) {
                    G.current_step++;
                    if (G.current_step >= G.trace->step_count) {
                        stop_playback_timer();
                    }
                    InvalidateRect(hwnd, NULL, FALSE);
                } else {
                    stop_playback_timer();
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_RL_SOLVE_DONE: {
            G.rl_busy = false;
            char out_f[1024];
            snprintf(out_f, sizeof(out_f), "%s/datas/runtime/rl_result.json", G.project_root);
            if (parse_rl_json_into_state(out_f)) {
                if (G.trace->status == SEARCH_NOT_IMPLEMENTED) {
                    show_toast(G.trace->message, true);
                } else {
                    G.current_step = G.trace->step_count;
                    G.same_maze[2].has_run = true;
                    G.same_maze[2].status = G.trace->status;
                    G.same_maze[2].path_length = G.trace->path_length;
                    G.same_maze[2].expanded_count = G.trace->expanded_count;
                    G.same_maze[2].elapsed_us = G.trace->elapsed_us;
                    show_toast(G.trace->message, G.trace->status != SEARCH_FOUND);
                }
            } else {
                show_toast(G.trace->message[0] ? G.trace->message
                                               : "未能调用 Python RL 脚本（请确认本机已安装 Python 3）", true);
            }
            probe_all_implementations();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        case WM_BATCH_EXP_DONE:
            G.exp_busy = false;
            probe_all_implementations();
            reload_report_and_bench_files();
            show_toast("批量实验执行完毕，数据表已更新！", false);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursorA(NULL, (G.hover_id != CMD_NONE) ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;

        case WM_MOUSEMOVE: {
            int mx = (short)LOWORD(lParam);
            int my = (short)HIWORD(lParam);

            if (G.dragging_scrub || G.dragging_speed) {
                update_slider_from_mouse(mx);
                return 0;
            }

            bool dirty = false;
            int hid = hit_test_hotspot(mx, my);
            if (hid != G.hover_id) {
                G.hover_id = hid;
                dirty = true;
            }

            if (G.view == VIEW_ARENA && G.cell_px > 0) {
                POINT pt = { mx, my };
                int nr = -1, nc = -1;
                if (PtInRect(&G.maze_canvas_rc, pt)) {
                    int c = (mx - G.grid_ox) / G.cell_px;
                    int r = (my - G.grid_oy) / G.cell_px;
                    if (mx >= G.grid_ox && my >= G.grid_oy &&
                        r >= 0 && r < G.maze.height && c >= 0 && c < G.maze.width) {
                        nr = r; nc = c;
                    }
                }
                if (nr != G.hover_r || nc != G.hover_c) {
                    G.hover_r = nr;
                    G.hover_c = nc;
                    dirty = true;
                }
            }
            if (dirty) InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            int mx = (short)LOWORD(lParam);
            int my = (short)HIWORD(lParam);
            int hid = hit_test_hotspot(mx, my);
            G.active_id = hid;
            SetCapture(hwnd);

            if (hid == CMD_SCRUB_BAR) {
                G.dragging_scrub = true;
                update_slider_from_mouse(mx);
            } else if (hid == CMD_SPEED_BAR) {
                G.dragging_speed = true;
                update_slider_from_mouse(mx);
            } else if (hid != CMD_NONE) {
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            int mx = (short)LOWORD(lParam);
            int my = (short)HIWORD(lParam);
            ReleaseCapture();

            if (G.dragging_scrub || G.dragging_speed) {
                G.dragging_scrub = false;
                G.dragging_speed = false;
                G.active_id = CMD_NONE;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            int hid = hit_test_hotspot(mx, my);
            int pressed = G.active_id;
            G.active_id = CMD_NONE;
            if (hid != CMD_NONE && hid == pressed) {
                dispatch_command(hid);
            } else {
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (G.view == VIEW_REPORT) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                int view_h = (G.report_view_rc.bottom - G.report_view_rc.top) - 32;
                int max_sc = G.report_content_h - view_h;
                if (max_sc < 0) max_sc = 0;
                G.report_scroll_y -= (delta / 120) * 56;
                if (G.report_scroll_y < 0) G.report_scroll_y = 0;
                if (G.report_scroll_y > max_sc) G.report_scroll_y = max_sc;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (wParam == VK_ESCAPE) {
                G.view = VIEW_HUB;
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (G.view == VIEW_ARENA) {
                if (wParam == VK_SPACE) dispatch_command(CMD_PLAY_PAUSE);
                else if (wParam == 'N' || wParam == VK_RIGHT) dispatch_command(CMD_STEP_ONCE);
                else if (wParam == 'R') dispatch_command(CMD_RESET_SEARCH);
                else if (wParam >= '1' && wParam <= '3') {
                    select_solver_tab((ArenaSolverTab)(wParam - '1'));
                }
            } else if (G.view == VIEW_REPORT) {
                if (wParam == VK_NEXT)  { G.report_scroll_y += 320; InvalidateRect(hwnd, NULL, FALSE); }
                if (wParam == VK_PRIOR) { G.report_scroll_y -= 320; if (G.report_scroll_y < 0) G.report_scroll_y = 0; InvalidateRect(hwnd, NULL, FALSE); }
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int W = rc.right - rc.left;
            int H = rc.bottom - rc.top;

            if (W > 0 && H > 0) {
                HDC mem = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, W, H);
                HGDIOBJ old_bmp = SelectObject(mem, bmp);

                G.hotspot_cnt = 0;
                fill_solid(mem, rc, theme()->bg_base);
                paint_topbar(mem, W);

                if (G.view == VIEW_HUB)              paint_view_hub(mem, W, H);
                else if (G.view == VIEW_ARENA)       paint_view_arena(mem, W, H);
                else if (G.view == VIEW_EXPERIMENTS) paint_view_experiments(mem, W, H);
                else if (G.view == VIEW_REPORT)      paint_view_report(mem, W, H);

                paint_toast_overlay(mem, W, H);

                BitBlt(hdc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old_bmp);
                DeleteObject(bmp);
                DeleteDC(mem);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            stop_playback_timer();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/* ============================================================================
 * 11. 原生桌面总界面启动入口
 * ============================================================================ */
static HFONT make_ui_font(int height_px, int weight, const wchar_t *face) {
    return CreateFontW(-height_px, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

int launch_native_studio_gui(const char *project_root) {
    /* 启用系统高分屏清晰渲染（不发虚） */
    HMODULE hUser32 = GetModuleHandleA("user32.dll");
    if (hUser32) {
        typedef BOOL (WINAPI *PFN_SetProcessDPIAware)(void);
        PFN_SetProcessDPIAware fnDpi = NULL;
        FARPROC raw_dpi = GetProcAddress(hUser32, "SetProcessDPIAware");
        memcpy(&fnDpi, &raw_dpi, sizeof(fnDpi));
        if (fnDpi) fnDpi();
    }

    memset(&G, 0, sizeof(G));
    snprintf(G.project_root, sizeof(G.project_root), "%s", project_root ? project_root : ".");
    G.dark_mode = true;
    G.view = VIEW_HUB;
    G.gen_algo = GEN_ALGO_BACKTRACKER;
    G.gen_rows = 12;
    G.gen_cols = 12;
    G.gen_seed = 1;
    G.steps_per_sec = 25;
    G.hover_r = -1;
    G.hover_c = -1;

    G.rl_mode = 0;
    G.rl_episodes = 500;
    G.rl_alpha = 0.25;
    G.rl_gamma = 0.96;
    G.rl_seed = 42;
    G.rl_show_heat = true;
    G.rl_show_arrows = true;

    G.trace = (SearchTrace *)calloc(1, sizeof(SearchTrace));
    if (!G.trace) return 1;
    trace_init(G.trace);

    /* 默认加载题面 5x7 有环示例图，保证打开窗口立刻就能看到清晰迷宫 */
    char def_map[1024];
    snprintf(def_map, sizeof(def_map), "%s/dataset/examples/official_loop_5x7.txt", G.project_root);
    Maze init_m;
    if (maze_load_file(&init_m, def_map, NULL, 0)) {
        set_active_maze(&init_m, "dataset/examples/official_loop_5x7.txt");
    } else {
        maze_load_builtin_loop_demo(&init_m);
        set_active_maze(&init_m, "题面有环示例图 (5x7)");
    }

    probe_all_implementations();
    reload_report_and_bench_files();

    G.font_hero  = make_ui_font(23, FW_EXTRABOLD, L"Microsoft YaHei UI");
    G.font_h2    = make_ui_font(18, FW_BOLD,      L"Microsoft YaHei UI");
    G.font_h3    = make_ui_font(15, FW_BOLD,      L"Microsoft YaHei UI");
    G.font_body  = make_ui_font(13, FW_NORMAL,    L"Microsoft YaHei UI");
    G.font_bold  = make_ui_font(13, FW_SEMIBOLD,  L"Microsoft YaHei UI");
    G.font_small = make_ui_font(12, FW_NORMAL,    L"Microsoft YaHei UI");
    G.font_mono        = make_ui_font(13, FW_NORMAL,    L"Consolas");
    G.font_kpi         = make_ui_font(19, FW_BOLD,      L"Consolas");
    G.font_rep_h1      = make_ui_font(30, FW_EXTRABOLD, L"Microsoft YaHei UI");
    G.font_rep_h2      = make_ui_font(24, FW_BOLD,      L"Microsoft YaHei UI");
    G.font_rep_h3      = make_ui_font(20, FW_BOLD,      L"Microsoft YaHei UI");
    G.font_rep_body    = make_ui_font(18, FW_NORMAL,    L"Microsoft YaHei UI");
    G.font_rep_bold    = make_ui_font(18, FW_SEMIBOLD,  L"Microsoft YaHei UI");
    G.font_rep_table   = make_ui_font(16, FW_NORMAL,    L"Microsoft YaHei UI");
    G.font_rep_tbl_hdr = make_ui_font(16, FW_BOLD,      L"Microsoft YaHei UI");
    G.font_rep_mono    = make_ui_font(16, FW_NORMAL,    L"Consolas");

    HINSTANCE hInst = GetModuleHandleW(NULL);
    const wchar_t *CLS_NAME = L"MazeLabNativeStudioWnd";

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = StudioWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconA(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = CLS_NAME;
    RegisterClassExW(&wc);

    int scr_w = GetSystemMetrics(SM_CXSCREEN);
    int scr_h = GetSystemMetrics(SM_CYSCREEN);
    int win_w = (scr_w > 1520) ? 1440 : (scr_w - 60);
    int win_h = (scr_h > 940)  ? 880  : (scr_h - 70);
    if (win_w < 1140) win_w = 1140;
    if (win_h < 740)  win_h = 740;
    int win_x = (scr_w - win_w) / 2;
    int win_y = (scr_h - win_h) / 2;

    HWND hwnd = CreateWindowExW(
        0, CLS_NAME,
        L"MazeLab Studio · 迷宫生成与多策略智能寻路实验平台 (C11 Native Engine + Python RL)",
        WS_OVERLAPPEDWINDOW,
        win_x, win_y, win_w, win_h,
        NULL, NULL, hInst, NULL
    );
    if (!hwnd) {
        free(G.trace);
        return 1;
    }

    G.hwnd = hwnd;
    apply_dwm_titlebar_theme(hwnd, G.dark_mode);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DeleteObject(G.font_hero);
    DeleteObject(G.font_h2);
    DeleteObject(G.font_h3);
    DeleteObject(G.font_body);
    DeleteObject(G.font_bold);
    DeleteObject(G.font_small);
    DeleteObject(G.font_mono);
    DeleteObject(G.font_kpi);
    DeleteObject(G.font_rep_h1);
    DeleteObject(G.font_rep_h2);
    DeleteObject(G.font_rep_h3);
    DeleteObject(G.font_rep_body);
    DeleteObject(G.font_rep_bold);
    DeleteObject(G.font_rep_table);
    DeleteObject(G.font_rep_tbl_hdr);
    DeleteObject(G.font_rep_mono);
    if (G.report_raw) free(G.report_raw);
    free(G.trace);
    return (int)msg.wParam;
}

#else
int launch_native_studio_gui(const char *project_root) {
    (void)project_root;
    return 1;
}
#endif

#include "maze_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#include <sys/time.h>
#endif

FILE *maze_fopen_utf8(const char *utf8_path, const char *mode) {
    if (!utf8_path || !mode) return NULL;
#ifdef _WIN32
    wchar_t wpath[1024];
    wchar_t wmode[16];
    if (MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, 1024) > 0 &&
        MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 16) > 0) {
        FILE *fp = _wfopen(wpath, wmode);
        if (fp) return fp;
    }
#endif
    return fopen(utf8_path, mode);
}

/* 严格按任务书 2.3 节：上、右、下、左 */
const int DR[4] = { -1,  0, +1,  0 };
const int DC[4] = {  0, +1,  0, -1 };
const char *DIR_NAMES[4] = { "UP", "RIGHT", "DOWN", "LEFT" };

/* ============================================================================
 * 1. 确定性随机数生成器 (xorshift32 + SplitMix32 种子预热)
 * ============================================================================ */
void rng_init(MazeRNG *rng, uint32_t seed) {
    if (!rng) return;
    rng->seed = seed;
    /* 使用 SplitMix32 混合初始种子，避免小种子(1,2,3)首步高度相关，且确保 state != 0 */
    uint32_t z = seed + 0x9E3779B9u;
    z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
    z = (z ^ (z >> 13)) * 0xC2B2AE35u;
    z = z ^ (z >> 16);
    if (z == 0) z = 0x6D2B79F5u;
    rng->state = z;
}

uint32_t rng_next(MazeRNG *rng) {
    uint32_t x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

int rng_randint(MazeRNG *rng, int bound) {
    if (bound <= 1) return 0;
    uint32_t ubound = (uint32_t)bound;
    uint32_t threshold = (uint32_t)(-(int32_t)ubound) % ubound;
    for (;;) {
        uint32_t r = rng_next(rng);
        if (r >= threshold) {
            return (int)(r % ubound);
        }
    }
}

void rng_shuffle_ints(MazeRNG *rng, int *arr, int n) {
    if (!rng || !arr || n <= 1) return;
    for (int i = n - 1; i > 0; --i) {
        int j = rng_randint(rng, i + 1);
        int tmp = arr[i];
        arr[i] = arr[j];
        arr[j] = tmp;
    }
}

/* ============================================================================
 * 2. 预置基础数据结构实现（队列、DFS 显式栈、房间栈、最小堆）
 * ============================================================================ */
void queue_init(PointQueue *q) {
    q->head = 0;
    q->tail = 0;
    q->size = 0;
}

bool queue_empty(const PointQueue *q) {
    return q->size == 0;
}

bool queue_push(PointQueue *q, int r, int c) {
    if (q->size >= MAX_CELLS) return false;
    q->data[q->tail].r = r;
    q->data[q->tail].c = c;
    q->tail = (q->tail + 1) % MAX_CELLS;
    q->size++;
    return true;
}

Point queue_pop(PointQueue *q) {
    Point p = { -1, -1 };
    if (q->size <= 0) return p;
    p = q->data[q->head];
    q->head = (q->head + 1) % MAX_CELLS;
    q->size--;
    return p;
}

void dfs_stack_init(DFSStack *s) {
    s->top = -1;
}

bool dfs_stack_empty(const DFSStack *s) {
    return s->top < 0;
}

bool dfs_stack_push(DFSStack *s, int r, int c, int next_dir) {
    if (s->top + 1 >= MAX_CELLS) return false;
    s->top++;
    s->data[s->top].r = r;
    s->data[s->top].c = c;
    s->data[s->top].next_dir = next_dir;
    return true;
}

DFSFrame *dfs_stack_top(DFSStack *s) {
    if (s->top < 0) return NULL;
    return &s->data[s->top];
}

DFSFrame dfs_stack_pop(DFSStack *s) {
    DFSFrame empty = { -1, -1, 4 };
    if (s->top < 0) return empty;
    return s->data[s->top--];
}

void room_stack_init(RoomStack *s) {
    s->top = -1;
}

bool room_stack_empty(const RoomStack *s) {
    return s->top < 0;
}

bool room_stack_push(RoomStack *s, int rr, int cc) {
    if (s->top + 1 >= (MAX_ROOMS * MAX_ROOMS + 5)) return false;
    s->top++;
    s->data[s->top].r = rr;
    s->data[s->top].c = cc;
    return true;
}

Point room_stack_top(const RoomStack *s) {
    Point p = { -1, -1 };
    if (s->top < 0) return p;
    return s->data[s->top];
}

Point room_stack_pop(RoomStack *s) {
    Point p = { -1, -1 };
    if (s->top < 0) return p;
    return s->data[s->top--];
}

static bool pq_less(const PQNode *a, const PQNode *b) {
    if (a->priority != b->priority) return a->priority < b->priority;
    return a->seq < b->seq;
}

void heap_init(MinHeap *h) {
    h->size = 0;
    h->next_seq = 0;
}

bool heap_empty(const MinHeap *h) {
    return h->size == 0;
}

bool heap_push(MinHeap *h, int r, int c, int priority, int g_cost) {
    int cap = MAX_CELLS * 4;
    if (h->size >= cap) return false;
    int idx = h->size++;
    h->data[idx].r = r;
    h->data[idx].c = c;
    h->data[idx].priority = priority;
    h->data[idx].g_cost = g_cost;
    h->data[idx].seq = h->next_seq++;

    while (idx > 0) {
        int parent = (idx - 1) / 2;
        if (pq_less(&h->data[idx], &h->data[parent])) {
            PQNode tmp = h->data[idx];
            h->data[idx] = h->data[parent];
            h->data[parent] = tmp;
            idx = parent;
        } else {
            break;
        }
    }
    return true;
}

PQNode heap_pop(MinHeap *h) {
    PQNode empty = { -1, -1, 0, 0, 0 };
    if (h->size <= 0) return empty;
    PQNode top = h->data[0];
    h->size--;
    if (h->size > 0) {
        h->data[0] = h->data[h->size];
        int idx = 0;
        for (;;) {
            int left = 2 * idx + 1;
            int right = 2 * idx + 2;
            int smallest = idx;
            if (left < h->size && pq_less(&h->data[left], &h->data[smallest])) {
                smallest = left;
            }
            if (right < h->size && pq_less(&h->data[right], &h->data[smallest])) {
                smallest = right;
            }
            if (smallest != idx) {
                PQNode tmp = h->data[idx];
                h->data[idx] = h->data[smallest];
                h->data[smallest] = tmp;
                idx = smallest;
            } else {
                break;
            }
        }
    }
    return top;
}

/* ============================================================================
 * 3. 迷宫初始化与打通辅助
 * ============================================================================ */
void maze_init_full_walls(Maze *maze, int room_rows, int room_cols) {
    memset(maze, 0, sizeof(*maze));
    maze->room_rows = room_rows;
    maze->room_cols = room_cols;
    maze->height = 2 * room_rows + 1;
    maze->width = 2 * room_cols + 1;
    for (int r = 0; r < maze->height; ++r) {
        for (int c = 0; c < maze->width; ++c) {
            maze->grid[r][c] = CELL_WALL;
        }
        maze->grid[r][maze->width] = '\0';
    }
    maze->start_r = 1;
    maze->start_c = 1;
    maze->target_r = 2 * room_rows - 1;
    maze->target_c = 2 * room_cols - 1;
}

void maze_carve_room(Maze *maze, int rr, int cc) {
    if (!maze_room_in_bounds(rr, cc, maze->room_rows, maze->room_cols)) return;
    int r = 2 * rr + 1;
    int c = 2 * cc + 1;
    maze->grid[r][c] = CELL_ROAD;
}

bool maze_carve_passage(Maze *maze, int rr1, int cc1, int rr2, int cc2) {
    if (!maze_room_in_bounds(rr1, cc1, maze->room_rows, maze->room_cols)) return false;
    if (!maze_room_in_bounds(rr2, cc2, maze->room_rows, maze->room_cols)) return false;
    int dr = rr2 - rr1;
    int dc = cc2 - cc1;
    if ((dr < 0 ? -dr : dr) + (dc < 0 ? -dc : dc) != 1) return false;

    int r1 = 2 * rr1 + 1, c1 = 2 * cc1 + 1;
    int r2 = 2 * rr2 + 1, c2 = 2 * cc2 + 1;
    int wr = (r1 + r2) / 2;
    int wc = (c1 + c2) / 2;

    if (maze->grid[r1][c1] == CELL_WALL) maze->grid[r1][c1] = CELL_ROAD;
    if (maze->grid[r2][c2] == CELL_WALL) maze->grid[r2][c2] = CELL_ROAD;
    maze->grid[wr][wc] = CELL_ROAD;
    return true;
}

void maze_place_default_endpoints(Maze *maze) {
    if (maze->height < 3 || maze->width < 3) return;
    maze->start_r = 1;
    maze->start_c = 1;
    maze->target_r = maze->height - 2;
    maze->target_c = maze->width - 2;
    maze->grid[maze->start_r][maze->start_c] = CELL_START;
    maze->grid[maze->target_r][maze->target_c] = CELL_TARGET;
}

/* ============================================================================
 * 4. 地图文件读写与格式校验（严格执行任务书 2.4 节）
 * ============================================================================ */
static void write_err(char *err_buf, size_t err_size, const char *msg) {
    if (err_buf && err_size > 0) {
        snprintf(err_buf, err_size, "%s", msg);
    }
}

bool maze_load_string(Maze *maze, const char *content, char *err_buf, size_t err_size) {
    if (!maze || !content) {
        write_err(err_buf, err_size, "地图内容指针为空");
        return false;
    }

    int H = 0, W = 0;
    int offset = 0;
    if (sscanf(content, "%d %d%n", &H, &W, &offset) != 2) {
        write_err(err_buf, err_size, "首行格式错误：应为两个整数 'H W'");
        return false;
    }
    if (H < MIN_GRID || H > MAX_GRID || W < MIN_GRID || W > MAX_GRID) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, err_size, "地图尺寸超出允许范围 (3 <= H,W <= 101)，当前为 %d x %d", H, W);
        }
        return false;
    }

    const char *p = content + offset;
    /* 跳过首行剩余空白直到换行符 */
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    if (*p == '\n') p++;

    Maze tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.height = H;
    tmp.width = W;
    if ((H % 2 == 1) && (W % 2 == 1) && H >= 5 && W >= 5) {
        tmp.room_rows = (H - 1) / 2;
        tmp.room_cols = (W - 1) / 2;
    }

    int s_count = 0, t_count = 0;
    for (int r = 0; r < H; ++r) {
        if (*p == '\0') {
            if (err_buf && err_size > 0) {
                snprintf(err_buf, err_size, "地图行数不足：声明 %d 行，但在第 %d 行提前结束", H, r + 1);
            }
            return false;
        }
        int c = 0;
        while (*p != '\0' && *p != '\n' && *p != '\r') {
            if (c < W) {
                char ch = *p;
                if (ch != CELL_WALL && ch != CELL_ROAD && ch != CELL_START && ch != CELL_TARGET) {
                    if (err_buf && err_size > 0) {
                        snprintf(err_buf, err_size, "第 %d 行第 %d 列包含非法字符 '%c'（仅允许 #, ., S, T）", r, c, ch);
                    }
                    return false;
                }
                if (r == 0 || r == H - 1 || c == 0 || c == W - 1) {
                    if (ch != CELL_WALL) {
                        if (err_buf && err_size > 0) {
                            snprintf(err_buf, err_size, "外圈边界必须全部为墙 '#'（违规位置: 行 %d, 列 %d）", r, c);
                        }
                        return false;
                    }
                }
                if (ch == CELL_START) {
                    s_count++;
                    tmp.start_r = r;
                    tmp.start_c = c;
                } else if (ch == CELL_TARGET) {
                    t_count++;
                    tmp.target_r = r;
                    tmp.target_c = c;
                }
                tmp.grid[r][c] = ch;
            }
            c++;
            p++;
        }
        if (c != W) {
            if (err_buf && err_size > 0) {
                snprintf(err_buf, err_size, "第 %d 行字符宽度不匹配：声明宽度 %d，实际宽度 %d", r, W, c);
            }
            return false;
        }
        tmp.grid[r][W] = '\0';
        if (*p == '\r') p++;
        if (*p == '\n') p++;
    }

    /* 检查多余非空白行 */
    while (*p != '\0') {
        if (!isspace((unsigned char)*p)) {
            write_err(err_buf, err_size, "地图尾部存在多余的非空白字符或多余行");
            return false;
        }
        p++;
    }

    if (s_count != 1 || t_count != 1) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, err_size, "地图必须恰好包含 1 个起点 S 和 1 个终点 T（当前 S=%d, T=%d）", s_count, t_count);
        }
        return false;
    }

    *maze = tmp;
    write_err(err_buf, err_size, "");
    return true;
}

bool maze_load_file(Maze *maze, const char *filepath, char *err_buf, size_t err_size) {
    if (!filepath || filepath[0] == '\0') {
        write_err(err_buf, err_size, "文件路径为空");
        return false;
    }
    FILE *fp = maze_fopen_utf8(filepath, "rb");
    if (!fp) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, err_size, "无法打开地图文件: %s", filepath);
        }
        return false;
    }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize <= 0 || fsize > 1024 * 1024) {
        fclose(fp);
        write_err(err_buf, err_size, "地图文件大小异常（为空或超过 1MB）");
        return false;
    }
    char *buf = (char *)malloc((size_t)fsize + 1);
    if (!buf) {
        fclose(fp);
        write_err(err_buf, err_size, "内存分配失败");
        return false;
    }
    size_t nread = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    buf[nread] = '\0';

    /* 跳过可选的 UTF-8 BOM */
    const char *text = buf;
    if (nread >= 3 && (unsigned char)buf[0] == 0xEF &&
        (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) {
        text += 3;
    }

    bool ok = maze_load_string(maze, text, err_buf, err_size);
    free(buf);
    return ok;
}

bool maze_save_file(const Maze *maze, const char *filepath, char *err_buf, size_t err_size) {
    if (!maze || maze->height < MIN_GRID || maze->width < MIN_GRID) {
        write_err(err_buf, err_size, "当前没有有效的迷宫可保存");
        return false;
    }
    FILE *fp = maze_fopen_utf8(filepath, "wb");
    if (!fp) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, err_size, "无法写入目标路径: %s", filepath);
        }
        return false;
    }
    fprintf(fp, "%d %d\n", maze->height, maze->width);
    for (int r = 0; r < maze->height; ++r) {
        fwrite(maze->grid[r], 1, (size_t)maze->width, fp);
        fputc('\n', fp);
    }
    fclose(fp);
    write_err(err_buf, err_size, "");
    return true;
}

void maze_load_builtin_loop_demo(Maze *maze) {
    const char *demo =
        "5 7\n"
        "#######\n"
        "#S....#\n"
        "#.###.#\n"
        "#T....#\n"
        "#######\n";
    maze_load_string(maze, demo, NULL, 0);
}

void maze_load_builtin_unreachable_demo(Maze *maze) {
    const char *demo =
        "5 5\n"
        "#####\n"
        "#S#.#\n"
        "#####\n"
        "#.#T#\n"
        "#####\n";
    maze_load_string(maze, demo, NULL, 0);
}

/* ============================================================================
 * 5. 迷宫拓扑分析与路径合法性校验（任务书 2.2 / 4.1 / 5 章）
 * ============================================================================ */
void maze_analyze_topology(const Maze *maze, MazeTopologyStats *stats) {
    memset(stats, 0, sizeof(*stats));
    if (!maze || maze->height < MIN_GRID || maze->width < MIN_GRID) return;

    for (int r = 0; r < maze->height; ++r) {
        for (int c = 0; c < maze->width; ++c) {
            if (maze_is_walkable(maze, r, c)) {
                stats->walkable_cells++;
            }
        }
    }

    /* 检查是否符合标准 (2R+1)x(2C+1) 房间布局：
     * 1) H, W 为奇数且 >= 5
     * 2) 所有奇数行奇数列均为可通行房间中心
     * 3) 所有内部偶数行偶数列均为墙柱 '#' */
    if ((maze->height % 2 == 1) && (maze->width % 2 == 1) &&
        maze->height >= 5 && maze->width >= 5) {
        int R = (maze->height - 1) / 2;
        int C = (maze->width - 1) / 2;
        bool layout_ok = true;

        for (int rr = 0; rr < R && layout_ok; ++rr) {
            for (int cc = 0; cc < C; ++cc) {
                if (!maze_is_walkable(maze, 2 * rr + 1, 2 * cc + 1)) {
                    layout_ok = false;
                    break;
                }
            }
        }
        for (int r = 2; r < maze->height - 1 && layout_ok; r += 2) {
            for (int c = 2; c < maze->width - 1; c += 2) {
                if (maze->grid[r][c] != CELL_WALL) {
                    layout_ok = false;
                    break;
                }
            }
        }

        if (layout_ok) {
            stats->is_standard_room_grid = true;
            stats->room_rows = R;
            stats->room_cols = C;
            stats->total_rooms = R * C;

            /* 统计通道边数 E 与逻辑死胡同数（任务书 4.1：仅与一个相邻房间连通的房间计为一个死胡同） */
            int degree_sum = 0;
            for (int rr = 0; rr < R; ++rr) {
                for (int cc = 0; cc < C; ++cc) {
                    int r = 2 * rr + 1;
                    int c = 2 * cc + 1;
                    int deg = 0;
                    for (int d = 0; d < 4; ++d) {
                        int nrr = rr + DR[d];
                        int ncc = cc + DC[d];
                        if (maze_room_in_bounds(nrr, ncc, R, C)) {
                            int wr = r + DR[d];
                            int wc = c + DC[d];
                            if (maze_is_walkable(maze, wr, wc)) {
                                deg++;
                            }
                        }
                    }
                    degree_sum += deg;
                    if (deg == 1) {
                        stats->dead_end_rooms++;
                    }
                }
            }
            stats->open_passages = degree_sum / 2;

            /* 房间图连通分量遍历（框架内部自检使用，不替代学生搜索算法） */
            bool vis[MAX_ROOMS][MAX_ROOMS];
            memset(vis, 0, sizeof(vis));
            Point q[MAX_ROOMS * MAX_ROOMS + 5];
            int qh = 0, qt = 0;
            vis[0][0] = true;
            q[qt].r = 0;
            q[qt].c = 0;
            qt++;

            while (qh < qt) {
                Point cur = q[qh++];
                int r = 2 * cur.r + 1;
                int c = 2 * cur.c + 1;
                for (int d = 0; d < 4; ++d) {
                    int nrr = cur.r + DR[d];
                    int ncc = cur.c + DC[d];
                    if (maze_room_in_bounds(nrr, ncc, R, C) && !vis[nrr][ncc]) {
                        if (maze_is_walkable(maze, r + DR[d], c + DC[d])) {
                            vis[nrr][ncc] = true;
                            q[qt].r = nrr;
                            q[qt].c = ncc;
                            qt++;
                        }
                    }
                }
            }
            stats->connected_rooms = qt;
            stats->all_rooms_connected = (qt == stats->total_rooms);
            stats->is_acyclic_tree = stats->all_rooms_connected &&
                                     (stats->open_passages == stats->total_rooms - 1);
        }
    }
}

bool maze_validate_path(const Maze *maze, const Point *path, int path_count, char *err_buf, size_t err_size) {
    if (!maze || !path || path_count <= 0) {
        write_err(err_buf, err_size, "路径为空");
        return false;
    }
    if (path[0].r != maze->start_r || path[0].c != maze->start_c) {
        write_err(err_buf, err_size, "路径首格不是起点 S");
        return false;
    }
    if (path[path_count - 1].r != maze->target_r || path[path_count - 1].c != maze->target_c) {
        write_err(err_buf, err_size, "路径末格不是终点 T");
        return false;
    }
    for (int i = 0; i < path_count; ++i) {
        int r = path[i].r;
        int c = path[i].c;
        if (!maze_is_walkable(maze, r, c)) {
            if (err_buf && err_size > 0) {
                snprintf(err_buf, err_size, "路径第 %d 步 (%d, %d) 穿墙或越界", i, r, c);
            }
            return false;
        }
        if (i > 0) {
            int dist = manhattan_dist(path[i - 1].r, path[i - 1].c, r, c);
            if (dist != 1) {
                if (err_buf && err_size > 0) {
                    snprintf(err_buf, err_size, "路径第 %d->%d 步不相邻: (%d,%d)->(%d,%d)",
                             i - 1, i, path[i - 1].r, path[i - 1].c, r, c);
                }
                return false;
            }
        }
    }
    write_err(err_buf, err_size, "");
    return true;
}

/* ============================================================================
 * 6. SearchTrace 追踪器与高精度计时器实现
 * ============================================================================ */
void trace_init(SearchTrace *trace) {
    if (!trace) return;
    memset(trace, 0, sizeof(*trace));
    trace->status = SEARCH_NOT_IMPLEMENTED;
    trace->path_length = -1;
}

void trace_record_expand(SearchTrace *trace, int r, int c) {
    if (!trace) return;
    if (r < 0 || r >= GRID_BUF_SIZE || c < 0 || c >= GRID_BUF_SIZE) return;

    /* 任务书 2.3：扩展格子数是首次实际处理的不同可行走格子数（DFS 回退不重复计数） */
    if (!trace->was_expanded[r][c]) {
        trace->was_expanded[r][c] = true;
        trace->expanded_count++;
        if (trace->step_count < MAX_CELLS) {
            TraceStep *st = &trace->steps[trace->step_count++];
            st->cell.r = r;
            st->cell.c = c;
            st->discovered_count = 0;
        }
    }
}

void trace_record_discover(SearchTrace *trace, int nr, int nc) {
    if (!trace || trace->step_count <= 0) return;
    TraceStep *st = &trace->steps[trace->step_count - 1];
    if (st->discovered_count < 4) {
        st->discovered[st->discovered_count].r = nr;
        st->discovered[st->discovered_count].c = nc;
        st->discovered_count++;
    }
}

void trace_clear_path(SearchTrace *trace) {
    if (!trace) return;
    trace->path_count = 0;
    trace->path_length = -1;
}

bool trace_append_path_cell(SearchTrace *trace, int r, int c) {
    if (!trace || trace->path_count >= MAX_CELLS) return false;
    trace->path[trace->path_count].r = r;
    trace->path[trace->path_count].c = c;
    trace->path_count++;
    trace->path_length = trace->path_count - 1;
    return true;
}

bool trace_reconstruct_path(
    SearchTrace *trace,
    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE],
    int parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE],
    int sr, int sc,
    int tr, int tc
) {
    if (!trace) return false;
    trace_clear_path(trace);

    Point rev[MAX_CELLS];
    int count = 0;
    int cr = tr, cc = tc;

    while (count < MAX_CELLS) {
        if (cr < 0 || cr >= GRID_BUF_SIZE || cc < 0 || cc >= GRID_BUF_SIZE) {
            return false;
        }
        rev[count].r = cr;
        rev[count].c = cc;
        count++;
        if (cr == sr && cc == sc) {
            break;
        }
        int pr = parent_r[cr][cc];
        int pc = parent_c[cr][cc];
        if (pr < 0 || pc < 0) {
            return false;
        }
        cr = pr;
        cc = pc;
    }

    if (count == 0 || rev[count - 1].r != sr || rev[count - 1].c != sc) {
        return false;
    }

    for (int i = count - 1; i >= 0; --i) {
        trace_append_path_cell(trace, rev[i].r, rev[i].c);
    }
    return true;
}

double timer_now_us(void) {
#ifdef _WIN32
    LARGE_INTEGER freq, counter;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart * 1000000.0 / (double)freq.QuadPart;
#else
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec * 1000000.0 + (double)tv.tv_usec;
#endif
}

/* ============================================================================
 * 7. JSON 序列化输出
 * ============================================================================ */
void json_escape_string(const char *src, char *dst, size_t dst_size) {
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 2 < dst_size; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') {
            if (j + 3 >= dst_size) break;
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') {
            if (j + 3 >= dst_size) break;
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r') {
            continue;
        } else if (c == '\t') {
            if (j + 3 >= dst_size) break;
            dst[j++] = '\\';
            dst[j++] = 't';
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

int maze_write_json(const Maze *maze, const MazeTopologyStats *stats, char *buf, size_t buf_size) {
    if (!maze || !buf || buf_size == 0) return 0;
    size_t pos = 0;
    pos += (size_t)snprintf(buf + pos, buf_size - pos,
        "{\"height\":%d,\"width\":%d,\"room_rows\":%d,\"room_cols\":%d,"
        "\"start\":[%d,%d],\"target\":[%d,%d],\"grid\":[",
        maze->height, maze->width, maze->room_rows, maze->room_cols,
        maze->start_r, maze->start_c, maze->target_r, maze->target_c);

    for (int r = 0; r < maze->height && pos + 16 < buf_size; ++r) {
        pos += (size_t)snprintf(buf + pos, buf_size - pos, "%s\"%s\"",
            (r > 0 ? "," : ""), maze->grid[r]);
    }
    pos += (size_t)snprintf(buf + pos, buf_size - pos, "]");

    if (stats) {
        pos += (size_t)snprintf(buf + pos, buf_size - pos,
            ",\"topology\":{"
            "\"is_standard_room_grid\":%s,"
            "\"room_rows\":%d,\"room_cols\":%d,"
            "\"total_rooms\":%d,\"open_passages\":%d,"
            "\"connected_rooms\":%d,"
            "\"all_rooms_connected\":%s,"
            "\"is_acyclic_tree\":%s,"
            "\"dead_end_rooms\":%d,"
            "\"walkable_cells\":%d"
            "}",
            stats->is_standard_room_grid ? "true" : "false",
            stats->room_rows, stats->room_cols,
            stats->total_rooms, stats->open_passages,
            stats->connected_rooms,
            stats->all_rooms_connected ? "true" : "false",
            stats->is_acyclic_tree ? "true" : "false",
            stats->dead_end_rooms,
            stats->walkable_cells);
    }
    pos += (size_t)snprintf(buf + pos, buf_size - pos, "}");
    return (int)pos;
}

static const char *search_status_str(SearchStatus st) {
    switch (st) {
        case SEARCH_FOUND:           return "FOUND";
        case SEARCH_NO_PATH:         return "NO_PATH";
        case SEARCH_LIMIT_REACHED:   return "LIMIT_REACHED";
        case SEARCH_NOT_IMPLEMENTED: return "NOT_IMPLEMENTED";
        default:                     return "INVALID";
    }
}

int trace_write_json(const SearchTrace *trace, const char *algo_name, char *buf, size_t buf_size) {
    if (!trace || !buf || buf_size == 0) return 0;
    char esc_msg[512];
    json_escape_string(trace->message, esc_msg, sizeof(esc_msg));

    size_t pos = 0;
    pos += (size_t)snprintf(buf + pos, buf_size - pos,
        "{\"algorithm\":\"%s\",\"status\":\"%s\",\"status_code\":%d,"
        "\"found\":%s,\"path_length\":%d,\"path_count\":%d,"
        "\"expanded_count\":%d,\"step_count\":%d,"
        "\"elapsed_us\":%.2f,\"path_valid\":%s,\"message\":\"%s\",\"steps\":[",
        algo_name ? algo_name : "unknown",
        search_status_str(trace->status),
        (int)trace->status,
        (trace->status == SEARCH_FOUND) ? "true" : "false",
        trace->path_length,
        trace->path_count,
        trace->expanded_count,
        trace->step_count,
        trace->elapsed_us,
        trace->path_valid ? "true" : "false",
        esc_msg);

    for (int i = 0; i < trace->step_count && pos + 128 < buf_size; ++i) {
        const TraceStep *st = &trace->steps[i];
        pos += (size_t)snprintf(buf + pos, buf_size - pos,
            "%s{\"cell\":[%d,%d],\"disc\":[",
            (i > 0 ? "," : ""), st->cell.r, st->cell.c);
        for (int j = 0; j < st->discovered_count; ++j) {
            pos += (size_t)snprintf(buf + pos, buf_size - pos,
                "%s[%d,%d]", (j > 0 ? "," : ""),
                st->discovered[j].r, st->discovered[j].c);
        }
        pos += (size_t)snprintf(buf + pos, buf_size - pos, "]}");
    }

    pos += (size_t)snprintf(buf + pos, buf_size - pos, "],\"path\":[");
    for (int i = 0; i < trace->path_count && pos + 32 < buf_size; ++i) {
        pos += (size_t)snprintf(buf + pos, buf_size - pos,
            "%s[%d,%d]", (i > 0 ? "," : ""),
            trace->path[i].r, trace->path[i].c);
    }
    pos += (size_t)snprintf(buf + pos, buf_size - pos, "]}");
    return (int)pos;
}

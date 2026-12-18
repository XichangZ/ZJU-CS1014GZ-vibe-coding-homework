#ifndef MAZE_UTILS_H
#define MAZE_UTILS_H

#include <stddef.h>
#include <stdio.h>
#include "maze_types.h"

/* Windows UTF-8 路径兼容文件打开（解决中文文件名在 ANSI fopen 下失败的问题） */
FILE *maze_fopen_utf8(const char *utf8_path, const char *mode);

/* ============================================================================
 * 1. 迷宫初始化与房间辅助操作（供迷宫生成算法使用）
 * ============================================================================ */

/* 将迷宫初始化为 (2R+1)x(2C+1) 全墙网格 '#'，并记录逻辑尺寸 R x C */
void maze_init_full_walls(Maze *maze, int room_rows, int room_cols);

/* 逻辑房间坐标 (rr, cc) [0..R-1, 0..C-1] 转字符网格坐标 (2*rr+1, 2*cc+1) */
static inline Point maze_room_center(int rr, int cc) {
    Point p = { 2 * rr + 1, 2 * cc + 1 };
    return p;
}

/* 判断逻辑房间坐标是否在 [0, R) x [0, C) 范围内 */
static inline bool maze_room_in_bounds(int rr, int cc, int room_rows, int room_cols) {
    return rr >= 0 && rr < room_rows && cc >= 0 && cc < room_cols;
}

/* 判断字符网格坐标是否在 [0, H) x [0, W) 范围内 */
static inline bool maze_cell_in_bounds(const Maze *maze, int r, int c) {
    return r >= 0 && r < maze->height && c >= 0 && c < maze->width;
}

/* 判断字符网格某格是否可通行（'.', 'S', 'T' 均可通行，'#' 为墙不可通行） */
static inline bool maze_is_walkable(const Maze *maze, int r, int c) {
    if (!maze_cell_in_bounds(maze, r, c)) return false;
    char ch = maze->grid[r][c];
    return (ch == CELL_ROAD || ch == CELL_START || ch == CELL_TARGET);
}

/* 将逻辑房间 (rr, cc) 中心格设为道路 '.' */
void maze_carve_room(Maze *maze, int rr, int cc);

/* 打通两个相邻逻辑房间 (rr1, cc1) 与 (rr2, cc2) 及其之间的隔墙格为 '.' */
bool maze_carve_passage(Maze *maze, int rr1, int cc1, int rr2, int cc2);

/* 按任务书 2.2 节规范放置生成图默认起终点：S=(1,1), T=(2R-1, 2C-1) */
void maze_place_default_endpoints(Maze *maze);

/* 计算两点之间的曼哈顿距离 |r1 - r2| + |c1 - c2|（常用作 A* / Greedy 启发函数 h(n)） */
static inline int manhattan_dist(int r1, int c1, int r2, int c2) {
    int dr = r1 - r2;
    int dc = c1 - c2;
    if (dr < 0) dr = -dr;
    if (dc < 0) dc = -dc;
    return dr + dc;
}

/* ============================================================================
 * 2. 地图文件加载、保存与合法性校验（严格遵循任务书 2.4 节）
 * ============================================================================ */

/* 从文本文件加载迷宫；失败时保持原 maze 不变，并在 err_buf 写入中文错误原因 */
bool maze_load_file(Maze *maze, const char *filepath, char *err_buf, size_t err_size);

/* 从内存字符串加载迷宫（用于前端直接导入地图文本）；失败时保持原 maze 不变 */
bool maze_load_string(Maze *maze, const char *content, char *err_buf, size_t err_size);

/* 保存迷宫到文本文件（首行 "H W"，随后 H 行字符） */
bool maze_save_file(const Maze *maze, const char *filepath, char *err_buf, size_t err_size);

/* 内置生成一张 5x7 官方有环示例图（用于未实现生成器时的界面默认预览与自检） */
void maze_load_builtin_loop_demo(Maze *maze);

/* 内置生成一张 5x5 官方不可达示例图 */
void maze_load_builtin_unreachable_demo(Maze *maze);

/* ============================================================================
 * 3. 迷宫拓扑分析与搜索路径自动核验（任务书 4.1 & 第 5 章）
 * ============================================================================ */
void maze_analyze_topology(const Maze *maze, MazeTopologyStats *stats);
bool maze_validate_path(const Maze *maze, const Point *path, int path_count, char *err_buf, size_t err_size);

/* ============================================================================
 * 4. 搜索追踪器 SearchTrace 操作接口（供你在 ##YOUR CODE HERE## 搜索算法中调用）
 * ============================================================================ */

/* 初始化/清空搜索追踪器 */
void trace_init(SearchTrace *trace);

/* 记录【实际处理（扩展）了一个格子 (r, c)】：
 * - 对应任务书“单步”处理的单位，以及“扩展格子数”的统计口径
 * - 若同一格子首次被处理，expanded_count 自动 +1；若重复调用则不会重复计入扩展数 */
void trace_record_expand(SearchTrace *trace, int r, int c);

/* 记录【在处理当前格子时新发现的候选邻居 (nr, nc)】（可选调用，让前端展示青色前沿动画） */
void trace_record_discover(SearchTrace *trace, int nr, int nc);

/* 根据前驱数组 parent_r/parent_c 自动从终点 (tr, tc) 回溯重建 S->T 完整路径并计算 path_length！
 * 约定起点 (sr, sc) 或未访问格的前驱可设为 -1；重建成功返回 true */
bool trace_reconstruct_path(
    SearchTrace *trace,
    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE],
    int parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE],
    int sr, int sc,
    int tr, int tc
);

/* 也可以手动按 S -> ... -> T 顺序逐格追加最终路径节点 */
void trace_clear_path(SearchTrace *trace);
bool trace_append_path_cell(SearchTrace *trace, int r, int c);

/* 高精度微秒计时器 */
double timer_now_us(void);

/* ============================================================================
 * 5. JSON 序列化输出（供桌面 UI 前端与 Python 实验控制器通信）
 * ============================================================================ */
int maze_write_json(const Maze *maze, const MazeTopologyStats *stats, char *buf, size_t buf_size);
int trace_write_json(const SearchTrace *trace, const char *algo_name, char *buf, size_t buf_size);
void json_escape_string(const char *src, char *dst, size_t dst_size);

#endif /* MAZE_UTILS_H */

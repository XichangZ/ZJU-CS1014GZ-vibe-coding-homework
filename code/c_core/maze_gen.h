#ifndef MAZE_GEN_H
#define MAZE_GEN_H

#include "maze_types.h"

/* ============================================================================
 * 迷宫生成模块接口（由你在 maze_gen.c 的 ##YOUR CODE HERE## 中实现核心算法）
 * ============================================================================ */

/* [基础必做 1] 随机回溯迷宫生成 (Randomized Recursive Backtracker / 显式栈) */
GenStatus gen_randomized_backtracker(Maze *maze, int room_rows, int room_cols, uint32_t seed);

/* [基础必做 2] 随机化 Prim 迷宫生成 (随机前沿边版本) */
GenStatus gen_randomized_prim(Maze *maze, int room_rows, int room_cols, uint32_t seed);

/* [自主拓展·选做] 拓展迷宫生成算法（如随机化 Kruskal / 递归分割 / 加环迷宫等） */
GenStatus gen_custom_extension(Maze *maze, int room_rows, int room_cols, uint32_t seed);

/* 统一调度入口（框架调用：含参数校验、计时与起终点检查） */
GenStatus run_c_generator(
    GenAlgoType algo,
    Maze *maze,
    int room_rows,
    int room_cols,
    uint32_t seed,
    double *out_elapsed_us,
    char *err_buf,
    int err_size
);

/* 探测某生成算法是否已由你补充实现（用于总界面状态徽章实时展示） */
bool is_generator_implemented(GenAlgoType algo);
const char *generator_slug(GenAlgoType algo);
const char *generator_display_name(GenAlgoType algo);
bool parse_generator_slug(const char *slug, GenAlgoType *out_algo);

#endif /* MAZE_GEN_H */

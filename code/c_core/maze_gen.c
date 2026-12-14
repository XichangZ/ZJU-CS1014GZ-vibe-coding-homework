#include "maze_gen.h"
#include "maze_utils.h"

#include <stdio.h>
#include <string.h>

/* ============================================================================
 * 文件说明：code/c_core/maze_gen.c —— 迷宫生成策略实现文件（C 语言）
 *
 * 你可以在本文件中补充各生成算法的 ##YOUR CODE HERE## 代码段。
 * 框架已为你准备好以下开箱即用的工具函数（定义见 maze_types.h & maze_utils.h）：
 *   1. 确定性随机数：
 *      - MazeRNG rng; rng_init(&rng, seed);
 *      - rng_randint(&rng, bound)       -> 返回 [0, bound - 1] 均匀随机整数
 *      - rng_shuffle_ints(&rng, arr, n) -> 随机打乱数组（如打乱 {0,1,2,3} 四个方向）
 *   2. 网格与房间打通：
 *      - maze_init_full_walls(maze, room_rows, room_cols); // 初始化 (2R+1)x(2C+1) 全墙 '#'
 *      - maze_carve_room(maze, rr, cc);                    // 将房间 (rr, cc) 中心设为 '.'
 *      - maze_carve_passage(maze, rr1, cc1, rr2, cc2);     // 打通相邻两房间及其中间隔墙为 '.'
 *      - maze_place_default_endpoints(maze);               // 放置 S=(1,1), T=(2R-1, 2C-1)
 *      （你也可以直接读写 maze->grid[2*rr+1][2*cc+1] 字符数组）
 *   3. 预置房间栈与前沿边结构：
 *      - RoomStack st; room_stack_init / push / top / pop / empty
 *      - FrontierEdge { int from_rr, from_cc, to_rr, to_cc; }
 * ============================================================================ */

/* ----------------------------------------------------------------------------
 * [基础必做 1] 随机回溯算法 (Randomized Backtracker)
 * 任务书 2.2 要求：
 *   - 从一个房间（如 (0,0)）出发，随机打通通往未访问相邻房间的墙；
 *   - 没有未访问邻居时退回上一个房间，使用显式栈记录回退过程；
 *   - 最终使所有 R*C 个房间相互连通且无环 (E = R*C - 1)，放置 S=(1,1), T=(2R-1,2C-1)；
 *   - 完成后返回 GEN_OK。
 * ---------------------------------------------------------------------------- */
GenStatus gen_randomized_backtracker(Maze *maze, int room_rows, int room_cols, uint32_t seed) {
    MazeRNG rng;
    rng_init(&rng, seed);
    maze_init_full_walls(maze, room_rows, room_cols);

    /* ##YOUR CODE HERE## (迷宫生成必做 1：随机回溯算法 Randomized Backtracker)
     * 建议步骤：
     * 1. 定义 bool visited[MAX_ROOMS][MAX_ROOMS] = {{false}}; 与 RoomStack stack;
     * 2. 将起始房间 (0, 0) 标记为已访问，调用 maze_carve_room(maze, 0, 0) 并入栈;
     * 3. 当栈非空时：
     *    - 查看栈顶房间 (rr, cc)，收集其上下左右 4 个方向中仍在界内且未访问的邻居房间;
     *    - 若存在未访问邻居：用 rng_randint(&rng, count) 随机选一个 (nrr, ncc)，
     *      调用 maze_carve_passage(maze, rr, cc, nrr, ncc)，标记 visited[nrr][ncc] = true 并入栈;
     *    - 若无未访问邻居：弹出栈顶回退 (room_stack_pop);
     * 4. 循环结束后调用 maze_place_default_endpoints(maze); 并 return GEN_OK;
     */
    bool visited[MAX_ROOMS][MAX_ROOMS] = {{false}};
    RoomStack stack;
    room_stack_init(&stack);
    visited[0][0] = true;
    maze_carve_room(maze,0,0);
    room_stack_push(&stack,0,0);
    while (!room_stack_empty(&stack))
    {
        Point curr = room_stack_top(&stack);
        int rr = curr.r;
        int cc = curr.c;
        Point neighbor[4];
        int count = 0;
        for(int i = 0;i<4;i++){
            int nrr = rr + DR[i];
            int ncc = cc + DC[i];
            if(nrr >= 0 && nrr <= room_rows-1 && ncc>= 0 && ncc<=room_cols-1 && !visited[nrr][ncc]){
                neighbor[count++] = (Point){nrr,ncc};

            }
        }
        if(count){
            Point next = neighbor[rng_randint(&rng,count)];
            maze_carve_passage(maze,rr,cc,next.r,next.c);
            visited[next.r][next.c] = true;
            room_stack_push(&stack,next.r,next.c);
        }else{
            room_stack_pop(&stack);
        }
    }
    maze_place_default_endpoints(maze);
    return GEN_OK;
}

/* ----------------------------------------------------------------------------
 * [基础必做 2] 随机化 Prim 算法（随机前沿边版本）
 * 任务书 2.2 要求：
 *   - 把已访问区域与相邻房间之间的候选通道（前沿边 FrontierEdge）放入一个集合；
 *   - 每次从集合中随机取出一条候选通道（可将选中元素与末尾元素交换后 size-- 实现 O(1) 删除）；
 *   - 若目标相邻房间尚未访问：打通该通道，将新房间标记已访问，并将其通往未访问邻居的候选通道加入集合；
 *   - 若目标相邻房间已经访问：直接丢弃该候选通道（避免成环）；
 *   - 最终所有房间连通且无环 (E = R*C - 1)，放置 S=(1,1), T=(2R-1,2C-1)，返回 GEN_OK。
 * ---------------------------------------------------------------------------- */
GenStatus gen_randomized_prim(Maze *maze, int room_rows, int room_cols, uint32_t seed) {
    MazeRNG rng;
    rng_init(&rng, seed);
    maze_init_full_walls(maze, room_rows, room_cols);

    /* ##YOUR CODE HERE## (迷宫生成必做 2：随机化 Prim 算法 - 随机前沿边版本)
     * 建议步骤：
     * 1. 定义 bool visited[MAX_ROOMS][MAX_ROOMS] = {{false}};
     *    以及静态或堆分配数组 FrontierEdge frontier[MAX_EDGES]; int frontier_size = 0;
     * 2. 从起始房间 (0, 0) 开始：标记 visited[0][0] = true，maze_carve_room(maze, 0, 0)，
     *    将 (0, 0) 通往有效相邻房间的边加入 frontier;
     * 3. 当 frontier_size > 0 时：
     *    - int idx = rng_randint(&rng, frontier_size);
     *    - 取出 e = frontier[idx]，并用 frontier[--frontier_size] 覆盖 frontier[idx];
     *    - 若 !visited[e.to_rr][e.to_cc]：
     *        visited[e.to_rr][e.to_cc] = true;
     *        maze_carve_passage(maze, e.from_rr, e.from_cc, e.to_rr, e.to_cc);
     *        将 (e.to_rr, e.to_cc) 四周未访问邻居的边推入 frontier;
     * 4. 循环结束后调用 maze_place_default_endpoints(maze); 并 return GEN_OK;
     */
    bool visited[MAX_ROOMS][MAX_ROOMS] = {{false}};
    FrontierEdge frontier[MAX_EDGES];
    int frontier_size = 0;
    visited[0][0] = true;
    maze_carve_room(maze,0,0);
    for (int i = 0; i < 4; i++) {
        int nrr = 0 + DR[i];
        int ncc = 0 + DC[i];
        if (nrr >= 0 && nrr < room_rows && ncc >= 0 && ncc < room_cols && !visited[nrr][ncc]) {
            frontier[frontier_size++] = (FrontierEdge){0, 0, nrr, ncc};
        }
    }
    int rr = 0;
    int cc = 0;
    
    while (frontier_size)
    {
        int idx = rng_randint(&rng,frontier_size);
        FrontierEdge e = frontier[idx];
        frontier[idx] = frontier[--frontier_size];
        if(!visited[e.to_rr][e.to_cc]){
            visited[e.to_rr][e.to_cc] = true;
            maze_carve_passage(maze,e.from_rr,e.from_cc,e.to_rr,e.to_cc);
            rr = e.to_rr;
            cc = e.to_cc;
            for(int i = 0;i<4;i++){
            int nrr = rr + DR[i];
            int ncc = cc + DC[i];
            if(nrr>=0 && nrr<=room_rows-1 && ncc>=0 && ncc <= room_cols-1 && !visited[nrr][ncc])
                frontier[frontier_size++] = (FrontierEdge){rr,cc,nrr,ncc};
        }
        }
        
    }
    maze_place_default_endpoints(maze);
        
    return GEN_OK;
}

/* ----------------------------------------------------------------------------
 * [自主拓展·选做] 拓展迷宫生成策略（如随机化 Kruskal / 递归分割 / 加环有环迷宫等）
 * 任务书 2.2 说明：
 *   - 本函数为选做拓展槽位，不实现也不影响基础满分；
 *   - 若实现，可在此编写随机化 Kruskal（并查集）或加环迷宫生成，完成后返回 GEN_OK。
 * ---------------------------------------------------------------------------- */
GenStatus gen_custom_extension(Maze *maze, int room_rows, int room_cols, uint32_t seed) {
    MazeRNG rng;
    rng_init(&rng, seed);
    maze_init_full_walls(maze, room_rows, room_cols);

    /* ##YOUR CODE HERE## (迷宫生成选做拓展：自定义/Kruskal/加环生成算法)
     * 若暂不实现选做拓展，保持返回 GEN_NOT_IMPLEMENTED 即可，界面会自动提示“选做未启用”。
     */
    (void)rng;
    return GEN_NOT_IMPLEMENTED;
}

/* ============================================================================
 * 框架统一调度与探测逻辑（无需修改）
 * ============================================================================ */
GenStatus run_c_generator(
    GenAlgoType algo,
    Maze *maze,
    int room_rows,
    int room_cols,
    uint32_t seed,
    double *out_elapsed_us,
    char *err_buf,
    int err_size
) {
    if (!maze) return GEN_INVALID_PARAM;
    if (room_rows < MIN_ROOMS || room_rows > MAX_ROOMS ||
        room_cols < MIN_ROOMS || room_cols > MAX_ROOMS) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, (size_t)err_size,
                     "房间尺寸 R, C 必须在 [%d, %d] 范围内（当前: %d x %d）",
                     MIN_ROOMS, MAX_ROOMS, room_rows, room_cols);
        }
        return GEN_INVALID_PARAM;
    }

    Maze work;
    double t0 = timer_now_us();
    GenStatus st = GEN_NOT_IMPLEMENTED;

    switch (algo) {
        case GEN_ALGO_BACKTRACKER:
            st = gen_randomized_backtracker(&work, room_rows, room_cols, seed);
            break;
        case GEN_ALGO_PRIM:
            st = gen_randomized_prim(&work, room_rows, room_cols, seed);
            break;
        case GEN_ALGO_KRUSKAL_EXT:
            st = gen_custom_extension(&work, room_rows, room_cols, seed);
            break;
        default:
            st = GEN_INVALID_PARAM;
            break;
    }
    double t1 = timer_now_us();
    if (out_elapsed_us) *out_elapsed_us = (t1 - t0);

    if (st == GEN_NOT_IMPLEMENTED) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, (size_t)err_size,
                     "[%s] 尚未实现：请在 code/c_core/maze_gen.c 的 ##YOUR CODE HERE## 处补充代码后重新编译。",
                     generator_display_name(algo));
        }
        return GEN_NOT_IMPLEMENTED;
    }
    if (st != GEN_OK) {
        if (err_buf && err_size > 0) {
            snprintf(err_buf, (size_t)err_size, "[%s] 生成失败（错误码 %d）",
                     generator_display_name(algo), (int)st);
        }
        return st;
    }

    /* 兜底确保起终点坐标与字符正确同步 */
    if (work.grid[1][1] != CELL_START && work.grid[work.height - 2][work.width - 2] != CELL_TARGET) {
        maze_place_default_endpoints(&work);
    }
    *maze = work;
    if (err_buf && err_size > 0) err_buf[0] = '\0';
    return GEN_OK;
}

bool is_generator_implemented(GenAlgoType algo) {
    Maze probe;
    GenStatus st = run_c_generator(algo, &probe, 2, 2, 1, NULL, NULL, 0);
    return (st == GEN_OK);
}

const char *generator_slug(GenAlgoType algo) {
    switch (algo) {
        case GEN_ALGO_BACKTRACKER: return "backtracker";
        case GEN_ALGO_PRIM:        return "prim";
        case GEN_ALGO_KRUSKAL_EXT: return "custom_ext";
        default:                   return "unknown";
    }
}

const char *generator_display_name(GenAlgoType algo) {
    switch (algo) {
        case GEN_ALGO_BACKTRACKER: return "随机回溯 (Backtracker)";
        case GEN_ALGO_PRIM:        return "随机化 Prim (前沿边)";
        case GEN_ALGO_KRUSKAL_EXT: return "拓展生成器 (Kruskal/自选)";
        default:                   return "未知生成策略";
    }
}

bool parse_generator_slug(const char *slug, GenAlgoType *out_algo) {
    if (!slug || !out_algo) return false;
    if (strcmp(slug, "backtracker") == 0 || strcmp(slug, "dfs") == 0) {
        *out_algo = GEN_ALGO_BACKTRACKER;
        return true;
    }
    if (strcmp(slug, "prim") == 0) {
        *out_algo = GEN_ALGO_PRIM;
        return true;
    }
    if (strcmp(slug, "custom_ext") == 0 || strcmp(slug, "kruskal") == 0) {
        *out_algo = GEN_ALGO_KRUSKAL_EXT;
        return true;
    }
    return false;
}

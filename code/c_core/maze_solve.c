#include "maze_solve.h"
#include "maze_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * 文件说明：code/c_core/maze_solve.c —— 经典迷宫寻路算法实现文件（C 语言）
 *
 * 必读约定（严格对齐《实验任务书》2.3 节评分细则）：
 *   1. 移动方向与考察顺序：
 *      - 只允许四邻接移动，且必须按 DR[0..3] / DC[0..3] 定义的【上、右、下、左】顺序考察邻居！
 *      - 判断某格可通行请用：maze_is_walkable(maze, nr, nc)（'.', 'S', 'T' 均为 true）
 *   2. 搜索过程记录（驱动前端“单步/播放/暂停/统计”）：
 *      - 当实际处理（扩展）格子 (r, c) 时，调用一次：
 *            trace_record_expand(trace, r, c);
 *        （BFS 在取出队首时调用；DFS 在第一次进入一个栈记录时调用，回退再经过不重复计数；
 *          trace_record_expand 内部已自带去重保护，确保 expanded_count 精确等于不同已处理格数）
 *      - 当发现未访问的相邻格子 (nr, nc) 时，可顺带调用：
 *            trace_record_discover(trace, nr, nc); // 让前端高亮青色候选前沿动画
 *   3. 终止与路径回溯：
 *      - 处理到终点 T (maze->target_r, maze->target_c) 后立即停止搜索！
 *      - 若你维护了 parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE] 与 parent_c[...],
 *        只需一行即可完成路径回溯与 path_length (= 路径格子数 - 1) 计算：
 *            trace_reconstruct_path(trace, parent_r, parent_c,
 *                                   maze->start_r, maze->start_c,
 *                                   maze->target_r, maze->target_c);
 *        随后 return SEARCH_FOUND;
 *      - 若队列/栈耗尽仍未到达 T，return SEARCH_NO_PATH;
 * ============================================================================ */

/* ----------------------------------------------------------------------------
 * [基础必做 1] BFS：广度优先搜索
 * 核验基准：在题面 5x7 有环示例图上应返回 SEARCH_FOUND，path_length = 2；
 *           在题面 5x5 不可达示例图上应返回 SEARCH_NO_PATH。
 * ---------------------------------------------------------------------------- */
SearchStatus solve_bfs(const Maze *maze, SearchTrace *trace) {
    /* ##YOUR CODE HERE## (寻路算法必做 1：广度优先搜索 BFS)
     * 建议步骤：
     * 1. 定义 bool visited[GRID_BUF_SIZE][GRID_BUF_SIZE] = {{false}};
     *    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE], parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE];
     *    以及队列 PointQueue q; queue_init(&q);
     * 2. 将起点 (sr, sc) = (maze->start_r, maze->start_c) 标记 visited[sr][sc] = true，
     *    parent_r[sr][sc] = -1; parent_c[sr][sc] = -1; 并 queue_push(&q, sr, sc);
     * 3. 当 !queue_empty(&q) 时：
     *    - Point cur = queue_pop(&q);
     *    - 调用 trace_record_expand(trace, cur.r, cur.c); // 取出队首时处理该格子
     *    - 若 cur 为终点 T (maze->target_r, maze->target_c)：
     *        trace_reconstruct_path(trace, parent_r, parent_c, sr, sc, cur.r, cur.c);
     *        return SEARCH_FOUND;
     *    - 按 d = 0..3 (上、右、下、左) 考察 nr = cur.r + DR[d], nc = cur.c + DC[d]：
     *        若 maze_is_walkable(maze, nr, nc) && !visited[nr][nc]：
     *            visited[nr][nc] = true; // 发现格子时立即标记访问，防止有环图中重复入队
     *            parent_r[nr][nc] = cur.r; parent_c[nr][nc] = cur.c;
     *            trace_record_discover(trace, nr, nc);
     *            queue_push(&q, nr, nc);
     * 4. 队列为空仍未找到终点，return SEARCH_NO_PATH;
     */
    bool visited[GRID_BUF_SIZE][GRID_BUF_SIZE] = {{false}};
    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE];
    int  parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE];
    PointQueue q;
    queue_init(&q);
    int sr = maze -> start_r;
    int sc = maze -> start_c; 
    visited[sr][sc] = true;
    parent_r[sr][sc] = -1;
    parent_c[sr][sc] = -1;
    queue_push(&q,sr,sc);
    while (!queue_empty(&q))
    {
        Point curr = queue_pop(&q);
        trace_record_expand(trace,curr.r,curr.c);
        if(curr.r == maze->target_r && curr.c == maze->target_c){
            trace_reconstruct_path(trace,parent_r,parent_c,sr,sc,curr.r,curr.c);
            return SEARCH_FOUND;
        }
        for(int i = 0;i<4;i++){
            int nr = curr.r + DR[i];
            int nc = curr.c + DC[i];
            if(maze_is_walkable(maze,nr,nc) && !visited[nr][nc]){
                queue_push(&q,nr,nc);
                visited[nr][nc] = true;
                parent_r[nr][nc] = curr.r;
                parent_c[nr][nc] = curr.c;
                trace_record_discover(trace,nr,nc);
            }
        }
    }
    return SEARCH_NO_PATH;
}

/* ----------------------------------------------------------------------------
 * [基础必做 2] DFS：深度优先搜索（显式栈模拟递归）
 * 重点避坑提示（严格对照任务书 2.3 & 2.4 节！）：
 *   - 栈中每条记录 DFSFrame 保存 { r, c, next_dir }，以显式栈精确模拟递归 DFS！
 *   - 当栈顶节点 (r, c) 按 d = frame->next_dir .. 3（上、右、下、左）找到【第一个】未访问可通行邻居 (nr, nc) 时：
 *     应令 frame->next_dir = d + 1，标记 visited[nr][nc] = true，立即将 (nr, nc, 0) 压入栈顶并深入处理！
 *     （注意：不要一次性把 4 个邻居反序/正序全压栈，否则方向考察顺序会偏离递归语义！）
 *   - 核验基准：在题面 5x7 有环示例图上，从 S(1,1) 出发，上(0,1)是墙，右(1,2)可通行，
 *     因此 DFS 会先向右绕外圈抵达 T(3,1)，返回 path_length = 10！（与任务书 2.4 完全一致）
 * ---------------------------------------------------------------------------- */
SearchStatus solve_dfs(const Maze *maze, SearchTrace *trace) {
    /* ##YOUR CODE HERE## (寻路算法必做 2：深度优先搜索 DFS 显式栈)
     * 建议步骤：
     * 1. 定义 bool visited[GRID_BUF_SIZE][GRID_BUF_SIZE] = {{false}};
     *    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE], parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE];
     *    以及显式栈 DFSStack st; dfs_stack_init(&st);
     * 2. 起点 (sr, sc) 标记 visited[sr][sc] = true，压栈 dfs_stack_push(&st, sr, sc, 0)，
     *    首次入栈处理时调用 trace_record_expand(trace, sr, sc);
     *    （若起点即终点则重建路径并 return SEARCH_FOUND）
     * 3. 当 !dfs_stack_empty(&st) 时：
     *    - DFSFrame *top = dfs_stack_top(&st);
     *    - 若 top->r == maze->target_r && top->c == maze->target_c：
     *        trace_reconstruct_path(trace, parent_r, parent_c, sr, sc, top->r, top->c);
     *        return SEARCH_FOUND;
     *    - 若 top->next_dir < 4：
     *        int d = top->next_dir++;
     *        int nr = top->r + DR[d], nc = top->c + DC[d];
     *        若 maze_is_walkable(maze, nr, nc) && !visited[nr][nc]：
     *            visited[nr][nc] = true;
     *            parent_r[nr][nc] = top->r; parent_c[nr][nc] = top->c;
     *            trace_record_discover(trace, nr, nc);
     *            dfs_stack_push(&st, nr, nc, 0);
     *            trace_record_expand(trace, nr, nc); // 首次进入新栈帧时处理该格子
     *    - 否则（top->next_dir >= 4，四个方向均已探索完）：
     *        dfs_stack_pop(&st); // 回退到上一格（注意回退不重复计入扩展格子数）
     * 4. 栈空仍未到达 T，return SEARCH_NO_PATH;
     */
    bool visited[GRID_BUF_SIZE][GRID_BUF_SIZE] = {{false}};
    int parent_r[GRID_BUF_SIZE][GRID_BUF_SIZE];
    int parent_c[GRID_BUF_SIZE][GRID_BUF_SIZE];
    DFSStack stack;
    dfs_stack_init(&stack);
    int sr = maze->start_r;
    int sc = maze->start_c;
    visited[sr][sc] = true;
    parent_r[sr][sc] = -1;
    parent_c[sr][sc] = -1;
    dfs_stack_push(&stack,sr,sc,0);
    trace_record_expand(trace,sr,sc);
    while (!dfs_stack_empty(&stack))
    {
        DFSFrame *top = dfs_stack_top(&stack);
        if(top->r == maze->target_r && top->c == maze->target_c){
            trace_reconstruct_path(trace,parent_r,parent_c,sr,sc,top->r,top->c);
            return SEARCH_FOUND;
        }
        if(top->next_dir<4)
        {
            int d = top->next_dir++;
            int nr = top->r + DR[d];
            int nc = top->c + DC[d];
            if(maze_is_walkable(maze,nr,nc) && !visited[nr][nc]){
                visited[nr][nc] = true;
                trace_record_discover(trace,nr,nc);
                parent_r[nr][nc] = top->r;
                parent_c[nr][nc] = top->c;
                trace_record_expand(trace,nr,nc);
                dfs_stack_push(&stack,nr,nc,0);
            }
        }else{
                dfs_stack_pop(&stack);
            }
    }
    return SEARCH_NO_PATH;
}

/* ----------------------------------------------------------------------------
 * [进阶拓展 1] A* 启发式搜索 (f(n) = g(n) + h(n))
 * 任务书 2.3 说明：
 *   - g(n) 为起点 S 到 n 的实际步数代价，h(n) 可采用到终点 T 的曼哈顿距离 manhattan_dist(...)；
 *   - 需按 A* 自身规则维护 g_score[r][c]（初始化为无穷大）与 closed[r][c]，当发现更优 g 值时更新并入堆 MinHeap；
 *   - 曼哈顿启发在四邻接网格上满足可采纳性与一致性，在有环图上同样保证返回最短路径，且扩展节点通常少于 BFS！
 * ---------------------------------------------------------------------------- */
SearchStatus solve_astar(const Maze *maze, SearchTrace *trace) {
    /* ##YOUR CODE HERE## (寻路算法进阶拓展 1：A* 启发式搜索)
     * 提示：框架已提供最小二叉堆 MinHeap（heap_init / heap_push / heap_pop / heap_empty）
     * 以及 manhattan_dist(r, c, maze->target_r, maze->target_c)。
     * 注意 MinHeap 体积较大，建议写成 static MinHeap heap; 或 malloc 分配。
     */
    (void)maze;
    (void)trace;
    return SEARCH_NOT_IMPLEMENTED;
}

/* ----------------------------------------------------------------------------
 * [进阶拓展 2] 贪心最佳优先搜索 (Greedy Best-First Search, f(n) = h(n))
 * 任务书 2.3 说明：
 *   - 仅根据到目标的估计距离 h(n) = manhattan_dist(r, c, tr, tc) 优先选择节点；
 *   - 用于与 BFS 和 A* 对比“搜索扩展量”与“路径最优性”之间的取舍关系。
 * ---------------------------------------------------------------------------- */
SearchStatus solve_greedy(const Maze *maze, SearchTrace *trace) {
    /* ##YOUR CODE HERE## (寻路算法进阶拓展 2：贪心最佳优先搜索 Greedy Best-First)
     * 提示：使用 MinHeap，以 priority = manhattan_dist(nr, nc, tr, tc) 入堆。
     */
    (void)maze;
    (void)trace;
    return SEARCH_NOT_IMPLEMENTED;
}

/* ============================================================================
 * 框架统一调度、纯算法计时与路径合法性自动校验（无需修改）
 * ============================================================================ */
SearchStatus run_c_solver(SolveAlgoType algo, const Maze *maze, SearchTrace *trace) {
    if (!trace) return SEARCH_INVALID_MAZE;
    trace_init(trace);

    if (!maze || maze->height < MIN_GRID || maze->width < MIN_GRID) {
        trace->status = SEARCH_INVALID_MAZE;
        snprintf(trace->message, sizeof(trace->message), "迷宫数据无效或尚未加载");
        return SEARCH_INVALID_MAZE;
    }

    double t0 = timer_now_us();
    SearchStatus st = SEARCH_NOT_IMPLEMENTED;

    switch (algo) {
        case SOLVE_ALGO_BFS:    st = solve_bfs(maze, trace);    break;
        case SOLVE_ALGO_DFS:    st = solve_dfs(maze, trace);    break;
        case SOLVE_ALGO_ASTAR:  st = solve_astar(maze, trace);  break;
        case SOLVE_ALGO_GREEDY: st = solve_greedy(maze, trace); break;
        default:                st = SEARCH_INVALID_MAZE;       break;
    }
    double t1 = timer_now_us();
    trace->elapsed_us = (t1 - t0);
    trace->status = st;

    if (st == SEARCH_NOT_IMPLEMENTED) {
        snprintf(trace->message, sizeof(trace->message),
                 "[%s] 尚未实现：请在 code/c_core/maze_solve.c 的 ##YOUR CODE HERE## 处补充代码后重新编译。",
                 solver_display_name(algo));
        return st;
    }

    if (st == SEARCH_FOUND) {
        char val_err[192];
        trace->path_valid = maze_validate_path(maze, trace->path, trace->path_count, val_err, sizeof(val_err));
        if (trace->path_valid) {
            trace->path_length = trace->path_count - 1;
            snprintf(trace->message, sizeof(trace->message),
                     "寻路成功！路径长度 = %d 步，共扩展 %d 个格子（耗时 %.1f us）",
                     trace->path_length, trace->expanded_count, trace->elapsed_us);
        } else {
            snprintf(trace->message, sizeof(trace->message),
                     "警告：算法返回 SEARCH_FOUND，但路径校验未通过（%s）", val_err);
        }
    } else if (st == SEARCH_NO_PATH) {
        trace->path_count = 0;
        trace->path_length = -1;
        trace->path_valid = false;
        snprintf(trace->message, sizeof(trace->message),
                 "搜索结束：起点 S 到终点 T 不可达（共扩展 %d 个可达格子，耗时 %.1f us）",
                 trace->expanded_count, trace->elapsed_us);
    } else if (st == SEARCH_LIMIT_REACHED) {
        trace->path_count = 0;
        trace->path_length = -1;
        trace->path_valid = false;
        snprintf(trace->message, sizeof(trace->message),
                 "达到最大步数上限仍未抵达终点（已扩展 %d 格）", trace->expanded_count);
    }

    return st;
}

bool is_solver_implemented(SolveAlgoType algo) {
    Maze demo;
    maze_load_builtin_loop_demo(&demo);
    SearchTrace *probe = (SearchTrace *)calloc(1, sizeof(SearchTrace));
    if (!probe) return false;
    SearchStatus st = run_c_solver(algo, &demo, probe);
    free(probe);
    return (st != SEARCH_NOT_IMPLEMENTED);
}

const char *solver_slug(SolveAlgoType algo) {
    switch (algo) {
        case SOLVE_ALGO_BFS:    return "bfs";
        case SOLVE_ALGO_DFS:    return "dfs";
        case SOLVE_ALGO_ASTAR:  return "astar";
        case SOLVE_ALGO_GREEDY: return "greedy";
        default:                return "unknown";
    }
}

const char *solver_display_name(SolveAlgoType algo) {
    switch (algo) {
        case SOLVE_ALGO_BFS:    return "BFS 广度优先搜索 (C)";
        case SOLVE_ALGO_DFS:    return "DFS 深度优先搜索 (C)";
        case SOLVE_ALGO_ASTAR:  return "A* 启发式搜索 (C)";
        case SOLVE_ALGO_GREEDY: return "Greedy 贪心最佳优先 (C)";
        default:                return "未知求解器";
    }
}

bool parse_solver_slug(const char *slug, SolveAlgoType *out_algo) {
    if (!slug || !out_algo) return false;
    if (strcmp(slug, "bfs") == 0)    { *out_algo = SOLVE_ALGO_BFS;    return true; }
    if (strcmp(slug, "dfs") == 0)    { *out_algo = SOLVE_ALGO_DFS;    return true; }
    if (strcmp(slug, "astar") == 0)  { *out_algo = SOLVE_ALGO_ASTAR;  return true; }
    if (strcmp(slug, "greedy") == 0) { *out_algo = SOLVE_ALGO_GREEDY; return true; }
    return false;
}

#ifndef MAZE_SOLVE_H
#define MAZE_SOLVE_H

#include "maze_types.h"

/* ============================================================================
 * 迷宫求解模块接口（由你在 maze_solve.c 的 ##YOUR CODE HERE## 中实现核心算法）
 * 注意：const Maze *maze 由编译器强制保护，搜索过程绝不会破坏原始墙路字符数据！
 * ============================================================================ */

/* [基础必做 1] 广度优先搜索 (BFS) —— 等权四邻接最短路径 */
SearchStatus solve_bfs(const Maze *maze, SearchTrace *trace);

/* [基础必做 2] 深度优先搜索 (DFS) —— 显式栈模拟递归搜索 */
SearchStatus solve_dfs(const Maze *maze, SearchTrace *trace);

/* [进阶拓展 1] A* 启发式搜索 —— f(n) = g(n) + h(n) */
SearchStatus solve_astar(const Maze *maze, SearchTrace *trace);

/* [进阶拓展 2] 贪心最佳优先搜索 (Greedy Best-First) —— f(n) = h(n) */
SearchStatus solve_greedy(const Maze *maze, SearchTrace *trace);

/* 统一调度入口（框架调用：含 trace 初始化、微秒级纯算法计时与路径合法性自动校验） */
SearchStatus run_c_solver(SolveAlgoType algo, const Maze *maze, SearchTrace *trace);

/* 探测某求解算法是否已由你补充实现（用于总界面状态徽章实时展示） */
bool is_solver_implemented(SolveAlgoType algo);
const char *solver_slug(SolveAlgoType algo);
const char *solver_display_name(SolveAlgoType algo);
bool parse_solver_slug(const char *slug, SolveAlgoType *out_algo);

#endif /* MAZE_SOLVE_H */

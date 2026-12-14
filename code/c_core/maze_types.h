#ifndef MAZE_TYPES_H
#define MAZE_TYPES_H

#include <stdint.h>
#include <stdbool.h>

/* ============================================================================
 * 1. 全局常量与尺寸约束（严格遵循《实验任务书》2.2 ~ 2.4 节）
 *    - 逻辑房间尺寸: 2 <= R, C <= 50
 *    - 字符网格尺寸: H = 2R + 1, W = 2C + 1 (导入地图允许 3 <= H, W <= 101)
 * ============================================================================ */
#define MIN_ROOMS       2
#define MAX_ROOMS       50
#define MIN_GRID        3
#define MAX_GRID        101
#define GRID_BUF_SIZE   105
#define MAX_CELLS       (GRID_BUF_SIZE * GRID_BUF_SIZE)
#define MAX_EDGES       (MAX_ROOMS * MAX_ROOMS * 4)

/* 地图字符定义 */
#define CELL_WALL       '#'
#define CELL_ROAD       '.'
#define CELL_START      'S'
#define CELL_TARGET     'T'

/* 四邻接移动方向：必须严格按【上、右、下、左】顺序考察邻居（任务书 2.3 节） */
typedef enum {
    DIR_UP    = 0,  /* (-1,  0) 上 */
    DIR_RIGHT = 1,  /* ( 0, +1) 右 */
    DIR_DOWN  = 2,  /* (+1,  0) 下 */
    DIR_LEFT  = 3   /* ( 0, -1) 左 */
} Direction;

extern const int DR[4]; /* {-1,  0, +1,  0} */
extern const int DC[4]; /* { 0, +1,  0, -1} */
extern const char *DIR_NAMES[4];

/* ============================================================================
 * 2. 核心迷宫与拓扑统计数据结构
 * ============================================================================ */
typedef struct {
    int r;
    int c;
} Point;

typedef struct {
    int height;                               /* H: 字符地图行数 (3 <= H <= 101) */
    int width;                                /* W: 字符地图列数 (3 <= W <= 101) */
    int room_rows;                            /* R: 逻辑房间行数 (导入非标准图时为 0) */
    int room_cols;                            /* C: 逻辑房间列数 (导入非标准图时为 0) */
    char grid[GRID_BUF_SIZE][GRID_BUF_SIZE];  /* 原始字符网格 '#', '.', 'S', 'T' */
    int start_r;                              /* 起点 S 行坐标 (0-indexed) */
    int start_c;                              /* 起点 S 列坐标 (0-indexed) */
    int target_r;                             /* 终点 T 行坐标 (0-indexed) */
    int target_c;                             /* 终点 T 列坐标 (0-indexed) */
} Maze;

/* 迷宫拓扑体检结果（用于验证 2.2 无环连通性及统计 4.1 死胡同数） */
typedef struct {
    bool is_standard_room_grid; /* 是否符合 (2R+1)x(2C+1) 房间布局 */
    int room_rows;              /* R */
    int room_cols;              /* C */
    int total_rooms;            /* V = R * C */
    int open_passages;          /* E: 相邻房间之间打通的通道数 */
    int connected_rooms;        /* 从 (1,1) 房间出发可达的房间总数 */
    bool all_rooms_connected;   /* connected_rooms == total_rooms */
    bool is_acyclic_tree;       /* all_rooms_connected && (E == V - 1) */
    int dead_end_rooms;         /* 逻辑死胡同数：仅与 1 个相邻房间连通的房间数 */
    int walkable_cells;         /* 字符网格中非 '#' 的可通行总格数 */
} MazeTopologyStats;

/* ============================================================================
 * 3. 状态返回码定义
 * ============================================================================ */
typedef enum {
    GEN_OK              =  0,   /* 生成成功 */
    GEN_NOT_IMPLEMENTED = -1,   /* 待补充 ##YOUR CODE HERE## */
    GEN_INVALID_PARAM   = -2    /* 参数不合法 */
} GenStatus;

typedef enum {
    GEN_ALGO_BACKTRACKER = 0,   /* 基础必做 1：随机回溯 */
    GEN_ALGO_PRIM        = 1,   /* 基础必做 2：随机化 Prim（随机前沿边） */
    GEN_ALGO_KRUSKAL_EXT = 2    /* 自主拓展（选做）：随机化 Kruskal / 自选策略 */
} GenAlgoType;

typedef enum {
    SEARCH_FOUND           =  0, /* 找到从 S 到 T 的合法路径 */
    SEARCH_NO_PATH         =  1, /* 穷尽可达区域，确认不可达 */
    SEARCH_LIMIT_REACHED   =  2, /* 达到步数上限仍未抵达终点 */
    SEARCH_NOT_IMPLEMENTED = -1, /* 待补充 ##YOUR CODE HERE## */
    SEARCH_INVALID_MAZE    = -2  /* 迷宫结构非法 */
} SearchStatus;

typedef enum {
    SOLVE_ALGO_BFS    = 0,      /* 基础必做 1：广度优先搜索 (BFS) */
    SOLVE_ALGO_DFS    = 1,      /* 基础必做 2：深度优先搜索 (DFS 显式栈) */
    SOLVE_ALGO_ASTAR  = 2,      /* 进阶拓展 1：A* 启发式搜索 */
    SOLVE_ALGO_GREEDY = 3       /* 进阶拓展 2：贪心最佳优先搜索 */
} SolveAlgoType;

/* ============================================================================
 * 4. 搜索过程追踪结构 SearchTrace（支撑前端“单步/播放/暂停/重置”与指标核验）
 *    - 每调用一次 trace_record_expand() 代表【单步处理了一个尚未处理的格子】
 *    - 搜索过程绝不修改 const Maze *maze 的原始墙路数组（编译器级 const 保护）
 * ============================================================================ */
typedef struct {
    Point cell;                 /* 本步实际处理（扩展）的格子 */
    Point discovered[4];        /* 本步处理该格子时新发现的邻居（用于前端前沿高亮） */
    int discovered_count;
} TraceStep;

typedef struct {
    SearchStatus status;
    TraceStep steps[MAX_CELLS]; /* 按时间顺序记录每一次格子扩展事件 */
    int step_count;             /* 总步数 */
    int expanded_count;         /* 扩展格子数（首次实际处理的不同可行走格子数，含 S 和被处理的 T） */
    bool was_expanded[GRID_BUF_SIZE][GRID_BUF_SIZE]; /* 防止同一格子被重复计入扩展数 */

    Point path[MAX_CELLS];      /* 最终从 S 到 T 的路径序列: path[0]=S, ..., path[path_count-1]=T */
    int path_count;             /* 路径上的格子总数 */
    int path_length;            /* 路径长度 = 移动次数 = path_count - 1（未找到时为 -1） */

    double elapsed_us;          /* 纯算法计算耗时（微秒，不含任何绘图与动画等待） */
    bool path_valid;            /* 框架自动校验路径是否合法（连续四邻接、不穿墙、起止为 S/T） */
    char message[256];          /* 状态说明或错误提示 */
} SearchTrace;

/* ============================================================================
 * 5. 确定性随机数生成器 MazeRNG（保证跨平台同种子 100% 复现同一张迷宫）
 * ============================================================================ */
typedef struct {
    uint32_t state;
    uint32_t seed;
} MazeRNG;

void rng_init(MazeRNG *rng, uint32_t seed);
uint32_t rng_next(MazeRNG *rng);
int rng_randint(MazeRNG *rng, int bound);           /* 均匀返回 [0, bound - 1] */
void rng_shuffle_ints(MazeRNG *rng, int *arr, int n); /* Fisher-Yates 随机洗牌 */

/* ============================================================================
 * 6. 预置基础数据结构工具箱（供你在 ##YOUR CODE HERE## 中直接选用，也可自建）
 * ============================================================================ */

/* 6.1 循环队列（适用于 BFS） */
typedef struct {
    Point data[MAX_CELLS];
    int head;
    int tail;
    int size;
} PointQueue;

void queue_init(PointQueue *q);
bool queue_empty(const PointQueue *q);
bool queue_push(PointQueue *q, int r, int c);
Point queue_pop(PointQueue *q);

/* 6.2 DFS 显式栈（适用于任务书 2.3 节：每条记录保存当前位置和下一待检查方向） */
typedef struct {
    int r;
    int c;
    int next_dir; /* 下一次待检查的方向索引 0..3 (4 表示 4 个方向均已检查完毕) */
} DFSFrame;

typedef struct {
    DFSFrame data[MAX_CELLS];
    int top; /* 栈顶索引，空栈时为 -1 */
} DFSStack;

void dfs_stack_init(DFSStack *s);
bool dfs_stack_empty(const DFSStack *s);
bool dfs_stack_push(DFSStack *s, int r, int c, int next_dir);
DFSFrame *dfs_stack_top(DFSStack *s);
DFSFrame dfs_stack_pop(DFSStack *s);

/* 6.3 房间栈与前沿边结构（适用于随机回溯生成与随机化 Prim 生成） */
typedef struct {
    Point data[MAX_ROOMS * MAX_ROOMS + 5];
    int top;
} RoomStack;

void room_stack_init(RoomStack *s);
bool room_stack_empty(const RoomStack *s);
bool room_stack_push(RoomStack *s, int rr, int cc);
Point room_stack_top(const RoomStack *s);
Point room_stack_pop(RoomStack *s);

typedef struct {
    int from_rr; /* 已访问房间逻辑行 (0 .. R-1) */
    int from_cc; /* 已访问房间逻辑列 (0 .. C-1) */
    int to_rr;   /* 相邻目标房间逻辑行 (0 .. R-1) */
    int to_cc;   /* 相邻目标房间逻辑列 (0 .. C-1) */
} FrontierEdge;

/* 6.4 最小二叉堆优先队列（适用于 A* 与 Greedy 最佳优先搜索） */
typedef struct {
    int r;
    int c;
    int priority; /* A*: f(n)=g(n)+h(n); Greedy: f(n)=h(n) */
    int g_cost;   /* 起点 S 到当前节点的实际步数 g(n) */
    int seq;      /* 入堆序号（用于相同优先级时的稳定平局决胜） */
} PQNode;

typedef struct {
    PQNode data[MAX_CELLS * 4];
    int size;
    int next_seq;
} MinHeap;

void heap_init(MinHeap *h);
bool heap_empty(const MinHeap *h);
bool heap_push(MinHeap *h, int r, int c, int priority, int g_cost);
PQNode heap_pop(MinHeap *h);

#endif /* MAZE_TYPES_H */

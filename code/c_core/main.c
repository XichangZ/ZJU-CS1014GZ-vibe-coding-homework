#include "maze_types.h"
#include "maze_utils.h"
#include "maze_gen.h"
#include "maze_solve.h"
#include "server_win.h"
#include "gui_win32.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* 自动探测工程根目录（兼容从根目录、code/ 目录或双击 exe 启动） */
static void detect_project_root(const char *argv0, char *out_root, size_t out_size) {
    const char *candidates[3] = { ".", "..", "../.." };
    for (int i = 0; i < 3; ++i) {
        char probe[512];
        snprintf(probe, sizeof(probe), "%s/tasks", candidates[i]);
        FILE *f1 = NULL;
        char probe2[512];
        snprintf(probe2, sizeof(probe2), "%s/code/c_core/maze_types.h", candidates[i]);
        f1 = fopen(probe2, "rb");
        if (f1) {
            fclose(f1);
            snprintf(out_root, out_size, "%s", candidates[i]);
            return;
        }
    }

#ifdef _WIN32
    char exe_path[MAX_PATH] = "";
    if (GetModuleFileNameA(NULL, exe_path, MAX_PATH) > 0) {
        char *slash = strrchr(exe_path, '\\');
        if (slash) {
            *slash = '\0'; /* exe 所在目录，通常为 <root>/code */
            char probe[512];
            snprintf(probe, sizeof(probe), "%s/../code/c_core/maze_types.h", exe_path);
            FILE *fp = fopen(probe, "rb");
            if (fp) {
                fclose(fp);
                snprintf(out_root, out_size, "%s/..", exe_path);
                return;
            }
        }
    }
#endif
    (void)argv0;
    snprintf(out_root, out_size, ".");
}

/* ============================================================================
 * 框架自动化自检套件 (--selftest)
 *   - 校验地图解析、异常拦截、确定性随机数、路径验证器；
 *   - 自动探测各 ##YOUR CODE HERE## 模块完成进度，若已实现则直接验证正确性！
 * ============================================================================ */
static int run_selftest(const char *project_root) {
    printf("[SelfTest] 开始运行 MazeLab C 核心框架自检...\n");
    int failures = 0;

    /* 0. 校验 dataset/examples/ 下的全部示例地图文件格式与拓扑属性 */
    const char *ex_files[4] = {
        "dataset/examples/official_loop_5x7.txt",
        "dataset/examples/official_unreachable_5x5.txt",
        "dataset/examples/demo_acyclic_15x15.txt",
        "dataset/examples/demo_braided_11x11.txt"
    };
    for (int i = 0; i < 4; ++i) {
        char fpath[1024], ferr[256] = "";
        snprintf(fpath, sizeof(fpath), "%s/%s", project_root, ex_files[i]);
        Maze em;
        if (!maze_load_file(&em, fpath, ferr, sizeof(ferr))) {
            printf("  [FAIL] 示例地图 %s 解析失败: %s\n", ex_files[i], ferr);
            failures++;
        } else {
            MazeTopologyStats et;
            maze_analyze_topology(&em, &et);
            printf("  [PASS] 示例地图 %-42s -> %dx%d (连通房间=%d/%d, 通道E=%d, 无环树=%s, 死胡同=%d)\n",
                   ex_files[i], em.height, em.width, et.connected_rooms, et.total_rooms,
                   et.open_passages, et.is_acyclic_tree ? "是" : "否", et.dead_end_rooms);
        }
    }

    /* 1. 地图解析与非法地图防御检查 */
    Maze loop_m, unreach_m, bad_m;
    maze_load_builtin_loop_demo(&loop_m);
    maze_load_builtin_unreachable_demo(&unreach_m);

    if (loop_m.height != 5 || loop_m.width != 7 || loop_m.start_r != 1 || loop_m.target_r != 3) {
        printf("  [FAIL] 内置 5x7 有环图解析尺寸或起终点错误\n");
        failures++;
    } else {
        printf("  [PASS] 5x7 有环图解析与起终点定位正确: S=(%d,%d), T=(%d,%d)\n",
               loop_m.start_r, loop_m.start_c, loop_m.target_r, loop_m.target_c);
    }

    char err[256] = "";
    if (maze_load_string(&bad_m, "5 5\n#####\n#S..#\n#...#\n#...#\n#####\n", err, sizeof(err))) {
        printf("  [FAIL] 缺少终点 T 的非法地图未被拦截\n");
        failures++;
    } else {
        printf("  [PASS] 非法地图（缺终点 T）成功拦截: %s\n", err);
    }

    if (maze_load_string(&bad_m, "5 5\n##.##\n#S..#\n#...#\n#..T#\n#####\n", err, sizeof(err))) {
        printf("  [FAIL] 外圈破损的非法地图未被拦截\n");
        failures++;
    } else {
        printf("  [PASS] 非法地图（外圈非墙）成功拦截: %s\n", err);
    }

    /* 2. 确定性 RNG 复现检查 */
    MazeRNG r1, r2;
    rng_init(&r1, 2026);
    rng_init(&r2, 2026);
    bool rng_same = true;
    for (int i = 0; i < 32; ++i) {
        if (rng_randint(&r1, 100) != rng_randint(&r2, 100)) rng_same = false;
    }
    if (!rng_same) {
        printf("  [FAIL] 确定性 RNG 同种子输出不一致\n");
        failures++;
    } else {
        printf("  [PASS] 确定性 RNG 同种子跨调用 100%% 复现通过\n");
    }

    /* 3. 探测生成器与求解器实现状态（仅核验已启用的核心必做模块） */
    GenAlgoType gens[2] = { GEN_ALGO_BACKTRACKER, GEN_ALGO_PRIM };
    for (int i = 0; i < 2; ++i) {
        Maze gm;
        GenStatus gst = run_c_generator(gens[i], &gm, 10, 10, 1, NULL, NULL, 0);
        if (gst == GEN_NOT_IMPLEMENTED) {
            printf("  [TODO] 生成器 %-28s -> 待补充 (##YOUR CODE HERE##)\n", generator_display_name(gens[i]));
        } else if (gst == GEN_OK) {
            MazeTopologyStats ts;
            maze_analyze_topology(&gm, &ts);
            if (!ts.all_rooms_connected || !ts.is_acyclic_tree) {
                printf("  [FAIL] 基础生成器 %s 未满足连通无环树要求 (connected=%d/%d, E=%d)\n",
                       generator_display_name(gens[i]), ts.connected_rooms, ts.total_rooms, ts.open_passages);
                failures++;
            } else {
                printf("  [PASS] 生成器 %-28s -> 已实现且拓扑校验通过 (V=%d, E=%d, 死胡同=%d)\n",
                       generator_display_name(gens[i]), ts.total_rooms, ts.open_passages, ts.dead_end_rooms);
            }
        }
    }

    SearchTrace *tr = (SearchTrace *)calloc(1, sizeof(SearchTrace));
    SolveAlgoType sols[2] = { SOLVE_ALGO_BFS, SOLVE_ALGO_DFS };
    for (int i = 0; i < 2; ++i) {
        SearchStatus sst = run_c_solver(sols[i], &loop_m, tr);
        if (sst == SEARCH_NOT_IMPLEMENTED) {
            printf("  [TODO] 求解器 %-28s -> 待补充 (##YOUR CODE HERE##)\n", solver_display_name(sols[i]));
        } else {
            bool ok = (sst == SEARCH_FOUND && tr->path_valid);
            if (sols[i] == SOLVE_ALGO_BFS && tr->path_length != 2) ok = false;
            if (sols[i] == SOLVE_ALGO_DFS && tr->path_length != 10) ok = false;

            SearchTrace *tr_un = (SearchTrace *)calloc(1, sizeof(SearchTrace));
            SearchStatus ust = run_c_solver(sols[i], &unreach_m, tr_un);
            if (ust != SEARCH_NO_PATH) ok = false;
            free(tr_un);

            if (!ok) {
                printf("  [FAIL] 求解器 %s 在官方示例图上结果异常 (有环图 length=%d, valid=%d; 不可达状态=%d)\n",
                       solver_display_name(sols[i]), tr->path_length, tr->path_valid, (int)ust);
                failures++;
            } else {
                printf("  [PASS] 求解器 %-28s -> 有环图(len=%d, exp=%d) & 不可达图核验全部通过！\n",
                       solver_display_name(sols[i]), tr->path_length, tr->expanded_count);
            }
        }
    }
    free(tr);

    /* 4. 校验实验总报告 UTF-8 中文路径可直接被试验台读取 */
    char rep_probe[1024];
    snprintf(rep_probe, sizeof(rep_probe), "%s/report/实验报告.md", project_root);
    FILE *rfp = maze_fopen_utf8(rep_probe, "rb");
    if (!rfp) {
        snprintf(rep_probe, sizeof(rep_probe), "%s/实验报告.md", project_root);
        rfp = maze_fopen_utf8(rep_probe, "rb");
    }
    if (rfp) {
        fseek(rfp, 0, SEEK_END);
        long rsz = ftell(rfp);
        fclose(rfp);
        printf("  [PASS] 实验总报告 UTF-8 路径读取成功 (%ld bytes): %s\n", rsz, rep_probe);
    } else {
        printf("  [INFO] 未检测到本地实验报告文件（若在无 report/ 仓库中运行，界面将自动回退 datas/experiment_tables.md）\n");
    }

    printf("[SelfTest] 自检结束：%s（失败项 = %d）\n", (failures == 0 ? "框架运行正常" : "存在待修复项"), failures);
    return (failures == 0 ? 0 : 1);
}

/* ============================================================================
 * 命令行接口说明：
 *   1. maze_studio.exe                        -> 启动本地服务并弹出高颜值独立桌面总界面
 *   2. maze_studio.exe --headless [--port N]  -> 仅启动本地后台服务（不自动弹窗）
 *   3. maze_studio.exe --selftest             -> 运行自动化单元测试与 ##YOUR CODE HERE## 进度体检
 *   4. maze_studio.exe --benchmark            -> 运行第 4 章 12 张地图 C 算法批量实验
 *   5. maze_studio.exe --cli-gen <algo> <R> <C> <seed> <out.txt>
 *   6. maze_studio.exe --cli-solve <algo> <map.txt> [out.json]
 * ============================================================================ */
int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    char project_root[512];
    detect_project_root(argv[0], project_root, sizeof(project_root));

    if (argc >= 2 && strcmp(argv[1], "--selftest") == 0) {
        return run_selftest(project_root);
    }

    if (argc >= 2 && strcmp(argv[1], "--benchmark") == 0) {
        char msg[256] = "";
        bool ok = run_c_benchmark_suite(project_root, msg, sizeof(msg));
        printf("%s\n", msg);
        return ok ? 0 : 1;
    }

    if (argc >= 7 && strcmp(argv[1], "--cli-gen") == 0) {
        GenAlgoType algo;
        if (!parse_generator_slug(argv[2], &algo)) {
            fprintf(stderr, "{\"ok\":false,\"error\":\"未知生成策略 %s\"}\n", argv[2]);
            return 2;
        }
        if (algo == GEN_ALGO_KRUSKAL_EXT) {
            fprintf(stderr, "{\"ok\":false,\"error\":\"该选做生成策略已关闭: %s\"}\n", argv[2]);
            return 2;
        }
        int R = atoi(argv[3]);
        int C = atoi(argv[4]);
        uint32_t seed = (uint32_t)strtoul(argv[5], NULL, 10);
        const char *out_file = argv[6];

        Maze m;
        double elapsed_us = 0.0;
        char err[256] = "";
        GenStatus st = run_c_generator(algo, &m, R, C, seed, &elapsed_us, err, sizeof(err));
        if (st != GEN_OK) {
            printf("{\"ok\":false,\"status_code\":%d,\"error\":\"%s\"}\n", (int)st, err);
            return (st == GEN_NOT_IMPLEMENTED) ? 10 : 1;
        }
        if (!maze_save_file(&m, out_file, err, sizeof(err))) {
            printf("{\"ok\":false,\"error\":\"%s\"}\n", err);
            return 1;
        }
        MazeTopologyStats topo;
        maze_analyze_topology(&m, &topo);
        printf("{\"ok\":true,\"generator\":\"%s\",\"room_rows\":%d,\"room_cols\":%d,\"seed\":%u,"
               "\"elapsed_us\":%.2f,\"dead_end_rooms\":%d,\"all_connected\":%s,\"is_acyclic\":%s}\n",
               generator_slug(algo), R, C, seed, elapsed_us,
               topo.dead_end_rooms,
               topo.all_rooms_connected ? "true" : "false",
               topo.is_acyclic_tree ? "true" : "false");
        return 0;
    }

    if (argc >= 4 && strcmp(argv[1], "--cli-solve") == 0) {
        SolveAlgoType algo;
        if (!parse_solver_slug(argv[2], &algo)) {
            fprintf(stderr, "{\"ok\":false,\"error\":\"未知求解算法 %s\"}\n", argv[2]);
            return 2;
        }
        if (algo == SOLVE_ALGO_ASTAR || algo == SOLVE_ALGO_GREEDY) {
            fprintf(stderr, "{\"ok\":false,\"error\":\"该选做求解算法已关闭: %s\"}\n", argv[2]);
            return 2;
        }
        Maze m;
        char err[256] = "";
        if (!maze_load_file(&m, argv[3], err, sizeof(err))) {
            printf("{\"ok\":false,\"error\":\"%s\"}\n", err);
            return 1;
        }
        SearchTrace *trace = (SearchTrace *)calloc(1, sizeof(SearchTrace));
        if (!trace) return 1;
        run_c_solver(algo, &m, trace);

        size_t buf_sz = 4 * 1024 * 1024;
        char *jbuf = (char *)malloc(buf_sz);
        if (!jbuf) {
            free(trace);
            return 1;
        }
        trace_write_json(trace, solver_slug(algo), jbuf, buf_sz);

        if (argc >= 5) {
            FILE *fp = fopen(argv[4], "wb");
            if (fp) {
                fputs(jbuf, fp);
                fclose(fp);
            }
        } else {
            puts(jbuf);
        }

        int rc = (trace->status == SEARCH_NOT_IMPLEMENTED) ? 10 : 0;
        free(jbuf);
        free(trace);
        return rc;
    }

    bool use_web_mode = false;
    bool auto_open = true;
    int port = 18080;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--web") == 0) {
            use_web_mode = true;
        } else if (strcmp(argv[i], "--headless") == 0 || strcmp(argv[i], "--no-open") == 0) {
            use_web_mode = true;
            auto_open = false;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        }
    }

    if (use_web_mode) {
        return start_studio_server(project_root, port, auto_open);
    }

    /* 默认直接启动纯 C 原生双缓冲高颜值桌面窗口（零浏览器依赖、零端口依赖、跨机器直接运行） */
    return launch_native_studio_gui(project_root);
}

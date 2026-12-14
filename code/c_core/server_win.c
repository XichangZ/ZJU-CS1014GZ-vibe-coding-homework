#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <direct.h>
#endif

#include "server_win.h"
#include "maze_utils.h"
#include "maze_gen.h"
#include "maze_solve.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define HTTP_RESP_BUF_SIZE (4 * 1024 * 1024) /* 4 MB 响应缓冲区，足以容纳 101x101 完整单步轨迹与 RL 热力图 */

/* ============================================================================
 * 1. 轻量级 JSON 字段提取与文件读取工具
 * ============================================================================ */
static bool json_find_key_value(const char *json, const char *key, const char **out_val) {
    if (!json || !key) return false;
    char pattern[128];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    while (p) {
        const char *after = p + strlen(pattern);
        while (*after && isspace((unsigned char)*after)) after++;
        if (*after == ':') {
            after++;
            while (*after && isspace((unsigned char)*after)) after++;
            *out_val = after;
            return true;
        }
        p = strstr(p + 1, pattern);
    }
    return false;
}

static bool json_get_string(const char *json, const char *key, char *out, size_t out_size) {
    const char *v = NULL;
    if (!json_find_key_value(json, key, &v) || *v != '"') return false;
    v++; /* 跳过起始引号 */
    size_t i = 0;
    while (*v && *v != '"' && i + 1 < out_size) {
        if (*v == '\\' && *(v + 1) != '\0') {
            v++;
            switch (*v) {
                case 'n':  out[i++] = '\n'; break;
                case 'r':  out[i++] = '\r'; break;
                case 't':  out[i++] = '\t'; break;
                case '"':  out[i++] = '"';  break;
                case '\\': out[i++] = '\\'; break;
                case '/':  out[i++] = '/';  break;
                default:   out[i++] = *v;   break;
            }
        } else {
            out[i++] = *v;
        }
        v++;
    }
    out[i] = '\0';
    return true;
}

static int json_get_int(const char *json, const char *key, int default_val) {
    const char *v = NULL;
    if (!json_find_key_value(json, key, &v)) return default_val;
    if (*v == '"') v++;
    char *endp = NULL;
    long val = strtol(v, &endp, 10);
    if (endp == v) return default_val;
    return (int)val;
}

static double json_get_double(const char *json, const char *key, double default_val) {
    const char *v = NULL;
    if (!json_find_key_value(json, key, &v)) return default_val;
    if (*v == '"') v++;
    char *endp = NULL;
    double val = strtod(v, &endp);
    if (endp == v) return default_val;
    return val;
}

static char *read_entire_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > 16 * 1024 * 1024) {
        fclose(fp);
        return NULL;
    }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[n] = '\0';
    if (out_len) *out_len = n;
    return buf;
}

static void ensure_dir_exists(const char *path) {
#ifdef _WIN32
    _mkdir(path);
#else
    (void)path;
#endif
}

/* 检测 Python RL 接口中是否仍有未实现的 NOT_IMPLEMENTED 占位返回 */
static bool check_python_rl_implemented(const char *project_root) {
    char rl_path[1024];
    snprintf(rl_path, sizeof(rl_path), "%s/code/rl/rl_agent.py", project_root);
    char *src = read_entire_file(rl_path, NULL);
    if (!src) return false;
    /* 当学生在 rl_agent.py 中实现并将 IS_RL_IMPLEMENTED 设为 True（或移除 raise NotImplementedError）即视为已就绪 */
    bool ready = (strstr(src, "IS_RL_IMPLEMENTED = True") != NULL);
    free(src);
    return ready;
}

/* ============================================================================
 * 2. C 语言基准实验套件（任务书 4.1 & 4.2：12 张标准生成图 + 有环/不可达图）
 * ============================================================================ */
bool run_c_benchmark_suite(const char *project_root, char *summary_msg, int msg_size) {
    char dir_gen[1024], dir_datas[1024], out_json_path[1024];
    snprintf(dir_gen, sizeof(dir_gen), "%s/dataset/generated", project_root);
    snprintf(dir_datas, sizeof(dir_datas), "%s/datas", project_root);
    ensure_dir_exists(dir_gen);
    ensure_dir_exists(dir_datas);
    snprintf(out_json_path, sizeof(out_json_path), "%s/datas/c_benchmark_results.json", project_root);

    FILE *fp = fopen(out_json_path, "wb");
    if (!fp) {
        if (summary_msg && msg_size > 0) {
            snprintf(summary_msg, (size_t)msg_size, "无法创建实验结果文件: %s", out_json_path);
        }
        return false;
    }

    GenAlgoType gens[2] = { GEN_ALGO_BACKTRACKER, GEN_ALGO_PRIM };
    int sizes[2] = { 10, 20 };
    uint32_t seeds[3] = { 1, 2, 3 };
    SolveAlgoType solvers[4] = { SOLVE_ALGO_BFS, SOLVE_ALGO_DFS, SOLVE_ALGO_ASTAR, SOLVE_ALGO_GREEDY };

    SearchTrace *trace = (SearchTrace *)calloc(1, sizeof(SearchTrace));
    if (!trace) {
        fclose(fp);
        return false;
    }

    fprintf(fp, "{\n  \"generated_maps\": [\n");
    int map_idx = 0;
    int generated_ok_count = 0;

    for (int gi = 0; gi < 2; ++gi) {
        for (int si = 0; si < 2; ++si) {
            for (int k = 0; k < 3; ++k) {
                int R = sizes[si], C = sizes[si];
                uint32_t seed = seeds[k];
                Maze m;
                double gen_us = 0.0;
                char err[256] = "";
                GenStatus gst = run_c_generator(gens[gi], &m, R, C, seed, &gen_us, err, sizeof(err));

                char rel_path[256], full_path[1024];
                snprintf(rel_path, sizeof(rel_path), "dataset/generated/%s_%dx%d_seed%u.txt",
                         generator_slug(gens[gi]), R, C, seed);
                snprintf(full_path, sizeof(full_path), "%s/%s", project_root, rel_path);

                MazeTopologyStats topo;
                memset(&topo, 0, sizeof(topo));
                int shortest_dist = -1;

                if (gst == GEN_OK) {
                    generated_ok_count++;
                    maze_save_file(&m, full_path, NULL, 0);
                    /* 任务书 4.2：比较时使用同一张保存的地图，重新从保存的文件加载以确保完全一致！ */
                    maze_load_file(&m, full_path, NULL, 0);
                    maze_analyze_topology(&m, &topo);
                }

                fprintf(fp, "    %s{\n", (map_idx > 0 ? "," : ""));
                fprintf(fp, "      \"id\": \"%s_%dx%d_seed%u\",\n", generator_slug(gens[gi]), R, C, seed);
                fprintf(fp, "      \"generator\": \"%s\",\n", generator_slug(gens[gi]));
                fprintf(fp, "      \"generator_name\": \"%s\",\n", generator_display_name(gens[gi]));
                fprintf(fp, "      \"room_rows\": %d, \"room_cols\": %d, \"seed\": %u,\n", R, C, seed);
                fprintf(fp, "      \"file\": \"%s\",\n", rel_path);
                fprintf(fp, "      \"generated\": %s,\n", (gst == GEN_OK) ? "true" : "false");
                fprintf(fp, "      \"gen_elapsed_us\": %.2f,\n", gen_us);
                fprintf(fp, "      \"dead_end_rooms\": %d,\n", topo.dead_end_rooms);
                fprintf(fp, "      \"all_connected\": %s,\n", topo.all_rooms_connected ? "true" : "false");
                fprintf(fp, "      \"is_acyclic\": %s,\n", topo.is_acyclic_tree ? "true" : "false");
                fprintf(fp, "      \"solvers\": {\n");

                for (int ai = 0; ai < 4; ++ai) {
                    if (gst == GEN_OK) {
                        run_c_solver(solvers[ai], &m, trace);
                        if (solvers[ai] == SOLVE_ALGO_BFS && trace->status == SEARCH_FOUND) {
                            shortest_dist = trace->path_length;
                        }
                    } else {
                        trace_init(trace);
                    }
                    fprintf(fp, "        \"%s\": {\"status\": %d, \"found\": %s, \"path_length\": %d, \"expanded_count\": %d, \"elapsed_us\": %.2f, \"valid\": %s}%s\n",
                            solver_slug(solvers[ai]),
                            (int)trace->status,
                            (trace->status == SEARCH_FOUND) ? "true" : "false",
                            trace->path_length,
                            trace->expanded_count,
                            trace->elapsed_us,
                            trace->path_valid ? "true" : "false",
                            (ai < 3 ? "," : ""));
                }

                fprintf(fp, "      },\n");
                fprintf(fp, "      \"shortest_distance\": %d\n", shortest_dist);
                fprintf(fp, "    }\n");
                map_idx++;
            }
        }
    }
    fprintf(fp, "  ],\n  \"special_maps\": [\n");

    /* 同时测试官方有环图、官方不可达图以及学生的两张独立手工图（若存在） */
    const char *special_files[4] = {
        "dataset/examples/official_loop_5x7.txt",
        "dataset/examples/official_unreachable_5x5.txt",
        "dataset/manual/可达有环.txt",
        "dataset/manual/不可达.txt"
    };
    const char *special_labels[4] = {
        "题面有环示例图 (5x7)",
        "题面不可达示例图 (5x5)",
        "本人独立设计：可达有环图",
        "本人独立设计：不可达图"
    };

    int sp_written = 0;
    for (int si = 0; si < 4; ++si) {
        Maze sm;
        char full_sp[1024], lerr[256];
        snprintf(full_sp, sizeof(full_sp), "%s/%s", project_root, special_files[si]);
        bool loaded = maze_load_file(&sm, full_sp, lerr, sizeof(lerr));
        if (!loaded && si == 0) { maze_load_builtin_loop_demo(&sm); loaded = true; }
        if (!loaded && si == 1) { maze_load_builtin_unreachable_demo(&sm); loaded = true; }
        if (!loaded) continue;

        fprintf(fp, "    %s{\n", (sp_written > 0 ? "," : ""));
        fprintf(fp, "      \"label\": \"%s\",\n", special_labels[si]);
        fprintf(fp, "      \"file\": \"%s\",\n", special_files[si]);
        fprintf(fp, "      \"height\": %d, \"width\": %d,\n", sm.height, sm.width);
        fprintf(fp, "      \"solvers\": {\n");
        for (int ai = 0; ai < 4; ++ai) {
            run_c_solver(solvers[ai], &sm, trace);
            fprintf(fp, "        \"%s\": {\"status\": %d, \"found\": %s, \"path_length\": %d, \"expanded_count\": %d, \"elapsed_us\": %.2f, \"valid\": %s}%s\n",
                    solver_slug(solvers[ai]),
                    (int)trace->status,
                    (trace->status == SEARCH_FOUND) ? "true" : "false",
                    trace->path_length,
                    trace->expanded_count,
                    trace->elapsed_us,
                    trace->path_valid ? "true" : "false",
                    (ai < 3 ? "," : ""));
        }
        fprintf(fp, "      }\n    }\n");
        sp_written++;
    }

    fprintf(fp, "  ]\n}\n");
    fclose(fp);
    free(trace);

    if (summary_msg && msg_size > 0) {
        snprintf(summary_msg, (size_t)msg_size,
                 "C 基准实验执行完毕（成功生成 %d/12 张地图，校验 %d 张特殊测试图），结果已写入 datas/c_benchmark_results.json",
                 generated_ok_count, sp_written);
    }
    return true;
}

/* ============================================================================
 * 3. 本地桌面服务器（Winsock2 + REST API + 自动拉起桌面 App 窗口）
 * ============================================================================ */
#ifdef _WIN32

static Maze g_active_maze;
static char g_active_map_label[256] = "题面有环示例图 (5x7)";
static char g_project_root[384] = ".";
static CRITICAL_SECTION g_state_lock;
static volatile LONG g_server_running = 1;
static SOCKET g_listen_sock = INVALID_SOCKET;

static void send_http_response(SOCKET client, int status_code, const char *status_text,
                               const char *content_type, const char *body, size_t body_len) {
    char header[1024];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Connection: close\r\n\r\n",
        status_code, status_text, content_type, body_len);
    send(client, header, hlen, 0);
    size_t sent = 0;
    while (sent < body_len) {
        int chunk = (body_len - sent > 65536) ? 65536 : (int)(body_len - sent);
        int n = send(client, body + sent, chunk, 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void send_json(SOCKET client, int code, const char *json_str) {
    send_http_response(client, code, (code == 200 ? "OK" : "Bad Request"),
                       "application/json; charset=utf-8", json_str, strlen(json_str));
}

/* 列出某子目录下的所有 .txt 地图文件为 JSON 数组项 */
static size_t append_map_dir_json(const char *subdir, char *buf, size_t buf_size, size_t pos, bool *first) {
    char search_pat[1024];
    snprintf(search_pat, sizeof(search_pat), "%s/dataset/%s/*.txt", g_project_root, subdir);
    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(search_pat, &fd);
    if (hFind == INVALID_HANDLE_VALUE) return pos;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            char esc_name[256];
            json_escape_string(fd.cFileName, esc_name, sizeof(esc_name));
            pos += (size_t)snprintf(buf + pos, buf_size - pos,
                "%s{\"category\":\"%s\",\"name\":\"%s\",\"path\":\"dataset/%s/%s\"}",
                (*first ? "" : ","), subdir, esc_name, subdir, esc_name);
            *first = false;
        }
    } while (FindNextFileA(hFind, &fd) && pos + 256 < buf_size);
    FindClose(hFind);
    return pos;
}

/* 校验并清理文件名（仅允许安全文件名，防目录穿越） */
static bool sanitize_filename(const char *in, char *out, size_t out_size) {
    if (!in || in[0] == '\0') return false;
    if (strstr(in, "..") || strchr(in, '/') || strchr(in, '\\') || strchr(in, ':')) return false;
    snprintf(out, out_size, "%s", in);
    size_t len = strlen(out);
    if (len < 4 || strcmp(out + len - 4, ".txt") != 0) {
        if (len + 5 < out_size) strcat(out, ".txt");
    }
    return true;
}

/* 调用 Python 脚本（优先尝试 python，失败则回退 py -3） */
static int run_python_command(const char *args_after_python) {
    char cmd[4300];
    snprintf(cmd, sizeof(cmd), "python %s", args_after_python);
    int rc = system(cmd);
    if (rc != 0) {
        snprintf(cmd, sizeof(cmd), "py -3 %s", args_after_python);
        rc = system(cmd);
    }
    return rc;
}

static void handle_api_status(SOCKET client, char *resp_buf) {
    MazeTopologyStats topo;
    maze_analyze_topology(&g_active_maze, &topo);

    bool gen_bt = is_generator_implemented(GEN_ALGO_BACKTRACKER);
    bool gen_pr = is_generator_implemented(GEN_ALGO_PRIM);
    bool gen_ex = is_generator_implemented(GEN_ALGO_KRUSKAL_EXT);

    bool sol_bfs = is_solver_implemented(SOLVE_ALGO_BFS);
    bool sol_dfs = is_solver_implemented(SOLVE_ALGO_DFS);
    bool sol_ast = is_solver_implemented(SOLVE_ALGO_ASTAR);
    bool sol_grd = is_solver_implemented(SOLVE_ALGO_GREEDY);
    bool sol_rl  = check_python_rl_implemented(g_project_root);

    char esc_label[256];
    json_escape_string(g_active_map_label, esc_label, sizeof(esc_label));

    size_t pos = 0;
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos,
        "{\"ok\":true,\"active_label\":\"%s\","
        "\"algorithms\":{"
        "\"generators\":{"
        "\"backtracker\":{\"name\":\"随机回溯 (Backtracker)\",\"required\":true,\"implemented\":%s,\"file\":\"code/c_core/maze_gen.c\"},"
        "\"prim\":{\"name\":\"随机化 Prim (前沿边)\",\"required\":true,\"implemented\":%s,\"file\":\"code/c_core/maze_gen.c\"},"
        "\"custom_ext\":{\"name\":\"拓展生成器 (Kruskal/自选)\",\"required\":false,\"implemented\":%s,\"file\":\"code/c_core/maze_gen.c\"}"
        "},"
        "\"solvers\":{"
        "\"bfs\":{\"name\":\"BFS 广度优先搜索\",\"lang\":\"C\",\"required\":true,\"implemented\":%s,\"file\":\"code/c_core/maze_solve.c\"},"
        "\"dfs\":{\"name\":\"DFS 深度优先搜索\",\"lang\":\"C\",\"required\":true,\"implemented\":%s,\"file\":\"code/c_core/maze_solve.c\"},"
        "\"astar\":{\"name\":\"A* 启发式搜索\",\"lang\":\"C\",\"required\":false,\"implemented\":%s,\"file\":\"code/c_core/maze_solve.c\"},"
        "\"greedy\":{\"name\":\"Greedy 贪心最佳优先\",\"lang\":\"C\",\"required\":false,\"implemented\":%s,\"file\":\"code/c_core/maze_solve.c\"},"
        "\"rl\":{\"name\":\"强化学习智能体 (Q-Learning/SARSA)\",\"lang\":\"Python\",\"required\":true,\"implemented\":%s,\"file\":\"code/rl/rl_agent.py\"}"
        "}},\"maps\":[",
        esc_label,
        gen_bt ? "true" : "false",
        gen_pr ? "true" : "false",
        gen_ex ? "true" : "false",
        sol_bfs ? "true" : "false",
        sol_dfs ? "true" : "false",
        sol_ast ? "true" : "false",
        sol_grd ? "true" : "false",
        sol_rl  ? "true" : "false");

    bool first = true;
    pos = append_map_dir_json("examples", resp_buf, HTTP_RESP_BUF_SIZE, pos, &first);
    pos = append_map_dir_json("manual", resp_buf, HTTP_RESP_BUF_SIZE, pos, &first);
    pos = append_map_dir_json("generated", resp_buf, HTTP_RESP_BUF_SIZE, pos, &first);

    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "],\"maze\":");
    pos += (size_t)maze_write_json(&g_active_maze, &topo, resp_buf + pos, HTTP_RESP_BUF_SIZE - pos);
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "}");

    send_json(client, 200, resp_buf);
}

static void handle_api_generate(SOCKET client, const char *body, char *resp_buf) {
    char algo_str[64] = "backtracker";
    json_get_string(body, "algo", algo_str, sizeof(algo_str));
    int rows = json_get_int(body, "rows", 12);
    int cols = json_get_int(body, "cols", 12);
    int seed = json_get_int(body, "seed", 1);

    GenAlgoType algo = GEN_ALGO_BACKTRACKER;
    if (!parse_generator_slug(algo_str, &algo)) {
        send_json(client, 400, "{\"ok\":false,\"error\":\"未知生成策略标识\"}");
        return;
    }

    Maze new_maze;
    double elapsed_us = 0.0;
    char err[256] = "";
    GenStatus st = run_c_generator(algo, &new_maze, rows, cols, (uint32_t)seed, &elapsed_us, err, sizeof(err));
    if (st != GEN_OK) {
        char esc_err[512];
        json_escape_string(err, esc_err, sizeof(esc_err));
        snprintf(resp_buf, HTTP_RESP_BUF_SIZE,
                 "{\"ok\":false,\"status_code\":%d,\"error\":\"%s\"}", (int)st, esc_err);
        send_json(client, 200, resp_buf);
        return;
    }

    g_active_maze = new_maze;
    snprintf(g_active_map_label, sizeof(g_active_map_label), "%s [%dx%d, Seed=%d]",
             generator_display_name(algo), rows, cols, seed);

    MazeTopologyStats topo;
    maze_analyze_topology(&g_active_maze, &topo);
    char esc_label[256];
    json_escape_string(g_active_map_label, esc_label, sizeof(esc_label));

    size_t pos = 0;
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos,
        "{\"ok\":true,\"active_label\":\"%s\",\"elapsed_us\":%.2f,\"maze\":",
        esc_label, elapsed_us);
    pos += (size_t)maze_write_json(&g_active_maze, &topo, resp_buf + pos, HTTP_RESP_BUF_SIZE - pos);
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "}");
    send_json(client, 200, resp_buf);
}

static void handle_api_load(SOCKET client, const char *body, char *resp_buf) {
    char rel_path[256] = "";
    char *raw_content = (char *)malloc(256 * 1024);
    if (!raw_content) {
        send_json(client, 500, "{\"ok\":false,\"error\":\"服务器内存不足\"}");
        return;
    }
    raw_content[0] = '\0';

    Maze loaded;
    char err[256] = "";
    bool ok = false;

    if (json_get_string(body, "content", raw_content, 256 * 1024) && raw_content[0] != '\0') {
        ok = maze_load_string(&loaded, raw_content, err, sizeof(err));
        if (ok) {
            char custom_name[128] = "粘贴/导入的自定义地图";
            json_get_string(body, "name", custom_name, sizeof(custom_name));
            snprintf(g_active_map_label, sizeof(g_active_map_label), "%s", custom_name);
        }
    } else if (json_get_string(body, "path", rel_path, sizeof(rel_path)) && rel_path[0] != '\0') {
        if (strstr(rel_path, "..") != NULL) {
            free(raw_content);
            send_json(client, 400, "{\"ok\":false,\"error\":\"非法地图路径\"}");
            return;
        }
        char full_path[1024];
        snprintf(full_path, sizeof(full_path), "%s/%s", g_project_root, rel_path);
        ok = maze_load_file(&loaded, full_path, err, sizeof(err));
        if (ok) {
            snprintf(g_active_map_label, sizeof(g_active_map_label), "%s", rel_path);
        }
    } else {
        snprintf(err, sizeof(err), "未提供有效的地图路径 path 或文本内容 content");
    }
    free(raw_content);

    if (!ok) {
        char esc_err[512];
        json_escape_string(err, esc_err, sizeof(esc_err));
        snprintf(resp_buf, HTTP_RESP_BUF_SIZE, "{\"ok\":false,\"error\":\"%s\"}", esc_err);
        send_json(client, 200, resp_buf);
        return;
    }

    g_active_maze = loaded;
    MazeTopologyStats topo;
    maze_analyze_topology(&g_active_maze, &topo);
    char esc_label[256];
    json_escape_string(g_active_map_label, esc_label, sizeof(esc_label));

    size_t pos = 0;
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos,
        "{\"ok\":true,\"active_label\":\"%s\",\"maze\":", esc_label);
    pos += (size_t)maze_write_json(&g_active_maze, &topo, resp_buf + pos, HTTP_RESP_BUF_SIZE - pos);
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "}");
    send_json(client, 200, resp_buf);
}

static void handle_api_save(SOCKET client, const char *body, char *resp_buf) {
    char filename[128] = "saved_maze.txt";
    char subdir[64] = "manual";
    json_get_string(body, "filename", filename, sizeof(filename));
    json_get_string(body, "subdir", subdir, sizeof(subdir));

    if (strcmp(subdir, "manual") != 0 && strcmp(subdir, "generated") != 0 && strcmp(subdir, "examples") != 0) {
        strcpy(subdir, "manual");
    }
    char clean_name[140];
    if (!sanitize_filename(filename, clean_name, sizeof(clean_name))) {
        send_json(client, 200, "{\"ok\":false,\"error\":\"文件名包含非法字符\"}");
        return;
    }

    char dir_path[1024], full_path[1024], rel_path[256], err[256];
    snprintf(dir_path, sizeof(dir_path), "%s/dataset/%s", g_project_root, subdir);
    ensure_dir_exists(dir_path);
    snprintf(rel_path, sizeof(rel_path), "dataset/%s/%s", subdir, clean_name);
    snprintf(full_path, sizeof(full_path), "%s/%s", g_project_root, rel_path);

    if (!maze_save_file(&g_active_maze, full_path, err, sizeof(err))) {
        char esc_err[512];
        json_escape_string(err, esc_err, sizeof(esc_err));
        snprintf(resp_buf, HTTP_RESP_BUF_SIZE, "{\"ok\":false,\"error\":\"%s\"}", esc_err);
        send_json(client, 200, resp_buf);
        return;
    }

    char esc_rel[300];
    json_escape_string(rel_path, esc_rel, sizeof(esc_rel));
    snprintf(resp_buf, HTTP_RESP_BUF_SIZE,
             "{\"ok\":true,\"saved_path\":\"%s\",\"message\":\"迷宫已保存至 %s\"}",
             esc_rel, esc_rel);
    send_json(client, 200, resp_buf);
}

static void handle_api_solve_c(SOCKET client, const char *body, char *resp_buf) {
    char algo_str[64] = "bfs";
    json_get_string(body, "algo", algo_str, sizeof(algo_str));
    SolveAlgoType algo = SOLVE_ALGO_BFS;
    if (!parse_solver_slug(algo_str, &algo)) {
        send_json(client, 200, "{\"ok\":false,\"error\":\"未知的 C 寻路算法标识\"}");
        return;
    }

    SearchTrace *trace = (SearchTrace *)calloc(1, sizeof(SearchTrace));
    if (!trace) {
        send_json(client, 500, "{\"ok\":false,\"error\":\"内存分配失败\"}");
        return;
    }

    run_c_solver(algo, &g_active_maze, trace);
    size_t pos = 0;
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "{\"ok\":true,\"trace\":");
    pos += (size_t)trace_write_json(trace, solver_slug(algo), resp_buf + pos, HTTP_RESP_BUF_SIZE - pos);
    pos += (size_t)snprintf(resp_buf + pos, HTTP_RESP_BUF_SIZE - pos, "}");
    free(trace);
    send_json(client, 200, resp_buf);
}

static void handle_api_solve_rl(SOCKET client, const char *body) {
    char runtime_dir[1024], map_file[1024], out_file[1024];
    snprintf(runtime_dir, sizeof(runtime_dir), "%s/datas", g_project_root);
    ensure_dir_exists(runtime_dir);
    snprintf(runtime_dir, sizeof(runtime_dir), "%s/datas/runtime", g_project_root);
    ensure_dir_exists(runtime_dir);

    snprintf(map_file, sizeof(map_file), "%s/datas/runtime/active_maze.txt", g_project_root);
    snprintf(out_file, sizeof(out_file), "%s/datas/runtime/rl_result.json", g_project_root);

    char err[256];
    if (!maze_save_file(&g_active_maze, map_file, err, sizeof(err))) {
        send_json(client, 200, "{\"ok\":false,\"error\":\"无法暂存当前迷宫供强化学习引擎读取\"}");
        return;
    }

    char mode[64] = "q_learning";
    json_get_string(body, "mode", mode, sizeof(mode));
    if (strcmp(mode, "q_learning") != 0 && strcmp(mode, "sarsa") != 0) {
        strcpy(mode, "q_learning");
    }
    int episodes   = json_get_int(body, "episodes", 500);
    int max_steps  = json_get_int(body, "max_steps", 400);
    int seed       = json_get_int(body, "seed", 42);
    double alpha   = json_get_double(body, "alpha", 0.25);
    double gamma   = json_get_double(body, "gamma", 0.96);
    double eps_beg = json_get_double(body, "epsilon_start", 1.0);
    double eps_end = json_get_double(body, "epsilon_end", 0.05);

    remove(out_file);
    char args[4096];
    snprintf(args, sizeof(args),
             "\"%s/code/rl/rl_runner.py\" --map \"%s\" --out \"%s\" --mode %s "
             "--episodes %d --max-steps %d --alpha %.4f --gamma %.4f "
             "--eps-start %.4f --eps-end %.4f --seed %d",
             g_project_root, map_file, out_file, mode,
             episodes, max_steps, alpha, gamma, eps_beg, eps_end, seed);

    run_python_command(args);

    size_t len = 0;
    char *rl_json = read_entire_file(out_file, &len);
    if (!rl_json) {
        send_json(client, 200,
            "{\"ok\":false,\"error\":\"未能执行 Python 强化学习脚本（请确认本机终端可直接运行 python 或 py -3）\"}");
        return;
    }
    send_http_response(client, 200, "OK", "application/json; charset=utf-8", rl_json, len);
    free(rl_json);
}

static void handle_api_run_experiments(SOCKET client, const char *body, char *resp_buf) {
    char scope[32] = "all";
    json_get_string(body, "scope", scope, sizeof(scope));

    char c_msg[256] = "";
    run_c_benchmark_suite(g_project_root, c_msg, sizeof(c_msg));

    int py_rc = -1;
    if (strcmp(scope, "c_only") != 0) {
        char args[1024];
        snprintf(args, sizeof(args), "\"%s/code/experiments/run_experiments.py\" --scope %s",
                 g_project_root, scope);
        py_rc = run_python_command(args);
    }

    char esc_msg[512];
    json_escape_string(c_msg, esc_msg, sizeof(esc_msg));
    snprintf(resp_buf, HTTP_RESP_BUF_SIZE,
             "{\"ok\":true,\"c_summary\":\"%s\",\"python_ran\":%s}",
             esc_msg, (py_rc == 0 ? "true" : "false"));
    send_json(client, 200, resp_buf);
}

static void handle_api_report(SOCKET client, char *resp_buf) {
    char md_path[1024], c_bench_path[1024], rl_exp_path[1024], full_bench_path[1024];
    snprintf(md_path, sizeof(md_path), "%s/report/实验报告.md", g_project_root);
    snprintf(c_bench_path, sizeof(c_bench_path), "%s/datas/c_benchmark_results.json", g_project_root);
    snprintf(full_bench_path, sizeof(full_bench_path), "%s/datas/benchmark_results.json", g_project_root);
    snprintf(rl_exp_path, sizeof(rl_exp_path), "%s/datas/rl_experiments.json", g_project_root);

    char *md_raw = read_entire_file(md_path, NULL);
    char *bench_raw = read_entire_file(full_bench_path, NULL);
    if (!bench_raw) bench_raw = read_entire_file(c_bench_path, NULL);
    char *rl_raw = read_entire_file(rl_exp_path, NULL);

    char *esc_md = (char *)malloc(512 * 1024);
    if (esc_md) {
        json_escape_string(md_raw ? md_raw : "# 实验报告尚未生成", esc_md, 512 * 1024);
    }

    snprintf(resp_buf, HTTP_RESP_BUF_SIZE,
             "{\"ok\":true,\"report_markdown\":\"%s\",\"benchmark\":%s,\"rl_experiments\":%s}",
             esc_md ? esc_md : "",
             bench_raw ? bench_raw : "null",
             rl_raw ? rl_raw : "null");

    if (esc_md) free(esc_md);
    if (md_raw) free(md_raw);
    if (bench_raw) free(bench_raw);
    if (rl_raw) free(rl_raw);

    send_json(client, 200, resp_buf);
}

static void serve_static_ui_file(SOCKET client, const char *url_path) {
    const char *rel = "index.html";
    const char *mime = "text/html; charset=utf-8";

    if (strcmp(url_path, "/") == 0 || strcmp(url_path, "/index.html") == 0) {
        rel = "index.html";
        mime = "text/html; charset=utf-8";
    } else if (strcmp(url_path, "/styles.css") == 0) {
        rel = "styles.css";
        mime = "text/css; charset=utf-8";
    } else if (strcmp(url_path, "/app.js") == 0) {
        rel = "app.js";
        mime = "application/javascript; charset=utf-8";
    } else {
        const char *not_found = "404 Not Found";
        send_http_response(client, 404, "Not Found", "text/plain; charset=utf-8", not_found, strlen(not_found));
        return;
    }

    char full[1024];
    snprintf(full, sizeof(full), "%s/code/ui/%s", g_project_root, rel);
    size_t len = 0;
    char *content = read_entire_file(full, &len);
    if (!content) {
        const char *msg = "UI static resource missing (check code/ui/)";
        send_http_response(client, 404, "Not Found", "text/plain; charset=utf-8", msg, strlen(msg));
        return;
    }
    send_http_response(client, 200, "OK", mime, content, len);
    free(content);
}

static bool try_launch_app_browser(const char *exe_path, const char *url) {
    DWORD attr = GetFileAttributesA(exe_path);
    if (attr == INVALID_FILE_ATTRIBUTES) return false;

    char temp_dir[MAX_PATH] = "";
    GetTempPathA(MAX_PATH, temp_dir);

    char cmdline[1024];
    snprintf(cmdline, sizeof(cmdline),
             "\"%s\" --app=%s --new-window --window-size=1480,930 --user-data-dir=\"%sMazeLabStudioProfile\"",
             exe_path, url, temp_dir);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;

    if (CreateProcessA(NULL, cmdline, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    return false;
}

static DWORD WINAPI delayed_launch_window_thread(LPVOID param) {
    int port = (int)(INT_PTR)param;
    Sleep(180); /* 等待主线程已进入 accept() 监听循环 */

    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d", port);

    /* 优先以独立 App 模式拉起无地址栏桌面窗口（Edge / Chrome 独立用户配置避免被后台单例吞掉） */
    const char *browsers[3] = {
        "C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe"
    };
    for (int i = 0; i < 3; ++i) {
        if (try_launch_app_browser(browsers[i], url)) {
            printf("[GUI] 已拉起独立桌面应用窗口 -> %s\n", url);
            fflush(stdout);
            return 0;
        }
    }

    /* 回退：通过系统默认浏览器打开 */
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "cmd /c start \"\" \"%s\"", url);
    system(cmd);
    printf("[GUI] 已通过系统默认浏览器打开 -> %s\n", url);
    fflush(stdout);
    return 0;
}

static DWORD WINAPI handle_client_thread(LPVOID param) {
    SOCKET client = (SOCKET)(uintptr_t)param;
    DWORD timeout_ms = 1500;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

    char *req_buf = (char *)malloc(512 * 1024);
    char *resp_buf = (char *)malloc(HTTP_RESP_BUF_SIZE);
    if (!req_buf || !resp_buf) {
        if (req_buf) free(req_buf);
        if (resp_buf) free(resp_buf);
        closesocket(client);
        return 0;
    }

    size_t total_read = 0;
    size_t header_end = 0;
    size_t content_len = 0;
    bool headers_parsed = false;

    while (total_read + 1 < 512 * 1024) {
        int n = recv(client, req_buf + total_read, (int)(512 * 1024 - 1 - total_read), 0);
        if (n <= 0) break;
        total_read += (size_t)n;
        req_buf[total_read] = '\0';

        if (!headers_parsed) {
            char *hend = strstr(req_buf, "\r\n\r\n");
            if (hend) {
                headers_parsed = true;
                header_end = (size_t)(hend - req_buf) + 4;
                const char *cl = strstr(req_buf, "Content-Length:");
                if (!cl) cl = strstr(req_buf, "content-length:");
                if (cl && (size_t)(cl - req_buf) < header_end) {
                    content_len = (size_t)atoi(cl + 15);
                }
            }
        }
        if (headers_parsed && total_read >= header_end + content_len) {
            break;
        }
    }

    if (total_read > 0) {
        char method[16] = "", path[256] = "";
        sscanf(req_buf, "%15s %255s", method, path);
        char *qmark = strchr(path, '?');
        if (qmark) *qmark = '\0';
        const char *body = headers_parsed ? (req_buf + header_end) : "";

        if (strcmp(method, "OPTIONS") == 0) {
            send_http_response(client, 204, "No Content", "text/plain", "", 0);
        } else if (strcmp(path, "/favicon.ico") == 0) {
            send_http_response(client, 204, "No Content", "image/x-icon", "", 0);
        } else if (strcmp(path, "/api/shutdown") == 0 && strcmp(method, "POST") == 0) {
            send_json(client, 200, "{\"ok\":true}");
            InterlockedExchange(&g_server_running, 0);
            if (g_listen_sock != INVALID_SOCKET) {
                closesocket(g_listen_sock);
                g_listen_sock = INVALID_SOCKET;
            }
        } else if (strncmp(path, "/api/", 5) == 0) {
            EnterCriticalSection(&g_state_lock);
            if (strcmp(path, "/api/status") == 0) {
                handle_api_status(client, resp_buf);
            } else if (strcmp(path, "/api/maze/generate") == 0 && strcmp(method, "POST") == 0) {
                handle_api_generate(client, body, resp_buf);
            } else if (strcmp(path, "/api/maze/load") == 0 && strcmp(method, "POST") == 0) {
                handle_api_load(client, body, resp_buf);
            } else if (strcmp(path, "/api/maze/save") == 0 && strcmp(method, "POST") == 0) {
                handle_api_save(client, body, resp_buf);
            } else if (strcmp(path, "/api/solve/c") == 0 && strcmp(method, "POST") == 0) {
                handle_api_solve_c(client, body, resp_buf);
            } else if (strcmp(path, "/api/solve/rl") == 0 && strcmp(method, "POST") == 0) {
                handle_api_solve_rl(client, body);
            } else if (strcmp(path, "/api/experiments/run") == 0 && strcmp(method, "POST") == 0) {
                handle_api_run_experiments(client, body, resp_buf);
            } else if (strcmp(path, "/api/report") == 0) {
                handle_api_report(client, resp_buf);
            } else {
                send_json(client, 404, "{\"ok\":false,\"error\":\"API not found\"}");
            }
            LeaveCriticalSection(&g_state_lock);
        } else {
            serve_static_ui_file(client, path);
        }
    }

    free(req_buf);
    free(resp_buf);
    closesocket(client);
    return 0;
}

int start_studio_server(const char *project_root, int preferred_port, bool auto_open_window) {
    snprintf(g_project_root, sizeof(g_project_root), "%s", project_root);
    InitializeCriticalSection(&g_state_lock);
    InterlockedExchange(&g_server_running, 1);

    /* 默认加载官方 5x7 有环示例图，保证即使未补充生成算法，打开界面也能立刻预览迷宫 */
    char default_map[1024];
    snprintf(default_map, sizeof(default_map), "%s/dataset/examples/official_loop_5x7.txt", g_project_root);
    if (!maze_load_file(&g_active_maze, default_map, NULL, 0)) {
        maze_load_builtin_loop_demo(&g_active_maze);
    }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup 初始化失败\n");
        DeleteCriticalSection(&g_state_lock);
        return 1;
    }

    SOCKET listen_sock = INVALID_SOCKET;
    int bound_port = 0;
    for (int p = preferred_port; p < preferred_port + 20; ++p) {
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) continue;

        int opt = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons((u_short)p);

        if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) == 0 && listen(s, 32) == 0) {
            listen_sock = s;
            bound_port = p;
            break;
        }
        closesocket(s);
    }

    if (listen_sock == INVALID_SOCKET) {
        fprintf(stderr, "无法绑定本地端口 %d..%d\n", preferred_port, preferred_port + 19);
        WSACleanup();
        DeleteCriticalSection(&g_state_lock);
        return 1;
    }
    g_listen_sock = listen_sock;

    printf("================================================================\n");
    printf("  MazeLab Studio - 迷宫生成与智能寻路综合实验平台已启动\n");
    printf("  工程根目录  : %s\n", g_project_root);
    printf("  桌面服务地址: http://127.0.0.1:%d\n", bound_port);
    printf("  如桌面窗口未自动弹出，可直接在浏览器访问上方地址。\n");
    printf("  提示：关闭控制台或按 Ctrl+C 即可停止后台引擎。\n");
    printf("================================================================\n");
    fflush(stdout);

    if (auto_open_window) {
        HANDLE hLaunch = CreateThread(NULL, 0, delayed_launch_window_thread, (LPVOID)(INT_PTR)bound_port, 0, NULL);
        if (hLaunch) CloseHandle(hLaunch);
    }

    while (InterlockedCompareExchange(&g_server_running, 1, 1) == 1) {
        SOCKET client = accept(listen_sock, NULL, NULL);
        if (client == INVALID_SOCKET) {
            if (InterlockedCompareExchange(&g_server_running, 1, 1) == 0) break;
            continue;
        }
        HANDLE hWorker = CreateThread(NULL, 0, handle_client_thread, (LPVOID)(uintptr_t)client, 0, NULL);
        if (hWorker) {
            CloseHandle(hWorker);
        } else {
            closesocket(client);
        }
    }

    if (g_listen_sock != INVALID_SOCKET) {
        closesocket(g_listen_sock);
        g_listen_sock = INVALID_SOCKET;
    }
    WSACleanup();
    DeleteCriticalSection(&g_state_lock);
    return 0;
}

#else
int start_studio_server(const char *project_root, int preferred_port, bool auto_open_window) {
    (void)project_root; (void)preferred_port; (void)auto_open_window;
    fprintf(stderr, "当前桌面服务针对 Windows 构建。\n");
    return 1;
}
#endif

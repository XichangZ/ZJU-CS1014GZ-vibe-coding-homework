#ifndef SERVER_WIN_H
#define SERVER_WIN_H

#include <stdbool.h>
#include "maze_types.h"

/* 执行任务书第 4 章的 C 语言基准对比实验（12 张生成地图 + 有环/不可达测试图），输出 JSON 到 datas/ */
bool run_c_benchmark_suite(const char *project_root, char *summary_msg, int msg_size);

/* 启动本地桌面应用服务（提供 REST API + 静态高颜值总界面，并自动拉起独立桌面窗口） */
int start_studio_server(const char *project_root, int preferred_port, bool auto_open_window);

#endif /* SERVER_WIN_H */

# MazeLab Studio · 迷宫生成与多策略智能寻路实验平台

> 面向浙江大学 **C 语言 AI 编程附加实验** 的一体化迷宫实验平台：**纯 C11 原生核心引擎** × **双模式可视化交互界面** × **Python 强化学习桥接接口**。

本项目围绕两层**人机交互**展开设计：

1. **面向使用者的高可视化人机交互界面（HCI）**：以零第三方 C 图形库依赖的原生 Win32 GDI 双缓冲桌面窗口为默认入口（同时可选本地 Web Canvas 工作室模式），将总控导航、迷宫生成、精确单步调试、实时坐标/Q 值悬停探针、RL 策略热力图与实验报告阅览串联在统一工作台内。
2. **面向课程实验的人机协同开发模式（Human-AI Collaboration）**：通过清晰的 `##YOUR CODE HERE##` 算法槽位边界、只读保护接口、自动化进度自检（`--selftest`）与 Prompt 全程留痕，构建「AI 搭台 × 人工攻关 × 实时核验」的闭环协作体验。

---

## 一、图形界面的人机交互设计

### 1.1 双前端交互模式

同一可执行程序 `code/maze_studio.exe` 内置两套可视化前端，可按使用场景自由切换，且均无任何第三方库或 `pip` 安装依赖：

| 交互模式 | 启动方式 | 底层实现 | 交互亮点与适用场景 |
|---|---|---|---|
| **原生桌面模式（默认）** | `.\start_studio.bat` 或 `.\code\maze_studio.exe` | 纯 C11 Win32 GDI 双缓冲自绘（静态链接 `gdi32` / `comdlg32`） | **零浏览器依赖、零端口占用**，单文件跨 Windows 机器直接运行；支持 **暗夜极光（Dark）/ 学术浅色（Light）** 一键切换与完整键盘快捷键 |
| **Web Canvas 模式（可选）** | `.\code\maze_studio.exe --web` 或 `--headless --port 18080` | 内嵌 Winsock HTTP 服务 + `code/ui/` 高分 Canvas 前端 | 支持现代浏览器缩放与高分渲染，并额外提供 **手绘 / 粘贴文本地图弹窗编辑器**（含官方有环/不可达模板一键填充与实时格式校验） |

### 1.2 四大交互视图与导航流转

```mermaid
flowchart LR
    Hub["总控大厅 (Hub)\n状态徽章 · 6大算法直达卡 · 主题切换"]
    Arena["算法探路展厅 (Arena)\n迷宫工坊 · 可视化舞台 · 单步控制坞 · RL训练台"]
    Exp["自动化实验控制台 (Experiments)\n12张标准图批量评测 · 点击行载入回放"]
    Rep["总实验报告中心 (Report)\n内置 Markdown 渲染 · 目录跳转 · 热重载"]

    Hub -->|"点击任意算法卡片 / 顶部导航"| Arena
    Hub -->|"进入实验控制台"| Exp
    Hub -->|"打开总实验报告"| Rep
    Exp -->|"点击单行「载入演示」直达回放"| Arena
    Arena -->|"Esc / 返回总界面"| Hub
    Exp -->|"Esc / 顶部导航"| Hub
    Rep -->|"Esc / 顶部导航"| Hub
```

#### ① 总控大厅（Hub）
- **实时就绪仪表盘**：自动探测并显示当前加载地图、网格尺寸、C 核心 7 个算法槽位与 Python RL 接口的实时实现状态，右上角支持一键刷新状态与暗夜/浅色主题切换。
- **六大直达卡片矩阵**：将 `BFS`、`DFS`、`A*`、`Greedy`、`Python 强化学习 (RL)` 与 `迷宫生成工坊` 统一组织在首页卡片中，点击即可直接进入对应算法的探路展厅，底部同步提供实验控制台与总报告入口。

#### ② 算法探路展厅（Arena · 三栏沉浸式交互工作台）
- **左栏｜迷宫生成、文件读写与实时拓扑体检**
  - **生成参数微调**：一键切换生成策略（随机回溯 / 随机化 Prim / 拓展生成），提供房间行 `R`、列 `C`（范围 `2–50`）步进器（`-5 / -1 / +1 / +5`）、随机种子增减与随机骰子按钮，以及 `10×10` / `20×20` 预设一键填充。
  - **地图加载与保存**：内置 4 张典型核验图（5×7 官方有环图、5×5 官方不可达图、15×15 无环示范、11×11 多环示范）一键载入；支持系统文件对话框打开本地 `.txt`、快速保存及另存为，非法地图自动拦截并给出精确错误原因而不崩溃。
  - **迷宫拓扑实时体检**：实时分析并显示字符尺寸、可行走格数、逻辑房间数 $V$、打通通道数 $E$、连通无环树判定及逻辑死胡同数。
- **中栏｜可视化迷宫舞台与单步播放控制坞**
  - **多算法无缝切换**：顶部 5 选项卡（`BFS` / `DFS` / `A*` / `Greedy` / `RL(Py)`）切换或加载新图时自动清空旧搜索状态，杜绝状态残留。
  - **实时鼠标悬停探针**：鼠标悬停画布任意格子时，顶部状态条即时显示 `(行, 列)` 坐标与格子类型（墙 / 道路 / 起点 / 终点）；在强化学习模式下，同步显示该格四个动作方向的估值 `Q[↑, →, ↓, ←]`。
  - **8 色搜索语义图例**：清晰区分 `墙 (#)`、`道路 (.)`、`起点 (S)`、`终点 (T)`、`候选前沿`、`已扩展格`、`当前单步格（琥珀金框）` 与 `最终路径`。
  - **精细单步与回放控制**：提供 **开始/暂停**、**单步**（严格每次最多处理 1 个尚未处理的格子）、**直达结果**、**重置**（保留当前迷宫，清除路径、访问记录和统计），并支持 **单步进度条自由拖拽回放（Scrubbing）** 与 **1–120 步/秒速度滑条** 实时变速。
- **右栏｜统计仪表盘 × Python RL 在线训练台 × 同图对比**
  - **2×2 核心 KPI 卡片**：实时展示「是否找到路径」「路径长度（移动步数）」「已扩展格子数」「纯算法耗时（微秒/毫秒级高精度计时，排除一切绘图与动画等待）」。
  - **Python 强化学习交互训练台**：在 `RL(Py)` 选项卡下可切换 `Q-Learning` / `SARSA`、调节训练回合数、学习率 $\alpha$ 与折扣因子 $\gamma$；点击训练后于后台异步执行不卡顿界面，完成后可在迷宫上动态开关 **$V(s)$ 状态价值热力图**、**贪心策略方向箭头场（↑→↓←）**，并在面板底部直接查看 **平滑回合奖励收敛曲线**。
  - **同图多算法即时对照**：点击「同图跑全部 C」在同一张迷宫上并排呈现各算法的连通结果、路径长度与扩展格子数。

#### ③ 自动化实验控制台（Experiments）
- 支持一键运行 **全套（C + Python RL）**、**仅 C 基准** 或 **仅 RL 消融** 实验，自动保存 12 张标准生成地图与结构化对比表。
- 实验明细表每一行右侧均设有 **「载入演示」** 按钮，点击即可把该次实验地图直接载入探路舞台进行单步复盘。

#### ④ 总实验报告展示中心（Report）
- 在桌面窗口内直接渲染 `report/实验报告.md` 并自动拼接最新的 `datas/experiment_tables.md` 数据表，支持章节目录一键跳转、鼠标滚轮 / 翻页阅读与热重载。

### 1.3 键鼠与快捷键速查表（原生桌面端）

| 操作 / 快捷键 | 生效范围 | 交互效果 |
|---|---|---|
| `Esc` | 全局任意视图 | 立即返回总控大厅（Hub） |
| `Space` | 算法探路展厅 | 开始 / 暂停搜索动画播放 |
| `N` 或 `→` | 算法探路展厅 | 精确单步前进 1 个已处理格子 |
| `R` | 算法探路展厅 | 重置当前搜索轨迹与统计（保留当前迷宫） |
| `1` ~ `5` | 算法探路展厅 | 快速切换 `BFS` / `DFS` / `A*` / `Greedy` / `RL(Py)` 选项卡 |
| 鼠标悬停迷宫格 | 算法探路展厅 | 实时显示 `(行, 列)` 坐标、格子类型及 RL 四向 `Q` 值 |
| 鼠标拖拽进度 / 速度滑条 | 算法探路展厅 | 任意定位回放步数 / 调节播放速度（1–120 步/秒） |
| 鼠标滚轮 / `PgUp` / `PgDn` | 总实验报告中心 | 上下平滑滚动 / 翻页阅览实验报告 |

---

## 二、人机协同开发交互机制（Human-AI Collaboration）

本项目不仅关注运行期的人机界面交互，也在工程架构层面显式落盘了课程实验要求的**人机协作开发边界**：

### 2.1 AI 搭台 × 人工攻关职责划分

| 协作维度 | AI 辅助搭建内容 | 本人独立完成内容 |
|---|---|---|
| **架构与基础组件** | C11 核心数据结构（`Maze`、`SearchTrace`、确定性 `MazeRNG`、循环队列 / 显式帧栈 / 最小二叉堆）、`const Maze*` 只读保护与地图防御性格式校验器 | 审阅接口契约，确认坐标 `(行, 列)`、四邻接方向顺序及统计口径严格符合任务书 |
| **可视化与实验控制** | 原生 Win32 双缓冲桌面界面、本地 HTTP + Canvas Web 界面、Python `MazeGridEnv` 环境及自动化对比/消融脚本 | 编译运行并亲测单步、暂停、重置、保存加载及异常地图拦截行为 |
| **核心算法实现** | 提供辅助函数与统一的 `##YOUR CODE HERE##` 代码槽位与路径合法性自动校验 | 独立编写迷宫生成、经典图搜索及 Python 强化学习智能体核心算法 |
| **独立验证与报告** | 自动汇总批量基准原始数据表（`datas/experiment_tables.md`） | **在运行程序前独立设计并手算两张小迷宫**（`dataset/manual/`），核验实验结果并撰写分析结论 |

### 2.2 `##YOUR CODE HERE##` 算法槽位与当前自检状态

框架内置实时探测机制：启动界面或运行 `.\code\maze_studio.exe --selftest` 即可自动校验地图解析、非法图拦截、RNG 复现性以及所有核心算法槽位的完成进度。当前工作区实测状态如下（自检失败项 `= 0`）：

| 模块类型 | 源文件 | 函数 / 接口槽位 | 课程要求 | 当前状态 | 核验说明 |
|---|---|---|---|---|---|
| 迷宫生成 (C) | `code/c_core/maze_gen.c` | `gen_randomized_backtracker` | 基础必做 | `[PASS]` 已实现 | `10×10` 连通无环树通过（`V=100, E=99, 死胡同=17`） |
| 迷宫生成 (C) | `code/c_core/maze_gen.c` | `gen_randomized_prim` | 基础必做 | `[PASS]` 已实现 | `10×10` 连通无环树通过（`V=100, E=99, 死胡同=31`） |
| 迷宫生成 (C) | `code/c_core/maze_gen.c` | `gen_custom_extension` | 选做拓展 | `[TODO]` 待补充 | 界面与调度入口已就绪，预留 Kruskal / 加环等拓展槽位 |
| 迷宫寻路 (C) | `code/c_core/maze_solve.c` | `solve_bfs` | 基础必做 | `[PASS]` 已实现 | 5×7 有环图 `len=2, exp=5`，5×5 不可达图正常终止 |
| 迷宫寻路 (C) | `code/c_core/maze_solve.c` | `solve_dfs` | 基础必做 | `[PASS]` 已实现 | 5×7 有环图 `len=10, exp=11`，5×5 不可达图正常终止 |
| 迷宫寻路 (C) | `code/c_core/maze_solve.c` | `solve_astar` | 进阶拓展 | `[TODO]` 待补充 | 框架已提供 `MinHeap` 与 `manhattan_dist`，待补充核心逻辑 |
| 迷宫寻路 (C) | `code/c_core/maze_solve.c` | `solve_greedy` | 进阶拓展 | `[TODO]` 待补充 | 框架已提供 `MinHeap` 与启发函数接口，待补充核心逻辑 |
| 强化学习 (Py) | `code/rl/rl_agent.py` | `RLMazeAgent.select_action` / `update` | 自主拓展 | `[PASS]` 已实现 | `Q-Learning` / `SARSA` 均已就绪（5×7 有环图收敛至最短路 `len=2`，不可达图安全截断） |

### 2.3 过程留痕与独立性保障
- **Prompt 交互清单**：`report/智能体交互提示词清单.md` 完整记录所用 AI 工具、模型版本、发送时间及原始 Prompt（含 `P001` 架构分工指令）。
- **独立测试图保护**：`dataset/manual/` 刻意不预生成个人测试图，详见 `dataset/manual/README_本人独立测试图说明.md`，确保先独立设计并手算 `可达有环.txt` 与 `不可达.txt` 预期，再上机验证。

---

## 三、快速开始与常用命令

### 3.1 运行环境要求
- **操作系统**：Windows 10 / Windows 11 (x64)
- **C 编译器**：MinGW-W64 GCC（支持 C11，仅链接系统自带 `gdi32`、`comdlg32`、`ws2_32`、`shell32`）
- **Python**：Python 3.10+（仅使用标准库，**零第三方 `pip` 依赖**）

### 3.2 编译与启动图形界面

```powershell
# 1. 一键编译并启动原生 Win32 桌面总界面（推荐）
.\start_studio.bat

# 2. 仅重新编译 C11 核心引擎（生成 code\maze_studio.exe）
.\build.bat

# 3. 启动本地 HTTP 服务并打开浏览器 Canvas Studio 模式（可选）
.\code\maze_studio.exe --web

# 4. 仅启动本地后台服务不自动弹窗（可选自定义端口）
.\code\maze_studio.exe --headless --port 18080
```

### 3.3 命令行自检、批量实验与作业打包

```powershell
# 运行 C 核心自检与 ##YOUR CODE HERE## 进度核验
.\code\maze_studio.exe --selftest

# 运行第 4 章 12 张标准生成图 + 特殊测试图 C 基准实验
.\code\maze_studio.exe --benchmark

# 单次 CLI 生成迷宫（algo 可选: backtracker / prim / custom_ext）
.\code\maze_studio.exe --cli-gen backtracker 10 10 1 dataset/generated/backtracker_10x10_seed1.txt

# 单次 CLI 求解迷宫并输出 JSON 轨迹（algo 可选: bfs / dfs / astar / greedy）
.\code\maze_studio.exe --cli-solve bfs dataset/examples/official_loop_5x7.txt

# 运行 C + Python 强化学习全套对比与超参消融实验（--scope 可选 all / c_only / rl_only）
python code/experiments/run_experiments.py --scope all

# 独立运行单张迷宫的 Python 强化学习训练器
python code/rl/rl_runner.py --map dataset/examples/official_loop_5x7.txt --out datas/runtime/rl_result.json --mode q_learning --episodes 500

# 按《实验任务书》6.2 & 6.3 节目录规范一键生成提交 ZIP 压缩包
.\pack_submission.ps1 -StudentId "324010XXXX" -StudentName "你的姓名"
```

---

## 四、项目目录结构与地图格式约定

### 4.1 目录结构

```text
assignment/
├── README.md                         # 项目总览与人机交互说明（本文件）
├── .gitignore                        # Git 忽略规则（编译产物、缓存、临时与打包文件）
├── build.bat                         # MinGW-W64 一键静态编译脚本
├── start_studio.bat                  # 一键编译并启动原生桌面总界面
├── pack_submission.ps1               # 课程作业标准目录整理与 ZIP 打包脚本
├── code/
│   ├── c_core/                       # C11 核心引擎、算法与桌面/服务模块
│   │   ├── main.c                    # 程序入口：GUI / Web 模式与 CLI 自检/基准接口
│   │   ├── maze_types.h              # 核心数据结构与常量定义
│   │   ├── maze_utils.h / .c         # 地图读写校验、拓扑分析、确定性 RNG、队列/栈/最小堆
│   │   ├── maze_gen.h / .c           # 迷宫生成算法（Backtracker / Prim / 拓展槽位）
│   │   ├── maze_solve.h / .c         # 经典寻路算法（BFS / DFS / A* / Greedy 槽位）
│   │   ├── gui_win32.h / .c          # 纯 C 原生 Win32 GDI 双缓冲可视化总界面
│   │   └── server_win.h / .c         # 内嵌本地 Winsock HTTP 服务与 C 基准套件
│   ├── ui/                           # Web Studio 模式前端资源（index.html / styles.css / app.js）
│   ├── rl/                           # Python 强化学习模块
│   │   ├── maze_env.py               # 网格迷宫强化学习环境（MazeGridEnv）
│   │   ├── rl_agent.py               # 智能体算法槽位（Q-Learning / SARSA）
│   │   ├── rl_experiment.py          # 训练循环、ε 退火、多种子消融与热力图导出
│   │   └── rl_runner.py              # C 引擎调用 Python RL 的 CLI 桥接脚本
│   └── experiments/
│       └── run_experiments.py        # 全项目总实验控制器（输出 JSON 与 Markdown 汇总表）
├── dataset/
│   ├── examples/                     # 内置官方与示范地图（5x7 有环、5x5 不可达、15x15 无环、11x11 多环）
│   ├── generated/                    # 12 张标准生成实验地图存放目录
│   └── manual/                       # 本人独立设计测试图目录（含手算要求说明）
├── datas/                            # 自动化实验输出数据（benchmark JSON 与 experiment_tables.md）
├── report/
│   ├── 实验报告.md                   # 课程实验报告正文
│   └── 智能体交互提示词清单.md        # AI 工具与历次 Prompt 原始记录清单
└── tasks/                            # 课程下发的实验任务书、报告/Prompt 模板与 Agent 使用指南
```

### 4.2 `.txt` 地图文件格式规范

- 首行写整数 `H W`（字符网格高度与宽度，满足 `3 ≤ H, W ≤ 101`）；随后 `H` 行，每行恰好 `W` 个字符。
- 合法字符：`#`（墙）、`.`（道路）、`S`（起点，恰好 1 个）、`T`（终点，恰好 1 个）；最外圈边界必须全部为 `#`。
- 房间网格与字符网格映射：逻辑房间尺寸为 `R × C`（`2 ≤ R, C ≤ 50`）时，字符网格尺寸为 `(2R + 1) × (2C + 1)`，默认起点 `S = (1, 1)`，终点 `T = (2R - 1, 2C - 1)`，坐标统一写作 `(行, 列)` 且从 `0` 开始计数。

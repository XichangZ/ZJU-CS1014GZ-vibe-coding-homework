# -*- coding: utf-8 -*-
"""
code/experiments/run_experiments.py
全项目总实验控制器（串联 C 语言基准实验 + Python 强化学习同图对比 + RL 超参消融实验，
并自动输出结构化 JSON 数据与可直接粘贴进《实验报告.md》的 Markdown 汇总表）。

用法：
    python code/experiments/run_experiments.py --scope all
"""

from __future__ import annotations
import argparse
import json
import subprocess
import sys
from pathlib import Path
from typing import Any, Dict, List

PROJECT_ROOT = Path(__file__).resolve().parents[2]
RL_DIR = PROJECT_ROOT / "code" / "rl"
if str(RL_DIR) not in sys.path:
    sys.path.insert(0, str(RL_DIR))

from maze_env import MazeGridEnv
from rl_experiment import RLTrainConfig, run_rl_ablation_suite, train_and_evaluate_rl


def ensure_c_engine_built() -> Path:
    exe_path = PROJECT_ROOT / "code" / "maze_studio.exe"
    if not exe_path.exists():
        build_bat = PROJECT_ROOT / "build.bat"
        if build_bat.exists():
            subprocess.run(["cmd", "/c", str(build_bat)], cwd=str(PROJECT_ROOT), check=False)
    return exe_path


def attach_rl_to_benchmark(bench_data: Dict[str, Any]) -> None:
    """
    在 C 基准实验保存的【同一张】地图文件上运行 Python 强化学习算法，
    严格满足任务书 4.2 节“比较时使用同一张保存的地图，不要为每个求解器重新生成地图”的要求！
    """
    for item in bench_data.get("generated_maps", []):
        if not item.get("generated"):
            item["solvers"]["rl"] = {
                "status": -1, "found": False, "path_length": -1,
                "expanded_count": 0, "elapsed_us": 0.0, "convergence_episode": None
            }
            continue

        map_file = PROJECT_ROOT / item["file"]
        if not map_file.exists():
            continue
        env = MazeGridEnv.from_file(map_file)
        ep_budget = 450 if item["room_rows"] <= 10 else 1200
        cfg = RLTrainConfig(mode="q_learning", episodes=ep_budget, alpha=0.25, gamma=0.97, seed=42)
        rl_res = train_and_evaluate_rl(env, cfg)
        tr = rl_res["trace"]
        training = rl_res.get("training") or {}
        item["solvers"]["rl"] = {
            "status": tr["status_code"],
            "found": tr["found"],
            "path_length": tr["path_length"],
            "expanded_count": tr["expanded_count"],
            "elapsed_us": tr["elapsed_us"],
            "convergence_episode": training.get("convergence_episode"),
        }

    for sp in bench_data.get("special_maps", []):
        map_file = PROJECT_ROOT / sp["file"]
        if not map_file.exists():
            continue
        env = MazeGridEnv.from_file(map_file)
        cfg = RLTrainConfig(mode="q_learning", episodes=300, alpha=0.25, gamma=0.96, seed=42)
        rl_res = train_and_evaluate_rl(env, cfg)
        tr = rl_res["trace"]
        training = rl_res.get("training") or {}
        sp["solvers"]["rl"] = {
            "status": tr["status_code"],
            "found": tr["found"],
            "path_length": tr["path_length"],
            "expanded_count": tr["expanded_count"],
            "elapsed_us": tr["elapsed_us"],
            "convergence_episode": training.get("convergence_episode"),
        }


def generate_markdown_tables(bench_data: Dict[str, Any], rl_ablation: Dict[str, Any]) -> str:
    """将真实实验结果自动排版为符合任务书第 4 章要求的 Markdown 表格，保存于 datas/experiment_tables.md。"""
    lines: List[str] = [
        "# 自动生成的实验对比数据汇总表",
        "",
        "> 本文件由 `code/experiments/run_experiments.py` 根据真实运行结果自动生成，可直接核对并引用至 `report/实验报告.md` 第 5 章。",
        "",
        "## 1. 迷宫生成与求解综合对比表（12 张标准生成地图）",
        "",
        "| 生成策略 | 逻辑尺寸 | 种子 | 连通无环 | 逻辑死胡同数 | 最短距离(BFS) | BFS(长度/扩展) | DFS(长度/扩展) | A*(长度/扩展) | Greedy(长度/扩展) | RL Q-Learning(长度/收敛回合) |",
        "|---|---:|---:|:---:|---:|---:|---|---|---|---|---|",
    ]

    def fmt_sol(s: Dict[str, Any], is_rl: bool = False) -> str:
        if not s or s.get("status") == -1:
            return "待实现"
        if not s.get("found"):
            return f"未达(扩展{s.get('expanded_count', 0)})"
        if is_rl:
            cep = s.get("convergence_episode") or "-"
            return f"{s['path_length']} / {cep}ep"
        return f"{s['path_length']} / {s['expanded_count']}"

    for m in bench_data.get("generated_maps", []):
        if not m.get("generated"):
            lines.append(
                f"| {m['generator_name']} | {m['room_rows']}×{m['room_cols']} | {m['seed']} | 待生成 | - | - | - | - | - | - | - |"
            )
            continue
        ok_tree = "✓" if (m.get("all_connected") and m.get("is_acyclic")) else "✗"
        sols = m.get("solvers", {})
        lines.append(
            f"| {m['generator_name']} | {m['room_rows']}×{m['room_cols']} | {m['seed']} | {ok_tree} | "
            f"{m['dead_end_rooms']} | {m['shortest_distance']} | "
            f"{fmt_sol(sols.get('bfs'))} | {fmt_sol(sols.get('dfs'))} | "
            f"{fmt_sol(sols.get('astar'))} | {fmt_sol(sols.get('greedy'))} | "
            f"{fmt_sol(sols.get('rl'), is_rl=True)} |"
        )

    lines.extend([
        "",
        "## 2. 有环与不可达地图验证表",
        "",
        "| 测试地图 | 文件路径 | BFS | DFS | A* | Greedy | RL (Q-Learning) |",
        "|---|---|---|---|---|---|---|",
    ])
    for sp in bench_data.get("special_maps", []):
        sols = sp.get("solvers", {})
        lines.append(
            f"| {sp['label']} | `{sp['file']}` | "
            f"{fmt_sol(sols.get('bfs'))} | {fmt_sol(sols.get('dfs'))} | "
            f"{fmt_sol(sols.get('astar'))} | {fmt_sol(sols.get('greedy'))} | "
            f"{fmt_sol(sols.get('rl'), is_rl=True)} |"
        )

    if rl_ablation and rl_ablation.get("implemented"):
        lines.extend([
            "",
            "## 3. 强化学习多组对照与超参数消融实验（3 种子均值 ± 标准差）",
            "",
            "| 实验分组 | 实验配置 | 地图 | 成功率 | 路径长度(均值±SD) | 收敛回合(均值±SD) | 末50回合成功率 | 平均训练耗时(ms) |",
            "|---|---|---|---:|---|---|---|---|",
        ])
        for gname, items in rl_ablation.get("groups", {}).items():
            for it in items:
                if not it.get("implemented"):
                    continue
                plen = f"{it['path_length_mean']} ± {it['path_length_std']}" if it["path_length_mean"] >= 0 else "不可达/截断"
                cep = f"{it['convergence_ep_mean']} ± {it['convergence_ep_std']}" if it["convergence_ep_mean"] else "-"
                lines.append(
                    f"| {gname} | {it['label']} | `{it['map_file']}` | {it['solve_rate']*100:.0f}% | "
                    f"{plen} | {cep} | {it['final_50ep_success_mean']*100:.1f}% | {it['train_ms_mean']} |"
                )

    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="MazeLab Master Experiment Controller")
    parser.add_argument("--scope", default="all", choices=["all", "c_only", "rl_only"])
    args = parser.parse_args()

    datas_dir = PROJECT_ROOT / "datas"
    datas_dir.mkdir(parents=True, exist_ok=True)

    c_bench_file = datas_dir / "c_benchmark_results.json"
    full_bench_file = datas_dir / "benchmark_results.json"

    if args.scope in ("all", "c_only"):
        exe = ensure_c_engine_built()
        if exe.exists():
            subprocess.run([str(exe), "--benchmark"], cwd=str(PROJECT_ROOT), check=False)

    bench_data: Dict[str, Any] = {"generated_maps": [], "special_maps": []}
    if c_bench_file.exists():
        bench_data = json.loads(c_bench_file.read_text(encoding="utf-8"))

    rl_ablation: Dict[str, Any] = {}
    if args.scope in ("all", "rl_only"):
        attach_rl_to_benchmark(bench_data)
        rl_ablation = run_rl_ablation_suite(PROJECT_ROOT)

    full_bench_file.write_text(
        json.dumps(bench_data, ensure_ascii=False, indent=2), encoding="utf-8"
    )

    md_tables = generate_markdown_tables(bench_data, rl_ablation)
    (datas_dir / "experiment_tables.md").write_text(md_tables, encoding="utf-8")
    print("[ExperimentController] 实验控制流水线执行完成！输出目录: datas/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

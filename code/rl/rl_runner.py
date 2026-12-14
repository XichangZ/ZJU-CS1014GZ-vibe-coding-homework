# -*- coding: utf-8 -*-
"""
code/rl/rl_runner.py
命令行桥接器：由 C 桌面引擎 `maze_studio.exe` 在用户点击“强化学习训练并探路”时调用，
也可独立在终端运行以测试单张迷宫上的强化学习效果。
"""

from __future__ import annotations
import argparse
import json
import sys
from pathlib import Path

# 确保同目录模块可被直接导入
THIS_DIR = Path(__file__).resolve().parent
if str(THIS_DIR) not in sys.path:
    sys.path.insert(0, str(THIS_DIR))

from maze_env import MazeGridEnv
from rl_experiment import RLTrainConfig, train_and_evaluate_rl


def main() -> int:
    parser = argparse.ArgumentParser(description="MazeLab Python RL Runner")
    parser.add_argument("--map", required=True, help="输入迷宫 .txt 文件路径")
    parser.add_argument("--out", required=True, help="输出 JSON 结果文件路径")
    parser.add_argument("--mode", default="q_learning", choices=["q_learning", "sarsa"])
    parser.add_argument("--episodes", type=int, default=500)
    parser.add_argument("--max-steps", type=int, default=0)
    parser.add_argument("--alpha", type=float, default=0.25)
    parser.add_argument("--gamma", type=float, default=0.96)
    parser.add_argument("--eps-start", type=float, default=1.0)
    parser.add_argument("--eps-end", type=float, default=0.05)
    parser.add_argument("--schedule", default="exponential", choices=["exponential", "linear", "cosine"])
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)

    try:
        env = MazeGridEnv.from_file(args.map)
        cfg = RLTrainConfig(
            mode=args.mode,
            episodes=max(10, min(20000, args.episodes)),
            max_steps=max(0, args.max_steps),
            alpha=max(0.001, min(1.0, args.alpha)),
            gamma=max(0.1, min(0.9999, args.gamma)),
            epsilon_start=max(0.0, min(1.0, args.eps_start)),
            epsilon_end=max(0.0, min(1.0, args.eps_end)),
            epsilon_schedule=args.schedule,
            seed=args.seed,
        )
        result = train_and_evaluate_rl(env, cfg)
    except Exception as exc:
        result = {
            "ok": False,
            "error": f"Python RL 运行异常: {exc}",
        }

    out_path.write_text(json.dumps(result, ensure_ascii=False), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

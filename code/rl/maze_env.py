# -*- coding: utf-8 -*-
"""
code/rl/maze_env.py
迷宫强化学习标准交互环境（纯 Python 标准库实现，零第三方依赖，开箱即用）。

严格对齐《实验任务书》2.3 & 2.4 节约定：
  - 坐标表示为 (row, col)，从 (0, 0) 开始；
  - 动作空间为 4 个离散方向，顺序严格为：
      0: UP    (-1,  0)
      1: RIGHT ( 0, +1)
      2: DOWN  (+1,  0)
      3: LEFT  ( 0, -1)
  - '#' 为不可通行墙壁，'.', 'S', 'T' 为可通行格子。
"""

from __future__ import annotations
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

# 四邻接方向定义（与 C 核心引擎 DR/DC 严格一致）
ACTION_UP = 0
ACTION_RIGHT = 1
ACTION_DOWN = 2
ACTION_LEFT = 3

ACTION_DELTAS: Tuple[Tuple[int, int], ...] = (
    (-1, 0),  # 0: 上 UP
    (0, 1),   # 1: 右 RIGHT
    (1, 0),   # 2: 下 DOWN
    (0, -1),  # 3: 左 LEFT
)
ACTION_NAMES: Tuple[str, ...] = ("UP", "RIGHT", "DOWN", "LEFT")
ACTION_ARROWS: Tuple[str, ...] = ("↑", "→", "↓", "←")


@dataclass
class RewardConfig:
    """强化学习基础奖励参数配置（可在实验控制器中作消融对比）。"""
    goal_reward: float = 100.0        # 到达终点 T 的正奖励
    step_penalty: float = -1.0        # 每移动一步的时间代价（鼓励最短路径）
    wall_penalty: float = -5.0        # 撞墙惩罚（智能体留在原地）
    revisit_penalty: float = -0.35    # 重复踏入已访问格的轻微惩罚（抑制原地打转）
    potential_scale: float = 0.0      # 基于曼哈顿距离势函数的 shaping 系数（默认 0 保持无偏）


class MazeGridEnv:
    """离散网格迷宫强化学习环境（Gymnasium 风格 reset/step 接口）。"""

    def __init__(self, grid_lines: List[str], reward_cfg: Optional[RewardConfig] = None) -> None:
        self.height = len(grid_lines)
        self.width = len(grid_lines[0]) if self.height > 0 else 0
        self.grid: List[str] = list(grid_lines)
        self.reward_cfg = reward_cfg or RewardConfig()

        self.start: Tuple[int, int] = (1, 1)
        self.target: Tuple[int, int] = (self.height - 2, self.width - 2)
        self.walkable_count: int = 0

        s_found = 0
        t_found = 0
        for r in range(self.height):
            if len(self.grid[r]) != self.width:
                raise ValueError(f"第 {r} 行宽度 ({len(self.grid[r])}) 与声明宽度 ({self.width}) 不一致")
            for c, ch in enumerate(self.grid[r]):
                if ch not in ("#", ".", "S", "T"):
                    raise ValueError(f"非法地图字符 '{ch}' 位于 ({r}, {c})")
                if r in (0, self.height - 1) or c in (0, self.width - 1):
                    if ch != "#":
                        raise ValueError(f"外圈边界必须全部为墙 '#'，违规位置 ({r}, {c})")
                if ch != "#":
                    self.walkable_count += 1
                if ch == "S":
                    self.start = (r, c)
                    s_found += 1
                elif ch == "T":
                    self.target = (r, c)
                    t_found += 1

        if s_found != 1 or t_found != 1:
            raise ValueError(f"地图必须恰好包含 1 个 S 和 1 个 T（当前 S={s_found}, T={t_found}）")

        self.num_actions = 4
        self.state: Tuple[int, int] = self.start
        self.steps_taken: int = 0
        self.visit_counts: List[List[int]] = [
            [0] * self.width for _ in range(self.height)
        ]

    @classmethod
    def from_file(cls, filepath: str | Path, reward_cfg: Optional[RewardConfig] = None) -> "MazeGridEnv":
        text = Path(filepath).read_text(encoding="utf-8-sig")
        return cls.from_string(text, reward_cfg=reward_cfg)

    @classmethod
    def from_string(cls, content: str, reward_cfg: Optional[RewardConfig] = None) -> "MazeGridEnv":
        raw_lines = [ln.strip() for ln in content.splitlines() if ln.strip()]
        if not raw_lines:
            raise ValueError("地图文件内容为空")
        header = raw_lines[0].split()
        if len(header) != 2:
            raise ValueError("地图首行必须为 'H W' 两个整数")
        H, W = int(header[0]), int(header[1])
        if not (3 <= H <= 101 and 3 <= W <= 101):
            raise ValueError(f"地图尺寸超出范围 [3, 101]: {H}x{W}")
        if len(raw_lines) - 1 != H:
            raise ValueError(f"地图声明行数 {H}，实际读取到 {len(raw_lines) - 1} 行")
        grid_lines = raw_lines[1 : 1 + H]
        for idx, ln in enumerate(grid_lines):
            if len(ln) != W:
                raise ValueError(f"第 {idx} 行字符数 ({len(ln)}) 与声明列数 {W} 不匹配")
        return cls(grid_lines, reward_cfg=reward_cfg)

    def is_walkable(self, r: int, c: int) -> bool:
        return 0 <= r < self.height and 0 <= c < self.width and self.grid[r][c] != "#"

    def valid_actions(self, state: Tuple[int, int]) -> List[int]:
        """返回当前格子不会撞墙的可行动作列表（按上、右、下、左顺序）。"""
        r, c = state
        acts: List[int] = []
        for a, (dr, dc) in enumerate(ACTION_DELTAS):
            if self.is_walkable(r + dr, c + dc):
                acts.append(a)
        return acts

    def manhattan_to_target(self, state: Tuple[int, int]) -> int:
        return abs(state[0] - self.target[0]) + abs(state[1] - self.target[1])

    def recommended_max_steps(self) -> int:
        """根据迷宫可通行规模自动给出合理的单回合最大步数上限。"""
        return max(120, self.walkable_count * 4)

    def reset(self) -> Tuple[int, int]:
        """重置智能体到起点 S，清空本回合访问计数。"""
        self.state = self.start
        self.steps_taken = 0
        for r in range(self.height):
            row = self.visit_counts[r]
            for c in range(self.width):
                row[c] = 0
        self.visit_counts[self.start[0]][self.start[1]] = 1
        return self.state

    def step(
        self,
        action: int,
        max_steps: Optional[int] = None,
        custom_reward_fn=None,
    ) -> Tuple[Tuple[int, int], float, bool, bool, Dict]:
        """
        执行一步动作，返回 (next_state, reward, terminated, truncated, info)。
        """
        if action < 0 or action >= 4:
            raise ValueError(f"非法动作编号: {action}（仅允许 0..3）")

        r, c = self.state
        dr, dc = ACTION_DELTAS[action]
        nr, nc = r + dr, c + dc
        self.steps_taken += 1

        hit_wall = not self.is_walkable(nr, nc)
        if hit_wall:
            next_state = (r, c)
        else:
            next_state = (nr, nc)

        self.visit_counts[next_state[0]][next_state[1]] += 1
        revisit_count = self.visit_counts[next_state[0]][next_state[1]] - 1
        reached_goal = (next_state == self.target)

        if custom_reward_fn is not None:
            reward = float(
                custom_reward_fn(
                    state=self.state,
                    action=action,
                    next_state=next_state,
                    hit_wall=hit_wall,
                    reached_goal=reached_goal,
                    revisit_count=revisit_count,
                )
            )
        else:
            cfg = self.reward_cfg
            if reached_goal:
                reward = cfg.goal_reward
            elif hit_wall:
                reward = cfg.wall_penalty
            else:
                reward = cfg.step_penalty
                if revisit_count > 0:
                    reward += cfg.revisit_penalty
                if cfg.potential_scale != 0.0:
                    prev_d = self.manhattan_to_target(self.state)
                    next_d = self.manhattan_to_target(next_state)
                    reward += cfg.potential_scale * (prev_d - next_d)

        prev_state = self.state
        self.state = next_state

        limit = max_steps if max_steps is not None else self.recommended_max_steps()
        terminated = reached_goal
        truncated = (not terminated) and (self.steps_taken >= limit)

        info = {
            "prev_state": prev_state,
            "hit_wall": hit_wall,
            "reached_goal": reached_goal,
            "revisit_count": revisit_count,
            "steps_taken": self.steps_taken,
        }
        return next_state, reward, terminated, truncated, info

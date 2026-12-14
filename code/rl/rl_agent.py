# -*- coding: utf-8 -*-
"""
code/rl/rl_agent.py
迷宫强化学习智能体接口文件（由你在此处补充核心 RL 算法代码）。

===============================================================================
接口说明：
  - 实验控制代码（回合循环、ε 衰减调度、多种子统计、超参消融、Q 表热力图导出与前端联动）
    已全部在 `code/rl/rl_experiment.py` 与 `code/rl/rl_runner.py` 中搭建完毕！
  - 你只需在本文件中完成下方标注了 `##YOUR CODE HERE##` 的核心算法逻辑，
    并将顶部的 `IS_RL_IMPLEMENTED = False` 改为 `True` 即可在总界面中一键训练与探路！
===============================================================================
"""

from __future__ import annotations
import random
from typing import List, Optional, Tuple

from maze_env import MazeGridEnv

# 完成下方 ##YOUR CODE HERE## 后，请将此标志设为 True（总界面状态徽章将自动变更为“已就绪”）
IS_RL_IMPLEMENTED = True


class RLMazeAgent:
    """
    表格型强化学习迷宫寻路智能体（支持 Q-Learning / SARSA 等 TD 控制方法）。

    属性说明：
      - self.height, self.width : 迷宫字符网格尺寸 H, W
      - self.num_actions        : 动作总数 4（0:上, 1:右, 2:下, 3:左）
      - self.mode               : 算法模式字符串，默认 "q_learning" 或 "sarsa"
      - self.alpha              : 学习率 α ∈ (0, 1]
      - self.gamma              : 折扣因子 γ ∈ (0, 1]
      - self.rng                : 绑定种子的独立随机数生成器 random.Random(seed)
      - self.q_table            : 三维 Q 表 self.q_table[r][c][a]，初始全为 0.0
    """

    def __init__(
        self,
        env: MazeGridEnv,
        mode: str = "q_learning",
        alpha: float = 0.25,
        gamma: float = 0.96,
        seed: int = 42,
    ) -> None:
        self.env = env
        self.height = env.height
        self.width = env.width
        self.num_actions = 4
        self.mode = mode.lower()
        self.alpha = float(alpha)
        self.gamma = float(gamma)
        self.rng = random.Random(seed)

        # 三维 Q 值表: q_table[row][col][action] -> float
        self.q_table: List[List[List[float]]] = [
            [[0.0 for _ in range(self.num_actions)] for _ in range(self.width)]
            for _ in range(self.height)
        ]

    def get_q_values(self, state: Tuple[int, int]) -> List[float]:
        """读取状态 (r, c) 下 4 个方向 [UP, RIGHT, DOWN, LEFT] 的 Q 值列表。"""
        r, c = state
        return self.q_table[r][c]

    # -------------------------------------------------------------------------
    # [强化学习核心必做 1] ε-greedy 动作选择策略
    # -------------------------------------------------------------------------
    def select_action(
        self,
        state: Tuple[int, int],
        epsilon: float = 0.1,
        greedy: bool = False,
    ) -> int:
        """
        根据当前状态 state=(r, c) 选择动作 a ∈ {0, 1, 2, 3}。

        参数：
          - state   : 当前坐标 (r, c)
          - epsilon : 探索概率 ε ∈ [0, 1]
          - greedy  : 若为 True（测试评估阶段），强制完全贪心选择（不作随机探索）

        返回：
          - int: 选中的动作编号（0:上, 1:右, 2:下, 3:左）
        """
        # ##YOUR CODE HERE## (Python 强化学习接口 1：ε-greedy 动作选择)
        # 建议实现步骤：
        # 1. 若 (not greedy) 且 (self.rng.random() < epsilon)：
        #      可从 0..3（或 self.env.valid_actions(state)）中随机采样一个动作返回；
        # 2. 否则执行贪心利用 (Exploitation)：
        #      读取 q_vals = self.get_q_values(state)
        #      找出最大 Q 值 max_q = max(q_vals)
        #      收集所有等于 max_q 的并列最优动作 best_actions = [a for a, q in enumerate(q_vals) if abs(q - max_q) < 1e-9]
        #      - 若 greedy=True（最终路径展示），可返回 best_actions[0] 保持上/右/下/左确定性顺序；
        #      - 若在训练期，可用 self.rng.choice(best_actions) 随机打破平局以鼓励均匀探索！
        if(not greedy and self.rng.random() < epsilon):
            out = int(self.rng.randint(0, self.num_actions - 1))
            return out
        else:
            q_vals = self.get_q_values(state)
            max_q = max(q_vals)
            best_actions = [a for a,q in enumerate(q_vals) if abs(q - max_q)<1e-9]
            if(greedy):
                return best_actions[0]
            else:
                return int(self.rng.choice(best_actions))
    # -------------------------------------------------------------------------
    # [强化学习核心必做 2] 时序差分 (TD) Q 值更新规则
    # -------------------------------------------------------------------------
    def update(
        self,
        state: Tuple[int, int],
        action: int,
        reward: float,
        next_state: Tuple[int, int],
        next_action: Optional[int],
        terminated: bool,
    ) -> float:
        """
        根据单步交互经验 (s, a, r, s', a', terminated) 更新 Q 表，并返回 TD 误差 |δ|。

        参数：
          - state       : 当前状态 s = (r, c)
          - action      : 当前执行动作 a ∈ {0, 1, 2, 3}
          - reward      : 环境即时奖励 r
          - next_state  : 转移后的下一状态 s' = (nr, nc)
          - next_action : 在 SARSA 模式下由策略预先选出的下一动作 a'（Q-Learning 模式下可忽略）
          - terminated  : 是否已抵达终点 T（若为 True，则未来折扣价值为 0.0）

        返回：
          - float: 本步 TD 误差绝对值 abs(td_target - old_q)，供实验控制器绘制收敛曲线
        """
        # ##YOUR CODE HERE## (Python 强化学习接口 2：Q-Learning / SARSA 更新公式)
        # 建议实现步骤：
        # 1. 读取当前估计值 old_q = self.q_table[state[0]][state[1]][action]
        # 2. 计算 TD 目标值 td_target：
        #      - 若 terminated 为 True：td_target = reward
        #      - 否则：
        #          * 若 self.mode == "sarsa" 且 next_action is not None：
        #              next_q = self.q_table[next_state[0]][next_state[1]][next_action]
        #          * 否则（默认 Q-Learning）：
        #              next_q = max(self.q_table[next_state[0]][next_state[1]])
        #          td_target = reward + self.gamma * next_q
        # 3. 计算 td_error = td_target - old_q
        # 4. 更新 Q 表：self.q_table[state[0]][state[1]][action] = old_q + self.alpha * td_error
        # 5. return abs(td_error)
        old_q = self.q_table[state[0]][state[1]][action]
        if(terminated):
            td_target = reward
        else:
            if(self.mode == "sarsa" and next_action is not None):
                next_q = self.q_table[next_state[0]][next_state[1]][next_action]
            else:
                next_q = max(self.q_table[next_state[0]][next_state[1]])
            td_target = reward + self.gamma * next_q
        td_error = td_target - old_q
        self.q_table[state[0]][state[1]][action] = old_q + self.alpha * td_error
        return float(abs(td_error))

    # -------------------------------------------------------------------------
    # [强化学习可选拓展] 自定义奖励塑形函数 (Reward Shaping)
    # -------------------------------------------------------------------------
    def custom_reward(
        self,
        state: Tuple[int, int],
        action: int,
        next_state: Tuple[int, int],
        hit_wall: bool,
        reached_goal: bool,
        revisit_count: int,
    ) -> Optional[float]:
        """
        可选的自定义奖励函数：
          - 默认返回 None，表示直接使用实验控制器传入的标准 RewardConfig 奖励设定；
          - 若你想在实验中自行设计势函数奖励或特殊惩罚机制，可在此处返回 float 奖励值！
        """
        # ##YOUR CODE HERE## (可选：如需自定义奖励设计可在此编写，否则保持 return None 即可)
        return None

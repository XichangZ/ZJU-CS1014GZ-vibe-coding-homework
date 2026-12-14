# -*- coding: utf-8 -*-
"""
code/rl/rl_experiment.py
强化学习实验控制器（完整实现：训练调度、ε 退火控制、贪心策略评估、Q 表热力图与轨迹导出、
多种子统计聚合及超参数消融对比实验）。
"""

from __future__ import annotations
import csv
import json
import math
import statistics
import time
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

from maze_env import ACTION_ARROWS, ACTION_DELTAS, MazeGridEnv, RewardConfig
from rl_agent import IS_RL_IMPLEMENTED, RLMazeAgent


@dataclass
class RLTrainConfig:
    """强化学习单次或批量实验控制参数。"""
    mode: str = "q_learning"              # "q_learning" 或 "sarsa"
    episodes: int = 500                   # 训练总回合数
    max_steps: int = 0                    # 每回合步数上限 (0 表示按迷宫规模自适应)
    alpha: float = 0.25                   # 初始学习率 α
    alpha_min: float = 0.05               # 最小学习率（启用学习率衰减时生效）
    decay_alpha: bool = False             # 是否线性衰减学习率
    gamma: float = 0.96                   # 折扣因子 γ
    epsilon_start: float = 1.0            # 初始探索率 ε_0
    epsilon_end: float = 0.05             # 终态探索率 ε_min
    epsilon_schedule: str = "exponential" # "exponential" | "linear" | "cosine"
    eval_interval: int = 20               # 每隔多少回合执行一次无噪贪心策略评估
    seed: int = 42                        # 随机种子


def compute_scheduled_epsilon(ep: int, total_eps: int, cfg: RLTrainConfig) -> float:
    """计算第 ep 回合（0-indexed）的探索率 ε。"""
    if total_eps <= 1:
        return cfg.epsilon_end
    progress = min(1.0, max(0.0, ep / float(total_eps - 1)))

    if cfg.epsilon_schedule == "linear":
        # 前 80% 回合线性衰减至 epsilon_end，后 20% 保持稳定利用
        ratio = min(1.0, progress / 0.8)
        return cfg.epsilon_start + (cfg.epsilon_end - cfg.epsilon_start) * ratio

    if cfg.epsilon_schedule == "cosine":
        cosine = 0.5 * (1.0 + math.cos(math.pi * progress))
        return cfg.epsilon_end + (cfg.epsilon_start - cfg.epsilon_end) * cosine

    # 默认指数退火：确保到 85% 训练进度附近平滑收敛到 epsilon_end
    if cfg.epsilon_start <= cfg.epsilon_end or cfg.epsilon_start <= 0:
        return cfg.epsilon_end
    target_ratio = max(1e-4, cfg.epsilon_end / cfg.epsilon_start)
    decay_rate = math.pow(target_ratio, 1.0 / max(1.0, 0.85 * (total_eps - 1)))
    val = cfg.epsilon_start * math.pow(decay_rate, ep)
    return max(cfg.epsilon_end, val)


def moving_average(series: Sequence[float], window: int = 15) -> List[float]:
    """计算滑动窗口均值曲线，便于前端与实验报告平滑展示收敛趋势。"""
    if not series:
        return []
    out: List[float] = []
    running = 0.0
    for i, val in enumerate(series):
        running += val
        if i >= window:
            running -= series[i - window]
            out.append(round(running / window, 4))
        else:
            out.append(round(running / (i + 1), 4))
    return out


def rollout_greedy_policy(
    env: MazeGridEnv,
    agent: RLMazeAgent,
    max_eval_steps: Optional[int] = None,
) -> Dict[str, Any]:
    """
    在 ε=0 纯贪心策略下推演一条轨迹，输出与 C 引擎 SearchTrace 完全兼容的格式，
    同时附带 Q 值热力图与策略方向向量场！
    """
    limit = max_eval_steps or max(env.walkable_count * 2, 100)
    state = env.start

    expanded_set = set()
    trace_steps: List[Dict[str, Any]] = []
    trajectory: List[List[int]] = [[state[0], state[1]]]

    visited_state_step: Dict[Tuple[int, int], int] = {state: 0}
    reached_goal = (state == env.target)
    loop_detected = False

    def record_cell(cell: Tuple[int, int]) -> None:
        if cell not in expanded_set:
            expanded_set.add(cell)
            disc: List[List[int]] = []
            for dr, dc in ACTION_DELTAS:
                nr, nc = cell[0] + dr, cell[1] + dc
                if env.is_walkable(nr, nc) and (nr, nc) not in expanded_set:
                    disc.append([nr, nc])
            trace_steps.append({"cell": [cell[0], cell[1]], "disc": disc})

    record_cell(state)

    step_idx = 0
    while not reached_goal and step_idx < limit:
        action = agent.select_action(state, epsilon=0.0, greedy=True)
        dr, dc = ACTION_DELTAS[action]
        nr, nc = state[0] + dr, state[1] + dc

        if not env.is_walkable(nr, nc):
            # 贪心动作撞墙说明策略在该状态尚未收敛，立即终止推演避免死循环
            loop_detected = True
            break

        next_state = (nr, nc)
        step_idx += 1
        trajectory.append([next_state[0], next_state[1]])
        record_cell(next_state)

        if next_state == env.target:
            reached_goal = True
            break

        if next_state in visited_state_step:
            # 确定性贪心策略再次回到已访问状态必然形成死循环，提前截断
            loop_detected = True
            break

        visited_state_step[next_state] = step_idx
        state = next_state

    # 提取状态价值热力图 V(s) = max_a Q(s,a) 与最优策略方向箭头网格
    raw_v: List[List[Optional[float]]] = [[None] * env.width for _ in range(env.height)]
    policy_arrows: List[List[str]] = [[""] * env.width for _ in range(env.height)]
    policy_actions: List[List[int]] = [[-1] * env.width for _ in range(env.height)]
    walkable_v_vals: List[float] = []

    for r in range(env.height):
        for c in range(env.width):
            if not env.is_walkable(r, c):
                continue
            if (r, c) == env.target:
                policy_arrows[r][c] = "T"
                raw_v[r][c] = env.reward_cfg.goal_reward
                walkable_v_vals.append(raw_v[r][c])
                continue
            q_vals = agent.get_q_values((r, c))
            max_q = max(q_vals)
            best_a = 0
            for a_idx, qv in enumerate(q_vals):
                if abs(qv - max_q) < 1e-9:
                    best_a = a_idx
                    break
            raw_v[r][c] = round(max_q, 4)
            walkable_v_vals.append(max_q)
            policy_actions[r][c] = best_a
            policy_arrows[r][c] = ACTION_ARROWS[best_a]

    # 归一化热力值到 [0.0, 1.0]，方便前端 Canvas 直接着色
    v_min = min(walkable_v_vals) if walkable_v_vals else 0.0
    v_max = max(walkable_v_vals) if walkable_v_vals else 1.0
    v_span = (v_max - v_min) if abs(v_max - v_min) > 1e-9 else 1.0

    norm_heatmap: List[List[float]] = [[-1.0] * env.width for _ in range(env.height)]
    rounded_q_grid: List[List[List[float]]] = [
        [[round(x, 3) for x in agent.q_table[r][c]] for c in range(env.width)]
        for r in range(env.height)
    ]
    for r in range(env.height):
        for c in range(env.width):
            if raw_v[r][c] is not None:
                norm_heatmap[r][c] = round((raw_v[r][c] - v_min) / v_span, 4)

    if reached_goal:
        status = "FOUND"
        status_code = 0
        path_length = len(trajectory) - 1
        msg = f"RL 策略寻路成功！路径长度 = {path_length} 步，途经 {len(expanded_set)} 个状态"
    else:
        status = "LIMIT_REACHED"
        status_code = 2
        path_length = -1
        reason = "检测到策略环路或撞墙" if loop_detected else f"超过最大推演步数 {limit}"
        msg = f"RL 贪心策略未抵达终点（{reason}，可尝试增加训练回合数或调整 α/γ/ε，若为不可达图则符合预期）"

    return {
        "status": status,
        "status_code": status_code,
        "found": reached_goal,
        "path_length": path_length,
        "path_count": len(trajectory) if reached_goal else 0,
        "expanded_count": len(expanded_set),
        "step_count": len(trace_steps),
        "steps": trace_steps,
        "path": trajectory if reached_goal else [],
        "loop_detected": loop_detected,
        "message": msg,
        "v_heatmap": norm_heatmap,
        "q_grid": rounded_q_grid,
        "policy_arrows": policy_arrows,
        "policy_actions": policy_actions,
    }


def train_and_evaluate_rl(
    env: MazeGridEnv,
    cfg: RLTrainConfig,
    reward_cfg: Optional[RewardConfig] = None,
) -> Dict[str, Any]:
    """
    执行单次完整的强化学习训练与评估控制流程。
    若学生的 RLMazeAgent 尚未实现，捕获 NotImplementedError 并优雅返回待补充提示。
    """
    if reward_cfg is not None:
        env.reward_cfg = reward_cfg

    max_steps = cfg.max_steps if cfg.max_steps > 0 else env.recommended_max_steps()
    agent = RLMazeAgent(
        env=env,
        mode=cfg.mode,
        alpha=cfg.alpha,
        gamma=cfg.gamma,
        seed=cfg.seed,
    )

    # 先快速探测学生是否已实现 select_action 与 update
    try:
        probe_s = env.reset()
        probe_a = agent.select_action(probe_s, epsilon=0.5, greedy=False)
        _ = agent.update(probe_s, int(probe_a), -1.0, probe_s, int(probe_a), False)
    except NotImplementedError as exc:
        return {
            "ok": True,
            "implemented": False,
            "trace": {
                "algorithm": f"rl_{cfg.mode}",
                "status": "NOT_IMPLEMENTED",
                "status_code": -1,
                "found": False,
                "path_length": -1,
                "path_count": 0,
                "expanded_count": 0,
                "step_count": 0,
                "elapsed_us": 0.0,
                "path_valid": False,
                "message": f"[Python 强化学习待实现] {exc}",
                "steps": [],
                "path": [],
            },
            "training": None,
            "rl_overlay": None,
        }

    # 重新初始化干净的智能体开始正式训练
    agent = RLMazeAgent(
        env=env,
        mode=cfg.mode,
        alpha=cfg.alpha,
        gamma=cfg.gamma,
        seed=cfg.seed,
    )

    ep_rewards: List[float] = []
    ep_steps: List[int] = []
    ep_success: List[int] = []
    ep_td_errors: List[float] = []
    ep_epsilons: List[float] = []
    convergence_episode: Optional[int] = None
    consecutive_eval_hits = 0

    def reward_hook(**kwargs):
        return agent.custom_reward(**kwargs)

    # 检测学生是否启用了 custom_reward
    use_custom_reward = (
        agent.custom_reward(env.start, 0, env.start, False, False, 0) is not None
    )
    r_fn = reward_hook if use_custom_reward else None

    t0 = time.perf_counter()

    for ep in range(cfg.episodes):
        eps = compute_scheduled_epsilon(ep, cfg.episodes, cfg)
        if cfg.decay_alpha and cfg.episodes > 1:
            progress = ep / float(cfg.episodes - 1)
            agent.alpha = cfg.alpha + (cfg.alpha_min - cfg.alpha) * progress

        state = env.reset()
        total_reward = 0.0
        td_err_sum = 0.0
        step_cnt = 0
        reached = False

        # On-policy SARSA 在回合开始时先选出初始动作 a_0
        action = agent.select_action(state, epsilon=eps, greedy=False)

        while True:
            next_state, reward, terminated, truncated, _ = env.step(
                action, max_steps=max_steps, custom_reward_fn=r_fn
            )
            step_cnt += 1
            total_reward += reward

            if terminated or truncated:
                td_err = agent.update(
                    state=state,
                    action=action,
                    reward=reward,
                    next_state=next_state,
                    next_action=None,
                    terminated=terminated,
                )
                td_err_sum += td_err
                reached = terminated
                break

            next_action = agent.select_action(next_state, epsilon=eps, greedy=False)
            td_err = agent.update(
                state=state,
                action=action,
                reward=reward,
                next_state=next_state,
                next_action=next_action,
                terminated=False,
            )
            td_err_sum += td_err
            state = next_state
            action = next_action

        ep_rewards.append(round(total_reward, 3))
        ep_steps.append(step_cnt)
        ep_success.append(1 if reached else 0)
        ep_td_errors.append(round(td_err_sum / max(1, step_cnt), 4))
        ep_epsilons.append(round(eps, 4))

        # 周期性执行纯贪心评估，检测稳定收敛回合号
        if cfg.eval_interval > 0 and ((ep + 1) % cfg.eval_interval == 0 or ep == cfg.episodes - 1):
            eval_res = rollout_greedy_policy(env, agent)
            if eval_res["found"]:
                consecutive_eval_hits += 1
                if convergence_episode is None and consecutive_eval_hits >= 2:
                    convergence_episode = ep + 1
            else:
                consecutive_eval_hits = 0

    train_elapsed_us = (time.perf_counter() - t0) * 1_000_000.0

    # 终态贪心策略推演
    rollout = rollout_greedy_policy(env, agent)
    if convergence_episode is None and rollout["found"]:
        convergence_episode = cfg.episodes

    tail_n = min(50, len(ep_success))
    recent_success_rate = (
        round(sum(ep_success[-tail_n:]) / float(tail_n), 4) if tail_n > 0 else 0.0
    )

    trace_payload = {
        "algorithm": f"rl_{cfg.mode}",
        "status": rollout["status"],
        "status_code": rollout["status_code"],
        "found": rollout["found"],
        "path_length": rollout["path_length"],
        "path_count": rollout["path_count"],
        "expanded_count": rollout["expanded_count"],
        "step_count": rollout["step_count"],
        "elapsed_us": round(train_elapsed_us, 2),
        "path_valid": rollout["found"],
        "message": rollout["message"],
        "steps": rollout["steps"],
        "path": rollout["path"],
    }

    return {
        "ok": True,
        "implemented": True,
        "flag_marked": IS_RL_IMPLEMENTED,
        "config": asdict(cfg),
        "trace": trace_payload,
        "training": {
            "episodes": cfg.episodes,
            "max_steps_per_episode": max_steps,
            "train_elapsed_ms": round(train_elapsed_us / 1000.0, 2),
            "convergence_episode": convergence_episode,
            "final_50ep_success_rate": recent_success_rate,
            "rewards": ep_rewards,
            "rewards_ma": moving_average(ep_rewards, window=15),
            "steps": ep_steps,
            "steps_ma": moving_average(ep_steps, window=15),
            "td_errors_ma": moving_average(ep_td_errors, window=15),
            "epsilons": ep_epsilons,
        },
        "rl_overlay": {
            "v_heatmap": rollout["v_heatmap"],
            "q_grid": rollout["q_grid"],
            "policy_arrows": rollout["policy_arrows"],
            "policy_actions": rollout["policy_actions"],
        },
    }


def run_multi_seed_group(
    map_path: Path,
    label: str,
    base_cfg: RLTrainConfig,
    seeds: Sequence[int] = (1, 2, 3),
) -> Dict[str, Any]:
    """
    在固定地图上使用多个随机种子执行配对重复实验，计算均值±标准差及平均收敛曲线！
    """
    env = MazeGridEnv.from_file(map_path)
    runs: List[Dict[str, Any]] = []
    for sd in seeds:
        cfg = RLTrainConfig(**{**asdict(base_cfg), "seed": sd})
        res = train_and_evaluate_rl(env, cfg)
        if not res.get("implemented", False):
            return {
                "label": label,
                "implemented": False,
                "message": res["trace"]["message"],
            }
        runs.append(res)

    n_eps = base_cfg.episodes
    mean_rewards_ma = [
        round(
            sum(r["training"]["rewards_ma"][i] for r in runs) / len(runs), 3
        )
        for i in range(n_eps)
    ]
    mean_steps_ma = [
        round(
            sum(r["training"]["steps_ma"][i] for r in runs) / len(runs), 3
        )
        for i in range(n_eps)
    ]

    found_runs = [r for r in runs if r["trace"]["found"]]
    path_lengths = [r["trace"]["path_length"] for r in found_runs]
    conv_eps = [
        r["training"]["convergence_episode"]
        for r in runs
        if r["training"]["convergence_episode"] is not None
    ]
    train_times = [r["training"]["train_elapsed_ms"] for r in runs]
    succ_rates = [r["training"]["final_50ep_success_rate"] for r in runs]

    return {
        "label": label,
        "implemented": True,
        "map_file": str(map_path.name),
        "mode": base_cfg.mode,
        "alpha": base_cfg.alpha,
        "gamma": base_cfg.gamma,
        "epsilon_schedule": base_cfg.epsilon_schedule,
        "episodes": base_cfg.episodes,
        "seeds": list(seeds),
        "solve_rate": round(len(found_runs) / float(len(runs)), 4),
        "path_length_mean": round(statistics.mean(path_lengths), 2) if path_lengths else -1,
        "path_length_std": round(statistics.pstdev(path_lengths), 2) if len(path_lengths) > 1 else 0.0,
        "convergence_ep_mean": round(statistics.mean(conv_eps), 1) if conv_eps else None,
        "convergence_ep_std": round(statistics.pstdev(conv_eps), 1) if len(conv_eps) > 1 else 0.0,
        "final_50ep_success_mean": round(statistics.mean(succ_rates), 4),
        "train_ms_mean": round(statistics.mean(train_times), 2),
        "curve_rewards_ma": mean_rewards_ma,
        "curve_steps_ma": mean_steps_ma,
    }


def run_rl_ablation_suite(project_root: Path) -> Dict[str, Any]:
    """
    运行全套强化学习对照与超参数消融实验：
      - 实验组 A：Q-Learning vs SARSA（在有环迷宫与 10x10 标准迷宫上对照）
      - 实验组 B：学习率 α ∈ {0.05, 0.25, 0.50} 敏感性实验
      - 实验组 C：折扣因子 γ ∈ {0.85, 0.96, 0.99} 与探索退火策略（指数 vs 线性）消融实验
      - 实验组 D：不可达迷宫截断安全性检验
    结果保存至 datas/rl_experiments.json 与 datas/rl_summary.csv。
    """
    datas_dir = project_root / "datas"
    datas_dir.mkdir(parents=True, exist_ok=True)

    loop_map = project_root / "dataset" / "examples" / "official_loop_5x7.txt"
    braid_map = project_root / "dataset" / "examples" / "demo_braided_11x11.txt"
    unreach_map = project_root / "dataset" / "examples" / "official_unreachable_5x5.txt"
    gen_10x10 = project_root / "dataset" / "generated" / "backtracker_10x10_seed1.txt"

    # 若尚未生成 10x10 C 迷宫，则使用内置 11x11 示例迷宫作为消融基准图
    target_bench_map = gen_10x10 if gen_10x10.exists() else (braid_map if braid_map.exists() else loop_map)

    groups: Dict[str, List[Dict[str, Any]]] = {
        "algo_comparison": [],
        "alpha_ablation": [],
        "gamma_schedule_ablation": [],
        "safety_verification": [],
    }

    # 实验组 A：Q-Learning vs SARSA
    for mode in ("q_learning", "sarsa"):
        cfg_loop = RLTrainConfig(mode=mode, episodes=200, alpha=0.25, gamma=0.96)
        res_a1 = run_multi_seed_group(loop_map, f"{mode.upper()} @ 5x7有环图", cfg_loop)
        groups["algo_comparison"].append(res_a1)
        if not res_a1.get("implemented", False):
            out = {
                "implemented": False,
                "message": res_a1.get("message", "Python RL 待补充 ##YOUR CODE HERE##"),
                "groups": groups,
            }
            (datas_dir / "rl_experiments.json").write_text(
                json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8"
            )
            return out

        cfg_bench = RLTrainConfig(mode=mode, episodes=450, alpha=0.25, gamma=0.96)
        groups["algo_comparison"].append(
            run_multi_seed_group(target_bench_map, f"{mode.upper()} @ {target_bench_map.stem}", cfg_bench)
        )

    # 实验组 B：学习率 α 消融 (0.05, 0.25, 0.50)
    for alpha in (0.05, 0.25, 0.50):
        cfg_b = RLTrainConfig(mode="q_learning", episodes=400, alpha=alpha, gamma=0.96)
        groups["alpha_ablation"].append(
            run_multi_seed_group(target_bench_map, f"α = {alpha:.2f}", cfg_b)
        )

    # 实验组 C：折扣因子 γ 与探索退火方式消融
    for gamma, sched in ((0.85, "exponential"), (0.96, "exponential"), (0.99, "exponential"), (0.96, "linear")):
        cfg_c = RLTrainConfig(
            mode="q_learning", episodes=400, alpha=0.25, gamma=gamma, epsilon_schedule=sched
        )
        groups["gamma_schedule_ablation"].append(
            run_multi_seed_group(target_bench_map, f"γ={gamma:.2f} ({sched})", cfg_c)
        )

    # 实验组 D：不可达图安全终止验证
    if unreach_map.exists():
        cfg_d = RLTrainConfig(mode="q_learning", episodes=120, max_steps=60, alpha=0.25, gamma=0.95)
        groups["safety_verification"].append(
            run_multi_seed_group(unreach_map, "不可达图截断检验 (5x5)", cfg_d, seeds=(1, 2))
        )

    summary_payload = {
        "implemented": True,
        "benchmark_map_used": target_bench_map.name,
        "groups": groups,
    }
    (datas_dir / "rl_experiments.json").write_text(
        json.dumps(summary_payload, ensure_ascii=False, indent=2), encoding="utf-8"
    )

    # 同时导出 CSV 汇总表，方便在报告或 Excel 中查阅
    csv_path = datas_dir / "rl_summary.csv"
    with csv_path.open("w", newline="", encoding="utf-8-sig") as f:
        writer = csv.writer(f)
        writer.writerow([
            "实验分组", "实验标签", "地图", "算法模式", "alpha", "gamma",
            "退火策略", "成功率", "路径长度均值", "路径长度标准差",
            "平均收敛回合", "末50回合成功率", "平均训练耗时(ms)"
        ])
        for gname, items in groups.items():
            for it in items:
                if not it.get("implemented"):
                    continue
                writer.writerow([
                    gname, it["label"], it["map_file"], it["mode"],
                    it["alpha"], it["gamma"], it["epsilon_schedule"],
                    it["solve_rate"], it["path_length_mean"], it["path_length_std"],
                    it["convergence_ep_mean"], it["final_50ep_success_mean"],
                    it["train_ms_mean"],
                ])

    return summary_payload

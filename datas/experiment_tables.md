# 自动生成的实验对比数据汇总表

> 本文件由 `code/experiments/run_experiments.py` 根据真实运行结果自动生成，可直接核对并引用至 `report/实验报告.md` 第 5 章。

## 1. 迷宫生成与求解综合对比表（12 张标准生成地图）

| 生成策略 | 逻辑尺寸 | 种子 | 连通无环 | 逻辑死胡同数 | 最短距离(BFS) | BFS(长度/扩展) | DFS(长度/扩展) | RL Q-Learning(长度/收敛回合) |
|---|---:|---:|:---:|---:|---:|---|---|---|
| 随机回溯 (Backtracker) | 10×10 | 1 | ✓ | 17 | 56 | 56 / 67 | 56 / 61 | 56 / 140ep |
| 随机回溯 (Backtracker) | 10×10 | 2 | ✓ | 11 | 112 | 112 / 149 | 112 / 163 | 112 / 220ep |
| 随机回溯 (Backtracker) | 10×10 | 3 | ✓ | 11 | 60 | 60 / 77 | 60 / 121 | 60 / 160ep |
| 随机回溯 (Backtracker) | 20×20 | 1 | ✓ | 42 | 188 | 188 / 243 | 188 / 217 | 188 / 220ep |
| 随机回溯 (Backtracker) | 20×20 | 2 | ✓ | 44 | 332 | 332 / 541 | 332 / 705 | 332 / 380ep |
| 随机回溯 (Backtracker) | 20×20 | 3 | ✓ | 40 | 264 | 264 / 393 | 264 / 681 | 264 / 280ep |
| 随机化 Prim (前沿边) | 10×10 | 1 | ✓ | 31 | 36 | 36 / 194 | 36 / 103 | 36 / 140ep |
| 随机化 Prim (前沿边) | 10×10 | 2 | ✓ | 26 | 40 | 40 / 199 | 40 / 143 | 40 / 140ep |
| 随机化 Prim (前沿边) | 10×10 | 3 | ✓ | 35 | 40 | 40 / 197 | 40 / 123 | 40 / 120ep |
| 随机化 Prim (前沿边) | 20×20 | 1 | ✓ | 128 | 84 | 84 / 792 | 84 / 379 | 84 / 260ep |
| 随机化 Prim (前沿边) | 20×20 | 2 | ✓ | 123 | 80 | 80 / 795 | 80 / 467 | 80 / 260ep |
| 随机化 Prim (前沿边) | 20×20 | 3 | ✓ | 121 | 84 | 84 / 799 | 84 / 417 | 84 / 300ep |

## 2. 有环与不可达地图验证表

| 测试地图 | 文件路径 | BFS | DFS | RL (Q-Learning) |
|---|---|---|---|---|
| 题面有环示例图 (5x7) | `dataset/examples/official_loop_5x7.txt` | 2 / 5 | 10 / 11 | 2 / 40ep |
| 题面不可达示例图 (5x5) | `dataset/examples/official_unreachable_5x5.txt` | 未达(扩展1) | 未达(扩展1) | 未达(扩展1) |

## 3. 强化学习多组对照与超参数消融实验（3 种子均值 ± 标准差）

| 实验分组 | 实验配置 | 地图 | 成功率 | 路径长度(均值±SD) | 收敛回合(均值±SD) | 末50回合成功率 | 平均训练耗时(ms) |
|---|---|---|---:|---|---|---|---|
| algo_comparison | Q_LEARNING @ 5x7有环图 | `official_loop_5x7.txt` | 100% | 2 ± 0.0 | 40 ± 0.0 | 100.0% | 1.61 |
| algo_comparison | Q_LEARNING @ backtracker_10x10_seed1 | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 106.7 ± 9.4 | 100.0% | 74.27 |
| algo_comparison | SARSA @ 5x7有环图 | `official_loop_5x7.txt` | 100% | 2 ± 0.0 | 40 ± 0.0 | 100.0% | 1.72 |
| algo_comparison | SARSA @ backtracker_10x10_seed1 | `backtracker_10x10_seed1.txt` | 33% | 56 ± 0.0 | 160 ± 0.0 | 35.3% | 253.22 |
| alpha_ablation | α = 0.05 | `backtracker_10x10_seed1.txt` | 0% | 不可达/截断 | - | 100.0% | 91.88 |
| alpha_ablation | α = 0.25 | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 106.7 ± 9.4 | 100.0% | 65.79 |
| alpha_ablation | α = 0.50 | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 73.3 ± 9.4 | 100.0% | 64.22 |
| gamma_schedule_ablation | γ=0.85 (exponential) | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 66.7 ± 9.4 | 100.0% | 63.29 |
| gamma_schedule_ablation | γ=0.96 (exponential) | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 106.7 ± 9.4 | 100.0% | 65.22 |
| gamma_schedule_ablation | γ=0.99 (exponential) | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 133.3 ± 9.4 | 100.0% | 65.62 |
| gamma_schedule_ablation | γ=0.96 (linear) | `backtracker_10x10_seed1.txt` | 100% | 56 ± 0.0 | 113.3 ± 9.4 | 100.0% | 89.7 |
| safety_verification | 不可达图截断检验 (5x5) | `official_unreachable_5x5.txt` | 0% | 不可达/截断 | - | 0.0% | 8.16 |

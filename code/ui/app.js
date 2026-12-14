/* ==========================================================================
   MazeLab Studio · 前端交互总控引擎 (零外部依赖，纯原生 Canvas + ES2022)
   ========================================================================== */
(() => {
  "use strict";

  const state = {
    view: "hub",
    theme: "dark",
    activeLabel: "题面有环示例图 (5x7)",
    maze: null,
    algorithms: null,
    maps: [],

    selectedAlgo: "bfs", // "bfs" | "dfs" | "astar" | "greedy" | "rl"
    trace: null,
    rlTraining: null,
    rlOverlay: null,

    currentStep: 0,
    isPlaying: false,
    stepsPerSec: 25,
    playTimer: null,

    // 记录【当前同一张迷宫】上各算法的运行快照，切换/重新生成迷宫时清空
    sameMazeRecords: {},

    // 画布几何缓存（用于鼠标悬停拾取格子坐标）
    canvasGeom: { offsetX: 0, offsetY: 0, cellSize: 24, rows: 0, cols: 0 },

    // 实验与报告缓存
    reportData: null,
  };

  const ALGO_LABELS = {
    bfs: "BFS 广度优先 (C)",
    dfs: "DFS 深度优先 (C)",
    astar: "A* 启发式 (C)",
    greedy: "Greedy 贪心 (C)",
    rl: "强化学习 RL (Python)",
  };

  /* ------------------------------------------------------------------------
   * 1. 基础工具：API 请求与 Toast 通知
   * ------------------------------------------------------------------------ */
  async function apiGet(url) {
    const res = await fetch(url, { cache: "no-store" });
    return await res.json();
  }

  async function apiPost(url, payload) {
    const res = await fetch(url, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload || {}),
    });
    return await res.json();
  }

  function showToast(msg, type = "info") {
    const wrap = document.getElementById("toastContainer");
    if (!wrap) return;
    const el = document.createElement("div");
    el.className = `toast ${type === "error" ? "toast-err" : type === "ok" ? "toast-ok" : ""}`;
    el.textContent = msg;
    wrap.appendChild(el);
    setTimeout(() => {
      el.style.opacity = "0";
      setTimeout(() => el.remove(), 220);
    }, 3400);
  }

  /* ------------------------------------------------------------------------
   * 2. 视图路由切换与总控大厅联动
   * ------------------------------------------------------------------------ */
  function switchView(viewName) {
    state.view = viewName;
    document.querySelectorAll(".view-section").forEach((sec) => {
      sec.classList.toggle("active", sec.id === `view-${viewName}`);
    });
    document.querySelectorAll(".nav-pill").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.view === viewName);
    });

    if (viewName === "arena") {
      requestAnimationFrame(() => {
        renderMazeCanvas();
        if (state.selectedAlgo === "rl") renderRLMiniChart();
      });
    } else if (viewName === "experiments") {
      loadReportAndExperiments(false);
    } else if (viewName === "report") {
      loadReportAndExperiments(true);
    }
  }

  function jumpToAlgoArena(algoSlug) {
    selectArenaAlgorithm(algoSlug);
    switchView("arena");
  }

  /* ------------------------------------------------------------------------
   * 3. 引擎状态同步、迷宫元数据与算法就绪徽章更新
   * ------------------------------------------------------------------------ */
  async function syncEngineStatus() {
    try {
      const data = await apiGet("/api/status");
      if (!data.ok) return;

      state.algorithms = data.algorithms;
      state.maps = data.maps || [];
      if (!state.maze && data.maze) {
        applyNewMaze(data.maze, data.active_label || "默认示例迷宫", false);
      } else if (data.maze) {
        updateHubSummary();
      }
      populateMapSelect();
      updateReadinessBadges();
    } catch (err) {
      document.getElementById("readinessText").textContent = "本地引擎未连接";
    }
  }

  function setBadge(elId, implemented, isOptional = false) {
    const el = document.getElementById(elId);
    if (!el) return;
    if (implemented) {
      el.textContent = "✓ 已实现";
      el.className = "status-badge badge-ready";
    } else {
      el.textContent = isOptional ? "选做待补充" : "待补充代码";
      el.className = "status-badge badge-todo";
    }
  }

  function updateReadinessBadges() {
    if (!state.algorithms) return;
    const gens = state.algorithms.generators || {};
    const sols = state.algorithms.solvers || {};

    setBadge("badge-sol-bfs", sols.bfs?.implemented);
    setBadge("badge-sol-dfs", sols.dfs?.implemented);
    setBadge("badge-sol-astar", sols.astar?.implemented, true);
    setBadge("badge-sol-greedy", sols.greedy?.implemented, true);
    setBadge("badge-sol-rl", sols.rl?.implemented);

    const genReqDone = (gens.backtracker?.implemented ? 1 : 0) + (gens.prim?.implemented ? 1 : 0);
    const genSummaryEl = document.getElementById("badge-gen-summary");
    if (genSummaryEl) {
      genSummaryEl.textContent = `基础生成 ${genReqDone}/2 就绪`;
      genSummaryEl.className = `status-badge ${genReqDone === 2 ? "badge-ready" : "badge-todo"}`;
    }

    const cList = [
      gens.backtracker, gens.prim, gens.custom_ext,
      sols.bfs, sols.dfs, sols.astar, sols.greedy,
    ];
    const cDone = cList.filter((x) => x && x.implemented).length;
    const rlDone = sols.rl?.implemented ? 1 : 0;
    const totalDone = cDone + rlDone;

    document.getElementById("readinessText").textContent = `模块就绪 ${totalDone} / 8`;
    document.getElementById("hubCReadyCount").textContent = `${cDone} / 7 已实现`;
    document.getElementById("hubRLReadyState").textContent = rlDone ? "✓ 已就绪 (Python)" : "待补充 ##YOUR CODE HERE##";
  }

  function populateMapSelect() {
    const sel = document.getElementById("mapFileSelect");
    if (!sel) return;
    const prev = sel.value;
    sel.innerHTML = "";

    const groups = {
      examples: "📘 官方与内置示例图 (examples)",
      manual: "✍️ 本人独立测试与保存地图 (manual)",
      generated: "⚙️ 生成器批量实验地图 (generated)",
    };

    Object.keys(groups).forEach((cat) => {
      const items = state.maps.filter((m) => m.category === cat);
      if (items.length === 0) return;
      const og = document.createElement("optgroup");
      og.label = groups[cat];
      items.forEach((m) => {
        const opt = document.createElement("option");
        opt.value = m.path;
        opt.textContent = m.name;
        og.appendChild(opt);
      });
      sel.appendChild(og);
    });

    if (prev && Array.from(sel.options).some((o) => o.value === prev)) {
      sel.value = prev;
    }
  }

  function applyNewMaze(mazeObj, label, notify = true) {
    state.maze = mazeObj;
    state.activeLabel = label || "未命名迷宫";
    state.sameMazeRecords = {};
    renderSameMazeTable();

    // 任务书 2.1.4：加载或生成新图时，必须清除旧搜索状态！
    resetSearchState(false);
    updateTopologyPanel();
    updateHubSummary();
    renderMazeCanvas();

    if (notify) {
      showToast(`已载入地图：${state.activeLabel} (${mazeObj.height}×${mazeObj.width})`, "ok");
    }
  }

  function updateHubSummary() {
    if (!state.maze) return;
    document.getElementById("hubActiveMapName").textContent = state.activeLabel;
    document.getElementById("arenaMapTitle").textContent = state.activeLabel;
    const m = state.maze;
    const rcText = m.room_rows > 0 ? ` (房间 ${m.room_rows}×${m.room_cols})` : " (自由导入网格)";
    document.getElementById("hubActiveMapSize").textContent = `${m.height}×${m.width}${rcText}`;
  }

  function updateTopologyPanel() {
    if (!state.maze) return;
    const m = state.maze;
    const t = m.topology || {};
    document.getElementById("topoHW").textContent = `${m.height} × ${m.width} (可行走 ${t.walkable_cells ?? "-"} 格)`;
    if (t.is_standard_room_grid) {
      document.getElementById("topoRC").textContent = `${t.room_rows} × ${t.room_cols}`;
      document.getElementById("topoVE").textContent = `V = ${t.total_rooms}, E = ${t.open_passages}`;
      const connStr = t.all_rooms_connected ? "全连通" : `非连通(${t.connected_rooms}/${t.total_rooms})`;
      const treeStr = t.is_acyclic_tree ? "✓ 无环生成树" : (t.open_passages >= t.total_rooms ? "含环路" : "非树");
      document.getElementById("topoTree").textContent = `${connStr} · ${treeStr}`;
      document.getElementById("topoDeadEnds").textContent = `${t.dead_end_rooms} 个逻辑房间`;
    } else {
      document.getElementById("topoRC").textContent = "非标准房间布局（自由导入图）";
      document.getElementById("topoVE").textContent = "-";
      document.getElementById("topoTree").textContent = "支持任意有环 / 不连通测试";
      document.getElementById("topoDeadEnds").textContent = "仅对标准房间网格统计";
    }
  }

  /* ------------------------------------------------------------------------
   * 4. 搜索播放生命周期控制（严格遵循任务书 2.1.4 & 2.3 节！）
   *    - 切换算法、加载新图、“重置”均彻底清除路径、访问记录与统计；
   *    - “单步”每次精确推进 1 个尚未处理的扩展格子。
   * ------------------------------------------------------------------------ */
  function stopPlayTimer() {
    if (state.playTimer) {
      clearInterval(state.playTimer);
      state.playTimer = null;
    }
    state.isPlaying = false;
    updateTransportButtons();
  }

  function resetSearchState(keepRLOverlay = false) {
    stopPlayTimer();
    state.trace = null;
    state.currentStep = 0;
    if (!keepRLOverlay) {
      state.rlOverlay = null;
      state.rlTraining = null;
    }

    const scrubber = document.getElementById("stepScrubber");
    scrubber.max = 0;
    scrubber.value = 0;
    document.getElementById("stepProgressText").textContent = "搜索进度：0 / 0 步";

    const banner = document.getElementById("searchStatusBanner");
    banner.className = "search-status-banner";
    banner.textContent = `当前选中 [${ALGO_LABELS[state.selectedAlgo]}] · 点击“开始”或“单步”执行寻路`;

    document.getElementById("kpiFound").textContent = "未开始";
    document.getElementById("kpiPathLen").textContent = "-";
    document.getElementById("kpiExpanded").textContent = "0";
    document.getElementById("kpiElapsed").textContent = "-";
    document.getElementById("currentStepDetail").textContent =
      "就绪 · 单步模式每次最多处理 1 个未处理格子";

    renderMazeCanvas();
  }

  function selectArenaAlgorithm(algoSlug) {
    state.selectedAlgo = algoSlug;
    document.querySelectorAll("#arenaAlgoTabs .algo-tab").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.algo === algoSlug);
    });
    document.getElementById("statCurrentAlgoBadge").textContent = ALGO_LABELS[algoSlug] || algoSlug;

    const rlPanel = document.getElementById("rlControlPanel");
    if (rlPanel) {
      rlPanel.style.display = algoSlug === "rl" ? "flex" : "none";
      if (algoSlug === "rl") {
        requestAnimationFrame(() => renderRLMiniChart());
      }
    }

    // 任务书 2.1.4：切换算法时清除旧搜索状态！
    resetSearchState(false);
  }

  async function ensureTraceLoaded() {
    if (state.trace) return true;

    const banner = document.getElementById("searchStatusBanner");
    banner.className = "search-status-banner";
    banner.textContent = "正在调用底层引擎执行计算...";

    try {
      if (state.selectedAlgo === "rl") {
        const payload = {
          mode: document.getElementById("rlModeSelect").value,
          episodes: parseInt(document.getElementById("rlEpisodesInput").value, 10) || 500,
          alpha: parseFloat(document.getElementById("rlAlphaInput").value) || 0.25,
          gamma: parseFloat(document.getElementById("rlGammaInput").value) || 0.96,
          seed: parseInt(document.getElementById("rlSeedInput").value, 10) || 42,
          epsilon_start: 1.0,
          epsilon_end: 0.05,
        };
        const res = await apiPost("/api/solve/rl", payload);
        if (!res.ok) {
          banner.className = "search-status-banner status-err";
          banner.textContent = res.error || "Python RL 调用失败";
          showToast(banner.textContent, "error");
          return false;
        }
        state.trace = res.trace;
        state.rlTraining = res.training || null;
        state.rlOverlay = res.rl_overlay || null;
        renderRLMiniChart();
      } else {
        const res = await apiPost("/api/solve/c", { algo: state.selectedAlgo });
        if (!res.ok) {
          banner.className = "search-status-banner status-err";
          banner.textContent = res.error || "C 求解器调用失败";
          return false;
        }
        state.trace = res.trace;
      }
    } catch (err) {
      banner.className = "search-status-banner status-err";
      banner.textContent = `通信异常：${err.message}`;
      return false;
    }

    if (!state.trace) return false;

    if (state.trace.status === "NOT_IMPLEMENTED") {
      banner.className = "search-status-banner status-warn";
      banner.textContent = state.trace.message;
      document.getElementById("kpiFound").textContent = "待实现";
      document.getElementById("kpiPathLen").textContent = "-";
      document.getElementById("kpiExpanded").textContent = "0";
      document.getElementById("kpiElapsed").textContent = "-";
      showToast(state.trace.message, "error");
      state.trace = null; // 保持未运行态以便后续重试
      return false;
    }

    const totalSteps = state.trace.steps ? state.trace.steps.length : 0;
    const scrubber = document.getElementById("stepScrubber");
    scrubber.max = totalSteps;
    scrubber.value = 0;
    state.currentStep = 0;

    // 记录进同图对比表
    state.sameMazeRecords[state.selectedAlgo] = {
      algo: state.selectedAlgo,
      label: ALGO_LABELS[state.selectedAlgo],
      status: state.trace.status,
      found: state.trace.found,
      path_length: state.trace.path_length,
      expanded_count: state.trace.expanded_count,
      elapsed_us: state.trace.elapsed_us,
    };
    renderSameMazeTable();
    return true;
  }

  function applyStepView(stepIdx) {
    if (!state.trace) return;
    const total = state.trace.steps ? state.trace.steps.length : 0;
    const clamped = Math.max(0, Math.min(total, stepIdx));
    state.currentStep = clamped;

    document.getElementById("stepScrubber").value = clamped;
    document.getElementById("stepProgressText").textContent = `搜索进度：${clamped} / ${total} 步`;
    document.getElementById("kpiExpanded").textContent = `${clamped}`;

    const elapsedStr =
      state.trace.elapsed_us >= 1000
        ? `${(state.trace.elapsed_us / 1000).toFixed(2)} ms`
        : `${state.trace.elapsed_us.toFixed(1)} μs`;
    document.getElementById("kpiElapsed").textContent = elapsedStr;

    const banner = document.getElementById("searchStatusBanner");
    const detail = document.getElementById("currentStepDetail");

    if (clamped > 0 && clamped <= total) {
      const curCell = state.trace.steps[clamped - 1].cell;
      const discCnt = state.trace.steps[clamped - 1].disc?.length || 0;
      detail.textContent = `第 ${clamped} 步：正在处理格子 (${curCell[0]}, ${curCell[1]})，新发现邻居 ${discCnt} 个`;
    } else {
      detail.textContent = "已加载轨迹 · 第 0 步（尚未扩展任何格子）";
    }

    if (clamped < total) {
      banner.className = "search-status-banner";
      banner.textContent = `正在演示搜索过程（已处理 ${clamped} / ${total} 个格子）...`;
      document.getElementById("kpiFound").textContent = "搜索中...";
      document.getElementById("kpiPathLen").textContent = "-";
    } else {
      // 抵达最终步，揭晓最终结果与路径！
      document.getElementById("kpiExpanded").textContent = `${state.trace.expanded_count}`;
      if (state.trace.status === "FOUND") {
        banner.className = "search-status-banner status-ok";
        banner.textContent = state.trace.message || "寻路成功！";
        document.getElementById("kpiFound").textContent = "✓ 已找到";
        document.getElementById("kpiPathLen").textContent = `${state.trace.path_length}`;
      } else if (state.trace.status === "NO_PATH") {
        banner.className = "search-status-banner status-err";
        banner.textContent = state.trace.message || "起点到终点不可达（无路）";
        document.getElementById("kpiFound").textContent = "✗ 无路可达";
        document.getElementById("kpiPathLen").textContent = "无路";
      } else {
        banner.className = "search-status-banner status-warn";
        banner.textContent = state.trace.message || "达到步数上限仍未抵达终点";
        document.getElementById("kpiFound").textContent = "⚠ 达上限";
        document.getElementById("kpiPathLen").textContent = "-";
      }
    }

    renderMazeCanvas();
  }

  function updateTransportButtons() {
    document.getElementById("btnPlaySearch").disabled = state.isPlaying;
    document.getElementById("btnPauseSearch").disabled = !state.isPlaying;
  }

  async function startPlaySearch() {
    if (state.isPlaying) return;
    const ok = await ensureTraceLoaded();
    if (!ok || !state.trace) return;

    const total = state.trace.steps.length;
    if (state.currentStep >= total) {
      state.currentStep = 0; // 若已播完再次点开始，从第 0 步重新回放动画
    }

    state.isPlaying = true;
    updateTransportButtons();

    const intervalMs = Math.max(12, Math.round(1000 / state.stepsPerSec));
    state.playTimer = setInterval(() => {
      if (!state.trace) {
        stopPlayTimer();
        return;
      }
      const next = state.currentStep + 1;
      applyStepView(next);
      if (next >= state.trace.steps.length) {
        stopPlayTimer();
      }
    }, intervalMs);
  }

  async function stepOnceSearch() {
    stopPlayTimer();
    const ok = await ensureTraceLoaded();
    if (!ok || !state.trace) return;

    const total = state.trace.steps.length;
    if (state.currentStep < total) {
      applyStepView(state.currentStep + 1);
    } else {
      applyStepView(total);
      showToast("已到达最后一步（如需重新单步请点击“重置”）");
    }
  }

  async function instantFinishSearch() {
    stopPlayTimer();
    const ok = await ensureTraceLoaded();
    if (!ok || !state.trace) return;
    applyStepView(state.trace.steps.length);
  }

  function renderSameMazeTable() {
    const tbody = document.getElementById("sameMazeCompareBody");
    if (!tbody) return;
    const keys = Object.keys(state.sameMazeRecords);
    if (keys.length === 0) {
      tbody.innerHTML =
        '<tr><td colspan="4" class="empty-cell">在同一张迷宫上运行不同算法后自动记录对比</td></tr>';
      return;
    }
    tbody.innerHTML = keys
      .map((k) => {
        const r = state.sameMazeRecords[k];
        const resTag = r.found ? "✓ 可达" : r.status === "NO_PATH" ? "✗ 无路" : "⚠ 截断";
        const lenStr = r.found ? `${r.path_length}` : "-";
        return `<tr>
          <td><strong>${r.label}</strong></td>
          <td>${resTag}</td>
          <td>${lenStr}</td>
          <td>${r.expanded_count}</td>
        </tr>`;
      })
      .join("");
  }

  /* ------------------------------------------------------------------------
   * 5. 高清 HTML5 Canvas 迷宫渲染引擎（支持 3x3 ~ 101x101 + Q 表热力 + 策略箭头）
   * ------------------------------------------------------------------------ */
  function heatColor(normVal, alpha = 0.52) {
    // 从深蓝青 -> 翠绿 -> 琥珀金的平滑渐变
    const t = Math.max(0, Math.min(1, normVal));
    let r, g, b;
    if (t < 0.5) {
      const k = t * 2;
      r = Math.round(14 + (16 - 14) * k);
      g = Math.round(116 + (185 - 116) * k);
      b = Math.round(184 + (129 - 184) * k);
    } else {
      const k = (t - 0.5) * 2;
      r = Math.round(16 + (245 - 16) * k);
      g = Math.round(185 + (158 - 185) * k);
      b = Math.round(129 + (11 - 129) * k);
    }
    return `rgba(${r}, ${g}, ${b}, ${alpha})`;
  }

  function renderMazeCanvas() {
    const canvas = document.getElementById("mazeCanvas");
    const wrap = document.getElementById("canvasWrap");
    if (!canvas || !wrap || !state.maze) return;

    const m = state.maze;
    const H = m.height;
    const W = m.width;
    const rect = wrap.getBoundingClientRect();
    const availW = Math.max(320, rect.width - 24);
    const availH = Math.max(300, rect.height - 24);

    const cellSize = Math.max(4, Math.floor(Math.min(availW / W, availH / H)));
    const drawW = cellSize * W;
    const drawH = cellSize * H;

    const dpr = window.devicePixelRatio || 1;
    canvas.width = Math.round(drawW * dpr);
    canvas.height = Math.round(drawH * dpr);
    canvas.style.width = `${drawW}px`;
    canvas.style.height = `${drawH}px`;

    state.canvasGeom = { offsetX: 0, offsetY: 0, cellSize, rows: H, cols: W };

    const ctx = canvas.getContext("2d");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    const isLight = state.theme === "light";
    const wallFill = isLight ? "#334155" : "#1e293b";
    const wallInner = isLight ? "#475569" : "#273549";
    const roadFill = isLight ? "#ffffff" : "#0b1120";
    const gridStroke = isLight ? "rgba(15,23,42,0.07)" : "rgba(148,163,184,0.08)";

    ctx.fillStyle = roadFill;
    ctx.fillRect(0, 0, drawW, drawH);

    // 1. 绘制基础墙体与道路网格
    for (let r = 0; r < H; r++) {
      const rowStr = m.grid[r] || "";
      for (let c = 0; c < W; c++) {
        const ch = rowStr[c];
        const x = c * cellSize;
        const y = r * cellSize;
        if (ch === "#") {
          ctx.fillStyle = wallFill;
          ctx.fillRect(x, y, cellSize, cellSize);
          if (cellSize >= 10) {
            ctx.fillStyle = wallInner;
            ctx.fillRect(x + 1, y + 1, cellSize - 2, Math.max(2, Math.floor(cellSize * 0.16)));
          }
        } else if (cellSize >= 9) {
          ctx.strokeStyle = gridStroke;
          ctx.lineWidth = 1;
          ctx.strokeRect(x + 0.5, y + 0.5, cellSize - 1, cellSize - 1);
        }
      }
    }

    // 2. 若在 RL 模式且拥有 Q 表热力图叠加层
    const showHeat =
      state.selectedAlgo === "rl" &&
      state.rlOverlay &&
      document.getElementById("chkShowHeatmap")?.checked;
    if (showHeat && state.rlOverlay.v_heatmap) {
      for (let r = 0; r < H; r++) {
        for (let c = 0; c < W; c++) {
          const v = state.rlOverlay.v_heatmap[r]?.[c];
          if (v !== undefined && v >= 0 && m.grid[r][c] !== "#") {
            ctx.fillStyle = heatColor(v, 0.48);
            ctx.fillRect(c * cellSize, r * cellSize, cellSize, cellSize);
          }
        }
      }
    }

    // 3. 绘制截至 currentStep 的候选前沿 (frontier) 与已扩展格子 (expanded)
    if (state.trace && state.currentStep > 0) {
      const steps = state.trace.steps || [];
      const limit = Math.min(state.currentStep, steps.length);
      const expOrder = new Map();
      const frontierSet = new Set();

      for (let i = 0; i < limit; i++) {
        const st = steps[i];
        const key = `${st.cell[0]},${st.cell[1]}`;
        expOrder.set(key, i);
        frontierSet.delete(key);
        if (st.disc) {
          for (const d of st.disc) {
            const dk = `${d[0]},${d[1]}`;
            if (!expOrder.has(dk)) frontierSet.add(dk);
          }
        }
      }

      // 绘制候选前沿（青色半透明高亮框）
      frontierSet.forEach((dk) => {
        const [fr, fc] = dk.split(",").map(Number);
        const x = fc * cellSize;
        const y = fr * cellSize;
        ctx.fillStyle = "rgba(56, 189, 248, 0.28)";
        ctx.fillRect(x, y, cellSize, cellSize);
        if (cellSize >= 8) {
          ctx.strokeStyle = "rgba(56, 189, 248, 0.85)";
          ctx.lineWidth = Math.max(1, cellSize * 0.08);
          ctx.strokeRect(x + 1, y + 1, cellSize - 2, cellSize - 2);
        }
      });

      // 绘制已扩展格子（按扩展先后呈靛蓝->紫罗兰波纹渐变）
      const denom = Math.max(1, limit - 1);
      expOrder.forEach((idx, ek) => {
        const [er, ec] = ek.split(",").map(Number);
        const ratio = idx / denom;
        const rCol = Math.round(79 + (168 - 79) * ratio);
        const gCol = Math.round(70 + (85 - 70) * ratio);
        const bCol = Math.round(229 + (247 - 229) * ratio);
        ctx.fillStyle = showHeat
          ? `rgba(${rCol}, ${gCol}, ${bCol}, 0.34)`
          : `rgba(${rCol}, ${gCol}, ${bCol}, 0.58)`;
        const pad = cellSize >= 10 ? 1 : 0;
        ctx.fillRect(ec * cellSize + pad, er * cellSize + pad, cellSize - pad * 2, cellSize - pad * 2);
      });

      // 绘制最终路径（仅当到达最后一步且找到路径时显示！）
      const isFinished = limit === steps.length;
      if (isFinished && state.trace.found && state.trace.path && state.trace.path.length > 0) {
        const path = state.trace.path;
        for (const [pr, pc] of path) {
          ctx.fillStyle = "rgba(16, 185, 129, 0.42)";
          ctx.fillRect(pc * cellSize, pr * cellSize, cellSize, cellSize);
        }

        // 绘制发光连续路径轨迹线
        ctx.save();
        ctx.beginPath();
        for (let i = 0; i < path.length; i++) {
          const cx = (path[i][1] + 0.5) * cellSize;
          const cy = (path[i][0] + 0.5) * cellSize;
          if (i === 0) ctx.moveTo(cx, cy);
          else ctx.lineTo(cx, cy);
        }
        ctx.strokeStyle = "#34d399";
        ctx.lineWidth = Math.max(2.2, cellSize * 0.28);
        ctx.lineCap = "round";
        ctx.lineJoin = "round";
        ctx.shadowColor = "#10b981";
        ctx.shadowBlur = 10;
        ctx.stroke();
        ctx.restore();
      }

      // 高亮当前单步正在处理的焦点格子（琥珀金框）
      if (limit > 0) {
        const activeCell = steps[limit - 1].cell;
        const ax = activeCell[1] * cellSize;
        const ay = activeCell[0] * cellSize;
        ctx.fillStyle = "rgba(251, 191, 36, 0.45)";
        ctx.fillRect(ax, ay, cellSize, cellSize);
        ctx.strokeStyle = "#fbbf24";
        ctx.lineWidth = Math.max(1.8, cellSize * 0.13);
        ctx.strokeRect(ax + 1, ay + 1, cellSize - 2, cellSize - 2);
      }
    }

    // 4. 若在 RL 模式且开启策略方向箭头叠加
    const showArrows =
      state.selectedAlgo === "rl" &&
      state.rlOverlay &&
      document.getElementById("chkShowArrows")?.checked;
    if (showArrows && state.rlOverlay.policy_arrows && cellSize >= 12) {
      ctx.save();
      ctx.fillStyle = isLight ? "rgba(15,23,42,0.78)" : "rgba(248,250,252,0.86)";
      ctx.font = `bold ${Math.max(9, Math.floor(cellSize * 0.46))}px "Segoe UI Symbol", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      for (let r = 0; r < H; r++) {
        for (let c = 0; c < W; c++) {
          if ((r === m.start[0] && c === m.start[1]) || (r === m.target[0] && c === m.target[1])) {
            continue;
          }
          const arr = state.rlOverlay.policy_arrows[r]?.[c];
          if (arr) {
            ctx.fillText(arr, (c + 0.5) * cellSize, (r + 0.52) * cellSize);
          }
        }
      }
      ctx.restore();
    }

    // 5. 始终在最顶层醒目绘制起点 S 与终点 T
    drawEndpointMarker(ctx, m.start[0], m.start[1], cellSize, "#10b981", "S");
    drawEndpointMarker(ctx, m.target[0], m.target[1], cellSize, "#f43f5e", "T");
  }

  function drawEndpointMarker(ctx, r, c, cellSize, color, letter) {
    const x = c * cellSize;
    const y = r * cellSize;
    const pad = cellSize >= 12 ? 2 : 0;
    ctx.save();
    ctx.fillStyle = color;
    ctx.shadowColor = color;
    ctx.shadowBlur = 8;
    ctx.fillRect(x + pad, y + pad, cellSize - pad * 2, cellSize - pad * 2);
    ctx.shadowBlur = 0;
    if (cellSize >= 10) {
      ctx.fillStyle = "#ffffff";
      ctx.font = `800 ${Math.max(9, Math.floor(cellSize * 0.58))}px "Inter", "Segoe UI", sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.fillText(letter, x + cellSize * 0.5, y + cellSize * 0.53);
    }
    ctx.restore();
  }

  /* ------------------------------------------------------------------------
   * 6. 轻量级原生 Canvas 科学图表绘制器（RL 收敛曲线 & 实验对比柱状图）
   * ------------------------------------------------------------------------ */
  function renderRLMiniChart() {
    const canvas = document.getElementById("rlTrainingCanvas");
    if (!canvas) return;
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth || 310;
    const h = canvas.clientHeight || 130;
    canvas.width = Math.round(w * dpr);
    canvas.height = Math.round(h * dpr);
    const ctx = canvas.getContext("2d");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    const badge = document.getElementById("rlConvBadge");
    if (!state.rlTraining || !state.rlTraining.rewards_ma?.length) {
      if (badge) badge.textContent = "等待训练";
      ctx.fillStyle = "#64748b";
      ctx.font = "12px sans-serif";
      ctx.textAlign = "center";
      ctx.fillText("点击“启动 RL 训练”后显示奖励与步数收敛曲线", w / 2, h / 2);
      return;
    }

    const tr = state.rlTraining;
    if (badge) {
      badge.textContent = tr.convergence_episode
        ? `约第 ${tr.convergence_episode} 回合收敛 (${tr.train_elapsed_ms} ms)`
        : `训练完成 (${tr.train_elapsed_ms} ms)`;
    }

    drawMultiLineChart(ctx, w, h, [
      { label: "平滑回合奖励", color: "#c084fc", values: tr.rewards_ma },
    ]);
  }

  function drawMultiLineChart(ctx, w, h, seriesList, yLabel = "") {
    ctx.clearRect(0, 0, w, h);
    const validSeries = seriesList.filter((s) => s.values && s.values.length > 1);
    if (validSeries.length === 0) {
      ctx.fillStyle = "#64748b";
      ctx.font = "12.5px sans-serif";
      ctx.textAlign = "center";
      ctx.fillText("暂无曲线数据（运行实验后自动绘制）", w / 2, h / 2);
      return;
    }

    const padL = 46, padR = 14, padT = 24, padB = 26;
    const plotW = w - padL - padR;
    const plotH = h - padT - padB;

    let minV = Infinity, maxV = -Infinity;
    validSeries.forEach((s) => {
      s.values.forEach((v) => {
        if (v < minV) minV = v;
        if (v > maxV) maxV = v;
      });
    });
    if (Math.abs(maxV - minV) < 1e-6) {
      maxV += 1;
      minV -= 1;
    }

    // 坐标网格线
    ctx.strokeStyle = "rgba(148,163,184,0.16)";
    ctx.lineWidth = 1;
    ctx.fillStyle = "#94a3b8";
    ctx.font = "10.5px Consolas, monospace";
    ctx.textAlign = "right";
    for (let i = 0; i <= 3; i++) {
      const y = padT + (plotH * i) / 3;
      const val = maxV - ((maxV - minV) * i) / 3;
      ctx.beginPath();
      ctx.moveTo(padL, y);
      ctx.lineTo(w - padR, y);
      ctx.stroke();
      ctx.fillText(val.toFixed(1), padL - 5, y + 3);
    }

    // 绘制各条折线
    validSeries.forEach((s) => {
      const n = s.values.length;
      ctx.beginPath();
      for (let i = 0; i < n; i++) {
        const x = padL + (i / (n - 1)) * plotW;
        const y = padT + ((maxV - s.values[i]) / (maxV - minV)) * plotH;
        if (i === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.strokeStyle = s.color;
      ctx.lineWidth = 2;
      ctx.stroke();
    });

    // 顶部图例
    let lx = padL;
    ctx.font = "11px sans-serif";
    ctx.textAlign = "left";
    validSeries.forEach((s) => {
      ctx.fillStyle = s.color;
      ctx.fillRect(lx, 7, 10, 10);
      ctx.fillStyle = "#94a3b8";
      ctx.fillText(s.label, lx + 14, 16);
      lx += ctx.measureText(s.label).width + 28;
    });
    if (yLabel) {
      ctx.fillText(yLabel, padL, h - 6);
    }
  }

  function drawGroupedBarChart(canvasId, categories, seriesList) {
    const canvas = document.getElementById(canvasId);
    if (!canvas) return;
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth || 540;
    const h = canvas.clientHeight || 235;
    canvas.width = Math.round(w * dpr);
    canvas.height = Math.round(h * dpr);
    const ctx = canvas.getContext("2d");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    if (!categories.length || !seriesList.length) {
      ctx.fillStyle = "#64748b";
      ctx.font = "13px sans-serif";
      ctx.textAlign = "center";
      ctx.fillText("补充算法并点击“一键运行全套实验”后自动生成对比图", w / 2, h / 2);
      return;
    }

    const padL = 46, padR = 16, padT = 28, padB = 34;
    const plotW = w - padL - padR;
    const plotH = h - padT - padB;

    let maxV = 1;
    seriesList.forEach((s) => {
      s.values.forEach((v) => {
        if (v > maxV) maxV = v;
      });
    });
    maxV *= 1.12;

    ctx.strokeStyle = "rgba(148,163,184,0.16)";
    ctx.fillStyle = "#94a3b8";
    ctx.font = "10.5px Consolas, monospace";
    ctx.textAlign = "right";
    for (let i = 0; i <= 4; i++) {
      const y = padT + (plotH * i) / 4;
      const val = maxV * (1 - i / 4);
      ctx.beginPath();
      ctx.moveTo(padL, y);
      ctx.lineTo(w - padR, y);
      ctx.stroke();
      ctx.fillText(Math.round(val).toString(), padL - 6, y + 3);
    }

    const groupW = plotW / categories.length;
    const barW = Math.min(28, (groupW * 0.72) / seriesList.length);

    categories.forEach((cat, ci) => {
      const groupStart = padL + ci * groupW + (groupW - barW * seriesList.length) / 2;
      seriesList.forEach((s, si) => {
        const val = Math.max(0, s.values[ci] || 0);
        const bh = (val / maxV) * plotH;
        const bx = groupStart + si * barW;
        const by = padT + plotH - bh;
        ctx.fillStyle = s.color;
        ctx.fillRect(bx, by, Math.max(2, barW - 2), bh);
      });

      ctx.fillStyle = "#94a3b8";
      ctx.font = "11px sans-serif";
      ctx.textAlign = "center";
      ctx.fillText(cat, padL + (ci + 0.5) * groupW, h - 11);
    });

    // 图例
    let lx = padL;
    ctx.font = "11px sans-serif";
    ctx.textAlign = "left";
    seriesList.forEach((s) => {
      ctx.fillStyle = s.color;
      ctx.fillRect(lx, 7, 10, 10);
      ctx.fillStyle = "#94a3b8";
      ctx.fillText(s.label, lx + 14, 16);
      lx += ctx.measureText(s.label).width + 24;
    });
  }

  /* ------------------------------------------------------------------------
   * 7. 实验控制台与总实验报告渲染 (Markdown -> HTML + 实时图表联动)
   * ------------------------------------------------------------------------ */
  async function loadReportAndExperiments(renderMarkdownView = true) {
    try {
      const data = await apiGet("/api/report");
      if (!data.ok) return;
      state.reportData = data;
      renderExperimentDashboard(data.benchmark, data.rl_experiments);
      if (renderMarkdownView) {
        renderReportShowcase(data.report_markdown, data.benchmark, data.rl_experiments);
      }
    } catch (err) {
      showToast(`加载报告数据失败：${err.message}`, "error");
    }
  }

  function fmtSolverCell(s, isRL = false) {
    if (!s || s.status === -1) return '<span style="color:#f59e0b">待实现</span>';
    if (!s.found) return `<span style="color:#f43f5e">无路/截断 (${s.expanded_count})</span>`;
    if (isRL) {
      const cep = s.convergence_episode ? `${s.convergence_episode}ep` : "-";
      return `<strong>${s.path_length}</strong> <small style="color:#94a3b8">(${cep})</small>`;
    }
    return `<strong>${s.path_length}</strong> <small style="color:#94a3b8">/ ${s.expanded_count}格</small>`;
  }

  function renderExperimentDashboard(bench, rlExp) {
    const tbody = document.getElementById("expBenchmarkTableBody");
    if (tbody && bench) {
      const rows = [];
      (bench.generated_maps || []).forEach((m) => {
        const treeBadge = !m.generated
          ? "待生成"
          : m.all_connected && m.is_acyclic
          ? '<span style="color:#10b981">✓ 连通无环</span>'
          : '<span style="color:#f43f5e">✗ 异常</span>';
        const sols = m.solvers || {};
        rows.push(`<tr>
          <td><strong>${m.generator_name}</strong></td>
          <td>${m.room_rows}×${m.room_cols}</td>
          <td>${m.seed}</td>
          <td>${treeBadge}</td>
          <td>${m.generated ? m.dead_end_rooms : "-"}</td>
          <td>${fmtSolverCell(sols.bfs)}</td>
          <td>${fmtSolverCell(sols.dfs)}</td>
          <td>${fmtSolverCell(sols.astar)}</td>
          <td>${fmtSolverCell(sols.greedy)}</td>
          <td>${fmtSolverCell(sols.rl, true)}</td>
          <td>${
            m.generated
              ? `<button class="btn btn-sm btn-glass" data-open-map="${m.file}">载入演示</button>`
              : "-"
          }</td>
        </tr>`);
      });

      (bench.special_maps || []).forEach((sp) => {
        const sols = sp.solvers || {};
        rows.push(`<tr>
          <td><strong>${sp.label}</strong></td>
          <td>${sp.height}×${sp.width}(字符)</td>
          <td>-</td>
          <td>特殊核验图</td>
          <td>-</td>
          <td>${fmtSolverCell(sols.bfs)}</td>
          <td>${fmtSolverCell(sols.dfs)}</td>
          <td>${fmtSolverCell(sols.astar)}</td>
          <td>${fmtSolverCell(sols.greedy)}</td>
          <td>${fmtSolverCell(sols.rl, true)}</td>
          <td><button class="btn btn-sm btn-glass" data-open-map="${sp.file}">载入演示</button></td>
        </tr>`);
      });

      if (rows.length > 0) {
        tbody.innerHTML = rows.join("");
        tbody.querySelectorAll("[data-open-map]").forEach((btn) => {
          btn.addEventListener("click", async () => {
            const path = btn.dataset.openMap;
            const res = await apiPost("/api/maze/load", { path });
            if (res.ok) {
              applyNewMaze(res.maze, res.active_label);
              switchView("arena");
            } else {
              showToast(res.error || "地图文件尚未生成", "error");
            }
          });
        });
      }
    }

    // 绘制图表 1：生成策略死胡同数与最短路均值
    const genValid = (bench?.generated_maps || []).filter((m) => m.generated);
    if (genValid.length > 0) {
      const groups = [
        { key: "backtracker_10", label: "回溯 10×10", match: (m) => m.generator === "backtracker" && m.room_rows === 10 },
        { key: "prim_10", label: "Prim 10×10", match: (m) => m.generator === "prim" && m.room_rows === 10 },
        { key: "backtracker_20", label: "回溯 20×20", match: (m) => m.generator === "backtracker" && m.room_rows === 20 },
        { key: "prim_20", label: "Prim 20×20", match: (m) => m.generator === "prim" && m.room_rows === 20 },
      ];
      const avg = (arr) => (arr.length ? arr.reduce((a, b) => a + b, 0) / arr.length : 0);
      drawGroupedBarChart(
        "chartGenerators",
        groups.map((g) => g.label),
        [
          {
            label: "平均逻辑死胡同数",
            color: "#10b981",
            values: groups.map((g) => avg(genValid.filter(g.match).map((m) => m.dead_end_rooms))),
          },
          {
            label: "平均 S->T 最短距离",
            color: "#6366f1",
            values: groups.map((g) =>
              avg(genValid.filter(g.match).map((m) => Math.max(0, m.shortest_distance)))
            ),
          },
        ]
      );

      // 绘制图表 2：各求解器在生成地图上的平均扩展格数与路径长度
      const solverKeys = [
        { k: "bfs", name: "BFS" },
        { k: "dfs", name: "DFS" },
        { k: "astar", name: "A*" },
        { k: "greedy", name: "Greedy" },
        { k: "rl", name: "RL" },
      ];
      drawGroupedBarChart(
        "chartSolvers",
        solverKeys.map((s) => s.name),
        [
          {
            label: "平均路径长度",
            color: "#06b6d4",
            values: solverKeys.map((s) => {
              const hit = genValid.map((m) => m.solvers?.[s.k]).filter((x) => x && x.found);
              return hit.length ? hit.reduce((a, b) => a + b.path_length, 0) / hit.length : 0;
            }),
          },
          {
            label: "平均扩展格子数",
            color: "#f59e0b",
            values: solverKeys.map((s) => {
              const hit = genValid.map((m) => m.solvers?.[s.k]).filter((x) => x && x.found);
              return hit.length ? hit.reduce((a, b) => a + b.expanded_count, 0) / hit.length : 0;
            }),
          },
        ]
      );
    } else {
      drawGroupedBarChart("chartGenerators", [], []);
      drawGroupedBarChart("chartSolvers", [], []);
    }

    // 绘制图表 3 & 4：强化学习超参消融收敛曲线
    const cAlpha = document.getElementById("chartRLAlpha");
    const cGamma = document.getElementById("chartRLGamma");
    if (cAlpha && cGamma) {
      const palette = ["#c084fc", "#38bdf8", "#34d399", "#fbbf24", "#fb7185"];
      const prepCtx = (cv) => {
        const dpr = window.devicePixelRatio || 1;
        const w = cv.clientWidth || 540;
        const h = cv.clientHeight || 235;
        cv.width = Math.round(w * dpr);
        cv.height = Math.round(h * dpr);
        const ctx = cv.getContext("2d");
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        return { ctx, w, h };
      };

      const p1 = prepCtx(cAlpha);
      const alphaItems = (rlExp?.groups?.alpha_ablation || []).filter((x) => x.implemented);
      drawMultiLineChart(
        p1.ctx,
        p1.w,
        p1.h,
        alphaItems.map((it, idx) => ({
          label: it.label,
          color: palette[idx % palette.length],
          values: it.curve_rewards_ma,
        })),
        "横轴：训练回合 Episode（3 种子平均平滑奖励）"
      );

      const p2 = prepCtx(cGamma);
      const gammaItems = (rlExp?.groups?.gamma_schedule_ablation || []).filter((x) => x.implemented);
      drawMultiLineChart(
        p2.ctx,
        p2.w,
        p2.h,
        gammaItems.map((it, idx) => ({
          label: it.label,
          color: palette[idx % palette.length],
          values: it.curve_steps_ma,
        })),
        "横轴：训练回合 Episode（3 种子平均回合步数，越低收敛越快）"
      );
    }
  }

  function escapeHtml(s) {
    return String(s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;");
  }

  function inlineFormat(text) {
    let out = escapeHtml(text);
    out = out.replace(/`([^`]+)`/g, "<code>$1</code>");
    out = out.replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>");
    out = out.replace(/\*([^*]+)\*/g, "<em>$1</em>");
    return out;
  }

  function renderMarkdownToHtml(md) {
    const lines = (md || "").replace(/\r\n/g, "\n").split("\n");
    const html = [];
    const toc = [];
    let inCode = false;
    let codeBuf = [];
    let inTable = false;
    let tableRows = [];
    let inList = false;

    const flushTable = () => {
      if (!inTable) return;
      inTable = false;
      if (tableRows.length === 0) return;
      let t = "<table><thead>";
      tableRows.forEach((row, idx) => {
        if (idx === 1 && /^[\s|:-]+$/.test(row.join("|"))) return;
        const tag = idx === 0 ? "th" : "td";
        if (idx === 1) t += "</thead><tbody>";
        t += "<tr>" + row.map((c) => `<${tag}>${inlineFormat(c.trim())}</${tag}>`).join("") + "</tr>";
      });
      t += tableRows.length > 1 ? "</tbody></table>" : "</thead></table>";
      html.push(t);
      tableRows = [];
    };

    const flushList = () => {
      if (inList) {
        html.push("</ul>");
        inList = false;
      }
    };

    lines.forEach((line, lineIdx) => {
      if (line.trim().startsWith("```")) {
        flushTable();
        flushList();
        if (!inCode) {
          inCode = true;
          codeBuf = [];
        } else {
          inCode = false;
          html.push(`<pre><code>${escapeHtml(codeBuf.join("\n"))}</code></pre>`);
        }
        return;
      }
      if (inCode) {
        codeBuf.push(line);
        return;
      }

      if (line.trim().startsWith("|") && line.trim().endsWith("|")) {
        flushList();
        inTable = true;
        const cells = line.trim().slice(1, -1).split("|");
        tableRows.push(cells);
        return;
      } else {
        flushTable();
      }

      const hMatch = line.match(/^(#{1,3})\s+(.+)$/);
      if (hMatch) {
        flushList();
        const level = hMatch[1].length;
        const title = hMatch[2].trim();
        const anchor = `rep-sec-${lineIdx}`;
        if (level >= 2) toc.push({ level, title, anchor });
        html.push(`<h${level} id="${anchor}">${inlineFormat(title)}</h${level}>`);
        return;
      }

      if (line.trim().startsWith(">")) {
        flushList();
        html.push(`<blockquote>${inlineFormat(line.trim().replace(/^>\s?/, ""))}</blockquote>`);
        return;
      }

      const liMatch = line.match(/^\s*[-*]\s+(.+)$/);
      if (liMatch) {
        if (!inList) {
          inList = true;
          html.push("<ul>");
        }
        html.push(`<li>${inlineFormat(liMatch[1])}</li>`);
        return;
      } else {
        flushList();
      }

      if (line.trim() === "") {
        return;
      }
      html.push(`<p>${inlineFormat(line)}</p>`);
    });

    flushTable();
    flushList();
    return { html: html.join("\n"), toc };
  }

  function renderReportShowcase(markdownText, bench, rlExp) {
    const bodyEl = document.getElementById("reportMarkdownBody");
    const tocEl = document.getElementById("reportTocList");
    const liveBox = document.getElementById("reportLiveSummaryBox");

    const genCount = (bench?.generated_maps || []).filter((m) => m.generated).length;
    const rlReady = rlExp?.implemented ? "已完成多种子消融实验" : "待运行 RL 实验";
    if (liveBox) {
      liveBox.innerHTML = `
        <div class="mini-stat-grid">
          <div class="mini-stat">
            <span class="mini-label">标准生成地图实验进度</span>
            <span class="mini-val">${genCount} / 12 张已采集</span>
          </div>
          <div class="mini-stat">
            <span class="mini-label">强化学习消融实验数据</span>
            <span class="mini-val">${rlReady}</span>
          </div>
        </div>
      `;
    }

    const { html, toc } = renderMarkdownToHtml(markdownText || "# 实验报告尚未创建");
    if (bodyEl) bodyEl.innerHTML = html;
    if (tocEl) {
      tocEl.innerHTML = toc
        .map(
          (item) =>
            `<a class="toc-link ${item.level === 3 ? "toc-h3" : ""}" href="#${item.anchor}">${escapeHtml(
              item.title
            )}</a>`
        )
        .join("");
    }
  }

  /* ------------------------------------------------------------------------
   * 8. 事件绑定与初始化
   * ------------------------------------------------------------------------ */
  function bindEvents() {
    // 顶部主导航与快捷视图跳转
    document.getElementById("brandHomeBtn").addEventListener("click", () => switchView("hub"));
    document.querySelectorAll(".nav-pill").forEach((btn) => {
      btn.addEventListener("click", () => switchView(btn.dataset.view));
    });
    document.querySelectorAll("[data-switch-view]").forEach((btn) => {
      btn.addEventListener("click", () => switchView(btn.dataset.switchView));
    });
    document.querySelectorAll("[data-jump-algo]").forEach((btn) => {
      btn.addEventListener("click", () => jumpToAlgoArena(btn.dataset.jumpAlgo));
    });

    // 主题切换 & 状态刷新
    document.getElementById("btnThemeToggle").addEventListener("click", () => {
      state.theme = state.theme === "dark" ? "light" : "dark";
      document.documentElement.setAttribute("data-theme", state.theme);
      document.getElementById("btnThemeToggle").textContent = state.theme === "dark" ? "☀" : "🌙";
      renderMazeCanvas();
    });
    document.getElementById("btnSyncStatus").addEventListener("click", async () => {
      await syncEngineStatus();
      showToast("已同步 C/Python 引擎最新实现状态", "ok");
    });

    // 舞台算法选项卡切换
    document.querySelectorAll("#arenaAlgoTabs .algo-tab").forEach((tab) => {
      tab.addEventListener("click", () => selectArenaAlgorithm(tab.dataset.algo));
    });

    // 迷宫生成按钮与预设
    document.querySelectorAll("[data-gen-preset]").forEach((chip) => {
      chip.addEventListener("click", () => {
        const [r, c, s] = chip.dataset.genPreset.split(",").map(Number);
        document.getElementById("genRowsInput").value = r;
        document.getElementById("genColsInput").value = c;
        document.getElementById("genSeedInput").value = s;
      });
    });
    document.getElementById("btnRandomSeed").addEventListener("click", () => {
      document.getElementById("genSeedInput").value = Math.floor(Math.random() * 90000) + 1;
    });

    document.getElementById("btnGenerateMaze").addEventListener("click", async () => {
      const algo = document.getElementById("genAlgoSelect").value;
      const rows = parseInt(document.getElementById("genRowsInput").value, 10) || 12;
      const cols = parseInt(document.getElementById("genColsInput").value, 10) || 12;
      const seed = parseInt(document.getElementById("genSeedInput").value, 10) || 1;

      const res = await apiPost("/api/maze/generate", { algo, rows, cols, seed });
      if (!res.ok) {
        showToast(res.error || "迷宫生成失败", "error");
        return;
      }
      applyNewMaze(res.maze, res.active_label);
    });

    // 加载与保存地图
    document.getElementById("btnLoadSelectedMap").addEventListener("click", async () => {
      const path = document.getElementById("mapFileSelect").value;
      if (!path) return;
      const res = await apiPost("/api/maze/load", { path });
      if (!res.ok) {
        showToast(res.error || "加载地图失败", "error");
        return;
      }
      applyNewMaze(res.maze, res.active_label);
    });

    document.getElementById("btnSaveMaze").addEventListener("click", async () => {
      const filename = document.getElementById("saveFilenameInput").value.trim() || "saved_maze.txt";
      const subdir = document.getElementById("saveSubdirSelect").value;
      const res = await apiPost("/api/maze/save", { filename, subdir });
      if (!res.ok) {
        showToast(res.error || "保存失败", "error");
        return;
      }
      showToast(res.message || "迷宫已保存", "ok");
      await syncEngineStatus();
    });

    // 播放控制坞：开始、暂停、单步、直达、重置、进度条与速度滑块
    document.getElementById("btnPlaySearch").addEventListener("click", startPlaySearch);
    document.getElementById("btnPauseSearch").addEventListener("click", stopPlayTimer);
    document.getElementById("btnStepSearch").addEventListener("click", stepOnceSearch);
    document.getElementById("btnInstantFinish").addEventListener("click", instantFinishSearch);
    document.getElementById("btnResetSearch").addEventListener("click", () => {
      resetSearchState(false);
      showToast("已重置当前搜索状态（迷宫墙路保持不变）");
    });

    document.getElementById("stepScrubber").addEventListener("input", (e) => {
      stopPlayTimer();
      applyStepView(parseInt(e.target.value, 10) || 0);
    });

    document.getElementById("speedSlider").addEventListener("input", (e) => {
      state.stepsPerSec = parseInt(e.target.value, 10) || 25;
      document.getElementById("speedValueText").textContent = `${state.stepsPerSec} 步/秒`;
      if (state.isPlaying) {
        stopPlayTimer();
        startPlaySearch();
      }
    });

    // RL 专属控制与叠加开关
    document.getElementById("btnTrainRL").addEventListener("click", async () => {
      resetSearchState(false);
      const ok = await ensureTraceLoaded();
      if (ok && state.trace) {
        applyStepView(state.trace.steps.length);
      }
    });
    document.getElementById("chkShowHeatmap").addEventListener("change", renderMazeCanvas);
    document.getElementById("chkShowArrows").addEventListener("change", renderMazeCanvas);

    // 一键在当前同一张迷宫上运行全部已实现算法进行对比
    document.getElementById("btnRunAllOnCurrent").addEventListener("click", async () => {
      stopPlayTimer();
      const origAlgo = state.selectedAlgo;
      for (const slug of ["bfs", "dfs", "astar", "greedy"]) {
        const res = await apiPost("/api/solve/c", { algo: slug });
        if (res.ok && res.trace && res.trace.status !== "NOT_IMPLEMENTED") {
          state.sameMazeRecords[slug] = {
            algo: slug,
            label: ALGO_LABELS[slug],
            status: res.trace.status,
            found: res.trace.found,
            path_length: res.trace.path_length,
            expanded_count: res.trace.expanded_count,
            elapsed_us: res.trace.elapsed_us,
          };
        }
      }
      renderSameMazeTable();
      state.selectedAlgo = origAlgo;
      showToast("已完成当前迷宫上已实现 C 求解器的同图快速对比！", "ok");
    });

    // 画布鼠标悬停坐标与 Q 值检视器
    const canvas = document.getElementById("mazeCanvas");
    canvas.addEventListener("mousemove", (e) => {
      if (!state.maze) return;
      const rect = canvas.getBoundingClientRect();
      const x = e.clientX - rect.left;
      const y = e.clientY - rect.top;
      const cs = state.canvasGeom.cellSize || 1;
      const c = Math.floor(x / cs);
      const r = Math.floor(y / cs);
      if (r < 0 || r >= state.maze.height || c < 0 || c >= state.maze.width) return;

      const ch = state.maze.grid[r][c];
      const typeMap = { "#": "墙 #", ".": "道路 .", S: "起点 S", T: "终点 T" };
      let info = `坐标 (${r}, ${c}) · ${typeMap[ch] || ch}`;
      if (state.selectedAlgo === "rl" && state.rlOverlay?.q_grid && ch !== "#") {
        const q = state.rlOverlay.q_grid[r]?.[c];
        if (q) {
          info += ` | Q[↑${q[0]}, →${q[1]}, ↓${q[2]}, ←${q[3]}]`;
        }
      }
      document.getElementById("canvasHoverInfo").textContent = info;
    });

    // 手绘/粘贴文本地图弹窗
    const modal = document.getElementById("editorModal");
    const closeModal = () => (modal.style.display = "none");
    document.getElementById("btnOpenEditorModal").addEventListener("click", () => {
      if (state.maze) {
        const txt = `${state.maze.height} ${state.maze.width}\n${state.maze.grid.join("\n")}`;
        document.getElementById("customMapTextarea").value = txt;
      }
      modal.style.display = "grid";
    });
    document.getElementById("btnCloseEditorModal").addEventListener("click", closeModal);
    document.getElementById("btnCancelEditorModal").addEventListener("click", closeModal);

    document.getElementById("btnFillLoopTemplate").addEventListener("click", () => {
      document.getElementById("customMapLabelInput").value = "题面有环示例图 (5x7)";
      document.getElementById("customMapTextarea").value =
        "5 7\n#######\n#S....#\n#.###.#\n#T....#\n#######";
    });
    document.getElementById("btnFillUnreachTemplate").addEventListener("click", () => {
      document.getElementById("customMapLabelInput").value = "题面不可达示例图 (5x5)";
      document.getElementById("customMapTextarea").value =
        "5 5\n#####\n#S#.#\n#####\n#.#T#\n#####";
    });
    document.getElementById("btnApplyCustomMap").addEventListener("click", async () => {
      const content = document.getElementById("customMapTextarea").value;
      const name = document.getElementById("customMapLabelInput").value.trim() || "自定义文本地图";
      const res = await apiPost("/api/maze/load", { content, name });
      if (!res.ok) {
        showToast(`地图格式校验未通过：${res.error}`, "error");
        return;
      }
      closeModal();
      applyNewMaze(res.maze, res.active_label);
    });

    // 实验控制台一键批量运行按钮
    const triggerBatchExp = async (scope, btnId) => {
      const btn = document.getElementById(btnId);
      const strip = document.getElementById("expStatusBanner");
      if (btn) btn.disabled = true;
      if (strip) strip.textContent = `⏳ 正在后台运行批量实验 (${scope})，请稍候...`;
      try {
        const res = await apiPost("/api/experiments/run", { scope });
        if (res.ok) {
          if (strip) {
            strip.textContent = `✓ ${res.c_summary}（Python 实验控制器状态：${
              res.python_ran ? "已完成全套分析与表格导出" : "仅执行 C 基准"
            }）`;
          }
          showToast("批量实验执行完毕，图表与报告数据已刷新！", "ok");
          await syncEngineStatus();
          await loadReportAndExperiments(false);
        }
      } catch (err) {
        showToast(`批量实验运行出错：${err.message}`, "error");
      } finally {
        if (btn) btn.disabled = false;
      }
    };

    document
      .getElementById("btnRunAllExperiments")
      .addEventListener("click", () => triggerBatchExp("all", "btnRunAllExperiments"));
    document
      .getElementById("btnRunCOnlyExp")
      .addEventListener("click", () => triggerBatchExp("c_only", "btnRunCOnlyExp"));
    document
      .getElementById("btnRunRLOnlyExp")
      .addEventListener("click", () => triggerBatchExp("rl_only", "btnRunRLOnlyExp"));

    document.getElementById("btnReloadReport").addEventListener("click", async () => {
      await loadReportAndExperiments(true);
      showToast("已重新加载最新实验报告与统计数据", "ok");
    });

    window.addEventListener("resize", () => {
      if (state.view === "arena") renderMazeCanvas();
    });
  }

  window.addEventListener("DOMContentLoaded", async () => {
    bindEvents();
    await syncEngineStatus();
  });
})();

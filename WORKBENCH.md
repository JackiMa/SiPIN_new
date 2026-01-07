# WORKBENCH：SiPIN 绝对光产额测量（模拟→结果→分析→论文）

这个文件是本工程的**唯一入口**。目标是让你不用在 Geant4 工程树里翻来翻去，也能清楚知道：

- **模拟代码**在哪里、关键开关是什么
- **模拟需要跑的宏（mac）**有哪些、分别用于什么
- **原始结果（CSV/log）**在哪里、每份数据覆盖了什么参数空间
- **结果分析**用哪些脚本、产出哪些报告/图
- **论文**目前写进了哪些“硬结果”、还缺哪些
- **过程文档**（实验验证计划/解析 sanity-check）放在哪里

---

## 一句话地图（按流水线顺序）

- **simulation code**：`src/` + `include/`
- **macros（手工宏）**：`mac/` + 根目录 `*.mac`
- **raw runs（原始扫描结果）**：`build/results/`
- **derived analyses（派生分析/报告/图）**：`results/`
- **paper（论文）**：`SiPIN_绝对光产额测量/latex/`
- **process docs（过程文档）**：`docs/`

---

## Quick start（最短复现路径）

> 前提：你已经能在 `build/` 里得到可执行文件 `SiPINLC`（现有工程里已存在）。

- **运行一个验证宏（示例：场景 C 的解析 sanity-check）**：

```bash
cd build
./SiPINLC -m ../mac/test_C_grease_530nm.mac
```

- **查看 raw 扫描结果**：`build/results/`

---

## 1) Simulation code（模拟代码：你后续真正会用到的“接口级索引”）

你后续不是要阅读全部 Geant4 代码，而是要知道“论文/实验/分析用到哪些开关/统计口径”。建议你把注意力放在以下三类接口：

- **geometry / coupling**
  - `p=t`：`/SiPINLC/geometry/sideContactRatio`、`/SiPINLC/geometry/topContactRatio`
  - `q`：`/SiPINLC/sipin/bottomContactRatio`
  - `bottomGapMaterial`：air/grease
  - `topAirGap`、`sideAirGap`
  - `crystalSigmaAlpha`（UNIFIED 的粗糙度参数）
- **materials / losses**
  - `absorptionScale`（晶体自吸收缩放）
  - `ptfeReflectivity`（若启用）
- **SiPIN model**
  - `sipin/model`：`S3590-09` vs `S3590-08`
  - `pdetMode`（例如 0=hit 即计数 / 2=TMM 等）

> **你当前实验只有 S3590-08（带 epoxy 窗）**：这意味着你后续最关心的损失项之一是 `epoxy_absorbed`（在多个 CSV 字段里已出现）。

---

## 2) Macros（跑模拟需要的 mac）

### 2.1 目录 `mac/`（重点：验证/实验型宏）

- **解析 sanity-check 场景 C（air/grease）**：
  - `mac/test_C_air_530nm.mac`
  - `mac/test_C_grease_530nm.mac`
- **实验型工况宏（S3590-08 / S3590-09 × air/grease）**：
  - `mac/experiment_s3590-08_air.mac`
  - `mac/experiment_s3590-08_grease.mac`
  - `mac/experiment_s3590-09_air.mac`
  - `mac/experiment_s3590-09_grease.mac`
- **吸收因素实验宏**：
  - `mac/experiment_absorption_test.mac`

### 2.2 根目录 `*.mac`（多为可视化/重建几何）

根目录存在 `vis.mac`、`gui.mac`、`apply_geometry_and_redraw.mac` 等（用于交互/可视化/重建）。

---

## 3) Raw runs（原始结果：build/results）

**权威原始结果目录**：`build/results/`

这里的 CSV + log 是“扫描程序直接输出”的 raw 数据，后续所有报告/图表应追溯到这里的文件（或明确说明派生关系）。

### 3.1 MEGA（全交叉：8640 runs）

- **log**：`build/results/scan_mega.log`
- **csv**：
  - `build/results/scan_mega_20251229_104201.csv`
  - `build/results/scan_mega_20251229_104201_sorted.csv`
- **参数空间（见 log header）**：
  - `p=t`、`q`、`sigma_alpha`、`grease_thickness(bottom_gap_um)`、`absorption_scale`
- **字段特征**：包含 `epoxy_absorbed`（对 S3590-08 很关键）

### 3.2 RTA full（Phase 2：1440 runs）

- **log**：`build/results/scan_full.log`（内容是 RTA full 的配置与进度）
- **csv**：
  - `build/results/scan_rta_full_20251229_021938.csv`
  - `build/results/scan_rta_full_20251229_021938_sorted.csv`
- **参数空间（见 log header）**：
  - `p=t`、`q`、`sigma`
- **已知问题（需要显式标注，便于调试）**：
  - 在 `scan_rta_full_20251229_021938_sorted.csv` 中存在 `status=ok` 但 `total_generated=0`、`lce=0` 的行（例如某些 `sigma=0.1` 的记录）。后续分析必须过滤/解释，否则会污染统计结论。

### 3.3 Extended（150 runs，按 phase 分组）

- **log**：`build/results/scan_extended.log`
- **csv**：
  - `build/results/scan_extended_20251229_102857.csv`
  - `build/results/scan_extended_20251229_102857_sorted.csv`
- **特点**：
  - 多了 `experiment` 列（PhaseA~E），非常适合把“敏感性/对照”结果写进论文的小图与小表。

---

## 4) Derived analyses（结果分析：results/）

### 4.1 analysis_mega（基于 MEGA 的综合分析报告）

目录：`results/analysis_mega/`

- **入口文档**：`results/analysis_mega/README.md`
- **综合报告**：`results/analysis_mega/comprehensive_analysis_report.md`
- **分析脚本**：
  - `results/analysis_mega/analyze_scan.py`
  - `results/analysis_mega/analyze_extra.py`
- **图输出**：`results/analysis_mega/figures/`

> 注意：这里也存在 `scan_mega_20251229_104201_sorted.csv` 的副本。后续建议把它明确标注为“从 build/results 复制/派生”，避免以后不知道以哪份为准。

### 4.2 analytic_check2（解析 sanity-check 的数据与记录）

- **过程文档**：`docs/analytic_check2.md`
- **数据目录**：`results/analytic_check2/`
- **汇总 CSV（现状）**：`results/analytic_check_results.csv`
  - 该文件看起来像“不同 header 的数据段拼接”，后续若要用于自动化分析需要先清洗口径。

### 4.3 其它结果目录（按主题）

- `results/scan_pq/`：`scan_pq_results.csv` + `scan_pq_curves.png`
- `results/side_contact_sigma_p_scan/`：更早的 p/σ 扫描与合并结果
- `results/ideal_theory_sigma_p/`：理论曲线与图片

---

## 5) Scripts（扫描/工具脚本：scripts/）

目录：`scripts/`

### 5.1 扫描脚本

- `scripts/scan_rta_quick.py`：RTA 快速扫描（Phase 1，主要用于验证代码正确性）
- `scripts/scan_experiment.py`：实验型扫描（输出 CSV 到当前工程 build/results 或 build/results 的同级 results）
- `scripts/scan_parameters.py` / `scripts/scan_full_parameters.py` / `scripts/scan_sipin_models.py`
  - **已修复硬编码路径**：默认使用本工程 `build/`，且支持环境变量覆盖：
    - `SIPINLC_BUILD_DIR`
    - `SIPINLC_SCAN_RESULTS_FILE`
    - `SIPINLC_SCAN_FULL_RESULTS_FILE`
    - `SIPINLC_SCAN_SIPIN_MODELS_FILE`
- `scripts/verify_absorption.py`
  - **已修复硬编码路径**：默认写入 `results/analysis_mega/`
  - 可用环境变量覆盖：
    - `SIPINLC_BUILD_DIR`
    - `SIPINLC_VERIFY_ABS_OUTPUT_DIR`

### 5.2 工具脚本

- `scripts/g4_track_viewer_gui.py`：stepping table 轨迹可视化
  - 文档：`docs/g4_track_viewer_gui.md`
- `scripts/sipin_tmm.py`：SiPIN AR 薄膜 TMM（输出默认到 `docs/figures/` 与 `spectrum/`；可用环境变量覆盖）
- `scripts/theory_ecol.py`：闭式理论曲线（输出默认到 `results/theory/`；可用环境变量覆盖）

---

## 6) Paper（论文：SiPIN_绝对光产额测量/latex）

入口：`SiPIN_绝对光产额测量/latex/content.tex`

### 6.1 论文里“已经写进的硬结果”

- **analytic_check2 的解析预测数值**已经写进正文（场景 A/C 的 \(\varepsilon_{\text{col}}\) 数值）。

### 6.2 论文里仍是占位（XX/TODO）

以下内容目前仍是 `XX/TODO`，后续需要用本工程结果填充并建立可追溯链接：

- AR 薄膜拟合的 \(d^*\)、\(\eta_0\)
- grease 入射角度平均 \(\langle EQ_{\text{eff}}\rangle\)
- 综合 \(\alpha_{\text{SiPIN}}\) 的数值与热图
- 实验部分：能谱图、\(Y_{eh}\)、最终 \(LY_{\text{int}}\)

> **重要现实约束**：论文主叙事目前偏 S3590-09，但你的实验只有 S3590-08（带 epoxy）。后续建议在论文里明确“实验验证章节以 S3590-08 为主”，并把 `epoxy_absorbed` 的物理含义与系统误差地位写清楚。

---

## 7) Process docs（过程文档：docs/）

- **解析 sanity-check（analytic_check2）**：`docs/analytic_check2.md`
- **实验验证计划（S3590-08 + 5×5×5 GAGG）**：`docs/experiment_validation_plan.md`
- **轨迹可视化工具说明**：`docs/g4_track_viewer_gui.md`



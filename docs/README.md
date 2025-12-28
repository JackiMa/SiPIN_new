# SiPINLC 参考文档

> 项目重新开始前的核心参考资料（2024-12-28 整理）

---

## 📋 实验清单（最重要）

### `experiment_checklist.md`
**仿真实验进度跟踪**：包含所有需要做的实验，可勾选跟踪进度
- 验证性实验（场景 A/B/C）
- 论文需要的参数扫描
- 最终图表清单

---

## 📚 保留的核心文档

### 1. `optical_boundary_design.md`
**最重要的参考文档**：详细描述光学边界处理设计
- 几何结构（wrapper/sc_gap/crystal/grease/sipin）
- 边界分类（A/B/C/D/E/F）
- 配置参数（p, q, TMM 表等）
- p_det 物理含义

### 2. `analytic_check2.md`
**理论验证场景**：三个可手算的解析场景
- **场景 A**：侧/顶完美镜面（R=1），底面 Air/Grease
  - Air: ε_col ≈ 15.7%
  - Grease: ε_col ≈ 38.1%
- **场景 B**：侧/顶完美朗伯（R=1）→ ε_col → 100%
- **场景 C**：侧/顶朗伯（R=0.975）
  - Air: ε_col ≈ 69.8%
  - Grease: ε_col ≈ 83.2%

### 3. `code_logic_detailed.md`
**代码逻辑梳理**：DetectorConstruction 和 SteppingAction 的详细流程图

---

## 🔧 保留的核心脚本

| 文件 | 用途 |
|------|------|
| `scripts/theory_ecol.py` | 闭式理论模型计算 ε_col(σ_α, p) |
| `scripts/sipin_tmm.py` | Transfer Matrix Method 计算 p_det(λ, θ) |

---

## 📁 保留的宏文件

`mac/analytic_check2_*.mac`（6个核心测试场景）：
- `analytic_check2_A_air.mac` / `analytic_check2_A_grease.mac`
- `analytic_check2_B_air.mac` / `analytic_check2_B_grease.mac`
- `analytic_check2_C_air.mac` / `analytic_check2_C_grease.mac`

---

## ⚠️ 已知问题（导致重新开始的原因）

根据调试日志 `2024-12-28_debug_session_log.md`：

1. **位置判断 Bug**：`SiPINLCSteppingAction.cc` 中使用 `preStepPoint->GetPosition()` 获取边界位置，但应该使用 `postStepPoint->GetPosition()`

2. **反射推回逻辑问题**：即使 `applyHere=1`（wallModel 应生效），光子仍然穿透晶体进入 sc_gap

3. **需要重点检查的代码**：
   - 第 403 行、第 781 行：位置判断
   - 第 443-475 行：反射后推回逻辑

---

## 🎯 重新开始建议

1. 先跑通最简单的 **场景 C**（有吸收通道，容易验证统计闭合）
2. 确保 **统计闭合**：hitSi + 各种 Escaped = N
3. 再验证 **场景 B**（R=1 应趋近 100%）
4. 最后验证 **场景 A**（困光极限，可能需要 maxSteps 限制）

---

*整理时间：2024-12-28*


# SiPINLC Geant4 仿真实验清单

> **目标**：GAGG (5×5×5 mm³) + PTFE 包覆 + SiPIN，计算光收集与探测效率
> 
> **更新日期**：2025-12-29

---

## 验证路线图

```
阶段一 ──► 阶段二 ──► 阶段三 ──► 阶段四
p=t=1     p,t<1      TMM表       q贴合
(已完成)  (已完成)   (已完成)    (已完成)
```

---

## 阶段一：p = t = 1（已完成 ✓）

### 目的
验证 Kill + Spawn 策略正确性（100% PTFE 贴合）

### 结果

| 场景 | 理论值 | 模拟值 | 偏差 | 状态 |
|------|--------|--------|------|------|
| [x] C_air | 69.8% | 67.05% | -2.75% | ✓ 通过 |
| [x] C_grease | 83.2% | 83.97% | +0.77% | ✓ 通过 |

### 宏文件
- `mac/test_C_air_530nm.mac`
- `mac/test_C_grease_530nm.mac`

### 关键经验
- 使用 Kill + Spawn 策略，避免 SetPosition/SetMomentumDirection 被覆盖
- absorptionScale=10000 禁用晶体吸收
- 检查 Conservation Check: Delta = 0

---

## 阶段二：p, t ∈ [0, 1)（已完成 ✓）

### 目的
验证部分贴合 + TIR 效应

### 物理预测

当 p < 1 时，光子有两条路径：

| 路径 | 条件 | 结果 |
|------|------|------|
| 贴合 | U < p | 97.5% 反射，2.5% 吸收 |
| TIR | U ≥ p 且 θ > θ_c | **无损**反射回晶体 |
| 透射 | U ≥ p 且 θ ≤ θ_c | 进入 air_gap → PTFE（97.5%/2.5%）|

**关键洞察**：TIR 是无损的，而 PTFE 有 2.5% 吸收。

### 扫描结果（pdetMode=0, q=0, sigma=0.1）

| p=t | Air LCE | Grease LCE |
|-----|---------|------------|
| 0.0 | 61.07% | - |
| 0.5 | **72.70%** | **84.41%** |
| 1.0 | 67.26% | 82.19% |

**结论**：p=t=0.5 是最优值，TIR 效应减少了 PTFE 吸收

---

## 阶段三：代入 TMM 表（已完成 ✓）

### 目的
使用真实的 Si 界面反射率

### 设置
```bash
/SiPINLC/sipin/pdetMode 2    # CSV 查表模式
/SiPINLC/sipin/model 0       # 0=S3590-09, 1=S3590-08
```

### TMM 表文件
- S3590-09：`sipin_pdet_s3590_09_air/grease/gagg.csv`
- S3590-08：`sipin_pdet_s3590_08_air/grease.csv`

### 扫描结果（pdetMode=2, p=t=0.5, q=0）

| 配置 | S3590-09 LCE | S3590-08 LCE |
|------|--------------|--------------|
| Air | 70.80% | 70.97% |
| Grease | **84.41%** | **84.49%** |

**结论**：
1. TMM 降低 LCE 约 2-5%（真实反射+IQE损失）
2. S3590-09 vs S3590-08 差异 <0.2%
3. Grease 仍显著优于 Air (+14%)

---

## 阶段四：考虑 q（已完成 ✓）

### 目的
底面直接贴合 Si 的效应（无 grease 时）

### 物理机制
```
光子到达晶体底面（无 grease）:
├── U < q: GAGG → Si 直接界面（使用 pdet_gagg_si）
└── U ≥ q: GAGG → Air → Si 路径
```

### 扫描结果（pdetMode=2, p=t=0.5, Air）

| q | LCE (pdetMode=0) | LCE (pdetMode=2) |
|---|------------------|------------------|
| 0.0 | 72.70% | 70.80% |
| 0.5 | 90.00% | 86.50% |
| 1.0 | **91.70%** | **87.67%** |

**结论**：
1. q 对 LCE 影响最大（+15-20%）
2. 底面直接贴合 Si 显著减少 TIR 损失
3. 最优配置：p=t=0.5, q=1.0 → **87.67%**

---

## 参考理论公式

### 场景 C（p=t=1）闭式解

```
ε_col = (p_bottom × s) / (p_bottom × s + (1 - p_bottom) × (1 - R))

其中：
- p_bottom = 1/6（立方体底面占比）
- s = (n₂/n₁)²（朗伯分布下非TIR概率）
  - s_air = (1/1.86)² ≈ 0.289
  - s_grease = (1.46/1.86)² ≈ 0.617
- R = 0.975（PTFE 反射率）
```

### TIR 临界角

```
θ_c = arcsin(n₂/n₁)
- GAGG → Air: θ_c = arcsin(1/1.86) ≈ 32.5°
- GAGG → Grease: θ_c = arcsin(1.46/1.86) ≈ 51.7°
```

---

## 调试经验总结

### Kill + Spawn 策略

在 `UserSteppingAction` 中直接修改 track 会被 Geant4 覆盖。解决方案：
1. Kill 原光子：`track->SetTrackStatus(fStopAndKill)`
2. 创建新光子：相同能量、极化，新位置/方向
3. 添加到 secondary：`fpSteppingManager->GetfSecondary()->push_back(newTrack)`

### 常见陷阱

| 陷阱 | 症状 | 解决方案 |
|------|------|----------|
| StackingAction 崩溃 | SIGSEGV | 检查 `creatorProcess` 空指针 |
| 光子计数重复 | TotalGenerated 过高 | 跳过 spawn 的继续光子 |
| 吸收仍存在 | Crystal Absorbed 高 | absorptionScale=10000 |

### 已知问题

| 问题 | 描述 | 状态 |
|------|------|------|
| 角落导航 | G4SubtractionSolid 角落区域约 0.1-0.3% 光子"跳"到 World | 记录为 EscapedWorld，暂不处理 |

---

## 综合结论

### 最优配置建议

| 参数 | 最优值 | 说明 |
|------|--------|------|
| p=t | 0.5 | TIR/PTFE 平衡点 |
| q | 1.0 | 底面直接贴合 Si |
| 底层 | Grease | 减少 TIR 损失 |
| SiPIN | S3590-09/08 | 差异 <0.2% |
| pdetMode | 2 | TMM 表查找 |

### 性能范围

| 配置 | LCE 范围 |
|------|----------|
| 最差 (p=t=0, q=0, Air) | ~60% |
| 中等 (p=t=0.5, q=0, Grease) | ~84% |
| 最优 (p=t=0.5, q=1.0, TMM) | **~87%** |

---

*更新时间：2025-12-29*

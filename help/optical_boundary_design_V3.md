# 光学边界处理设计文档

> 本文档描述闪烁体光收集模拟中光学边界的处理逻辑和验证路线图。
> 
> **文档版本**: 3.0  
> **更新日期**: 2025-12-28

---

## 1. 几何结构概览

```
                    z ↑
                      │     * Source (实验模式: 0,0,3cm)
    ┌─────────────────┴─────────────────┐
    │         PTFE wrapper (顶面)        │
    ├───────────────────────────────────┤
    │           top_airgap (t贴合)       │  ← 顶部空气层 (默认 10μm)
    ├───┬───────────────────────────┬───┤
    │   │                           │   │
    │ P │                           │ P │  ← side_airgap (默认 10μm)
    │ T │       GAGG 晶体           │ T │     (p 贴合)
    │ F │     (调试模式源点)         │ F │
    │ E │                           │ E │
    │   │                           │   │
    ├───┴───────────────────────────┴───┤
    │      sc_bottom_gap (q贴合)        │  ← 底部空气/grease层 (默认 10μm)
    └───────────────────────────────────┘
    ┌───────────────────────────────────┐
    │            sipin_si               │  ← SiPIN 探测器
    └───────────────────────────────────┘
```

**贴合参数**：
- **p** (side_contact_ratio)：侧面 PTFE 贴合概率
- **t** (top_contact_ratio)：顶面 PTFE 贴合概率
- **q** (bottom_contact_ratio)：底面直接贴合 Si 概率（无 grease 时）

---

## 2. 验证路线图

### 阶段一：p = t = 1（已完成 ✓）

**目的**：验证 Kill + Spawn 策略正确

**设置**：100% PTFE 贴合，所有侧/顶面反射都由代码处理

| 场景 | 理论值 | 模拟值 | 偏差 | 状态 |
|------|--------|--------|------|------|
| C_air | 69.8% | 67.05% | -2.75% | ✓ |
| C_grease | 83.2% | 83.97% | +0.77% | ✓ |

**理论公式**（场景 C，p=t=1）：
```
ε_col = (p_bottom × s) / (p_bottom × s + (1 - p_bottom) × (1 - R))

其中：
- p_bottom = 1/6（立方体底面占比）
- s = (n₂/n₁)²（朗伯分布下非TIR概率）
- R = 0.975（PTFE 反射率）
```

---

### 阶段二：p, t ∈ [0, 1)（待验证）

**目的**：验证部分贴合 + TIR 效应

**物理机制**：当光子到达晶体侧面/顶面时：

```
抽取随机数 U ∈ [0, 1]
├── U < p（贴合）: Kill+Spawn 处理 PTFE 反射
│   └── 97.5% 漫反射回晶体，2.5% 被吸收
│
└── U ≥ p（未贴合）: 交由 Geant4 处理
    ├── θ > θ_c: TIR（全反射），无损返回晶体
    └── θ ≤ θ_c: 透射进入 air_gap → 到达 PTFE → 97.5% 反射 / 2.5% 吸收
```

**关键物理洞察**：
- **TIR 是无损的**：光子被全反射回晶体，没有能量损失
- **PTFE 反射有 2.5% 损失**：每次接触 PTFE 都有吸收概率
- **结论**：p < 1 时，部分光子通过 TIR 避免 PTFE 吸收，**可能增加**光收集效率

**待验证**：
- [ ] 对比 p=1.0 vs p=0.5 vs p=0.0 的光收集效率
- [ ] 验证 TIR 确实减少了 PTFE 吸收损失
- [ ] 绘制 ε_col(p) 曲线

---

### 阶段三：代入 TMM 表（待实现）

**目的**：真实 Si 界面探测概率

**设置**：`pdetMode = 2`，使用 CSV 查表

**三分支处理**：
```
光子到达 grease/air → Si 界面
├── 反射: 概率 (1 - p_det)
├── 探测: 概率 p_det × IQE
└── IQE损失: 概率 p_det × (1 - IQE)
```

**TMM 表**：
- `pdet_air_si.csv`：Air → Si 的 p_det(λ, θ)
- `pdet_grease_si.csv`：Grease → Si 的 p_det(λ, θ)
- `pdet_gagg_si.csv`：GAGG → Si 的 p_det(λ, θ)（直接贴合时）

---

### 阶段四：考虑 q（待实现）

**目的**：底面直接贴合 Si 的效应

**物理机制**：当光子到达晶体底面时（无 grease）：

```
抽取随机数 U ∈ [0, 1]
├── U < q（贴合）: GAGG → Si 直接界面
│   └── 使用 pdet_gagg_si 表处理
│
└── U ≥ q（未贴合）: 交由 Geant4 处理
    └── GAGG → Air → Si 路径
```

---

## 3. 边界类型与处理方式

| 边界 | 位置 | p/t/q=1 时 | p/t/q<1 时 |
|------|------|------------|------------|
| **A** | 晶体侧面 → air_gap | Kill+Spawn PTFE 反射 | 概率 p 贴合；1-p Geant4 处理 |
| **B** | 晶体顶面 → air_gap | Kill+Spawn PTFE 反射 | 概率 t 贴合；1-t Geant4 处理 |
| **C** | 晶体底面 → bottom_gap | Geant4 Fresnel | 概率 q 贴合 Si；1-q Geant4 处理 |
| **D** | air_gap → PTFE | N/A（不存在 air_gap） | Geant4 PTFE 表面（97.5% 反射） |
| **E** | bottom_gap → sipin_si | TMM 三分支 | TMM 三分支 |

---

## 4. Kill + Spawn 策略

### 4.1 问题背景

在 `UserSteppingAction` 中直接调用 `SetPosition`/`SetMomentumDirection` 会被 Geant4 覆盖。

### 4.2 解决方案

```cpp
void SpawnReflectedPhoton(G4Track* originalTrack,
                          const G4ThreeVector& newPos,
                          const G4ThreeVector& newDir)
{
    // 1. 获取原光子属性
    const G4double energy = originalTrack->GetKineticEnergy();
    const G4double globalTime = originalTrack->GetGlobalTime();
    const G4ThreeVector polarization = originalTrack->GetPolarization();
    
    // 2. 创建新光子
    G4DynamicParticle* newParticle = new G4DynamicParticle(
        G4OpticalPhoton::OpticalPhotonDefinition(),
        newDir.unit(), energy);
    newParticle->SetPolarization(polarization);
    
    // 3. 创建新 track
    G4Track* newTrack = new G4Track(newParticle, globalTime, newPos);
    newTrack->SetParentID(originalTrack->GetTrackID());
    newTrack->SetTrackStatus(fAlive);
    
    // 4. 添加到 secondary 列表
    fpSteppingManager->GetfSecondary()->push_back(newTrack);
    
    // 5. Kill 原光子
    originalTrack->SetTrackStatus(fStopAndKill);
}
```

### 4.3 注意事项

| 陷阱 | 症状 | 解决方案 |
|------|------|----------|
| StackingAction 崩溃 | SIGSEGV | 检查 `creatorProcess` 空指针 |
| 光子计数重复 | TotalGenerated 过高 | 跳过 parentID>0 且无 creator 的光子 |
| Crystal Absorbed 高 | 吸收仍存在 | absorptionScale=10000 |

---

## 5. 配置参数

### 5.1 贴合概率

```cpp
g_side_contact_ratio    // p: 侧面贴合概率 [0, 1]
g_top_contact_ratio     // t: 顶面贴合概率 [0, 1]
g_bottom_contact_ratio  // q: 底面贴合概率 [0, 1]（无 grease 时）
g_ptfe_reflectivity     // PTFE 反射率，默认 0.975
```

### 5.2 空气层厚度

```cpp
g_top_airgap_thickness     // 顶部空气层
g_side_airgap_thickness    // 侧面空气层
g_bottom_gap_thickness     // 底部间隙
g_bottom_gap_material      // 0=Air, 1=Grease
```

### 5.3 TMM 探测模型

```cpp
g_sipin_pdet_mode          // 0=off(hit即计数), 1=常数, 2=CSV查表
g_sipin_pdet_const         // 常数模式参数
g_sipin_iqe                // 内部量子效率，默认 0.9739
```

---

## 6. 光子去向分类（守恒）

**守恒方程**：
```
TotalGenerated = Detected + LossIQE + AbsorbedCrystal + AbsorbedPTFE 
               + AbsorbedGrease + EscapedOther
```

| 分类 | 描述 | 
|------|------|
| **Detected** | 被 Si 探测成功 |
| **LossIQE** | 进入 Si 但 IQE 损失 |
| **AbsorbedCrystal** | 被晶体自吸收 |
| **AbsorbedPTFE** | 被 PTFE 吸收（贴合或 air_gap 后） |
| **AbsorbedGrease** | 被 grease 吸收 |
| **EscapedOther** | 其他 |

---

## 7. 处理流程图

```mermaid
flowchart TD
    S([光子到达侧面/顶面]) --> RAND{抽取 U}
    
    RAND -- "U < p (贴合)" --> PTFE{PTFE 反射/吸收}
    PTFE -- "97.5%" --> SPAWN[Kill+Spawn 朗伯反射]
    PTFE -- "2.5%" --> ABS_PTFE[被 PTFE 吸收]
    
    RAND -- "U ≥ p (未贴合)" --> G4[Geant4 处理 GAGG→Air]
    G4 -- "θ > θ_c" --> TIR[TIR 全反射<br/>无损返回晶体]
    G4 -- "θ ≤ θ_c" --> TRANS[透射进入 air_gap]
    TRANS --> PTFE2{到达 PTFE}
    PTFE2 -- "97.5%" --> REF[朗伯反射]
    PTFE2 -- "2.5%" --> ABS_PTFE2[被 PTFE 吸收]
    
    style TIR fill:#90EE90
    style ABS_PTFE fill:#FF6347
    style ABS_PTFE2 fill:#FF6347
```

---

## 8. 理论预测：p < 1 时的效应

### 8.1 定性分析

当 p < 1 时，存在两条路径：
1. **贴合路径**（概率 p）：每次反射有 2.5% 吸收
2. **TIR 路径**（概率 1-p，且 θ > θ_c）：无损反射

TIR 临界角：
- GAGG→Air：θ_c = arcsin(1/1.86) ≈ 32.5°
- 入射角 > 32.5° 的光子可以通过 TIR 避免 PTFE 吸收

### 8.2 预期结果

- 对于大角度入射光子：p < 1 可能**增加**光收集效率
- 对于小角度入射光子：无论 p 如何都需要 PTFE 反射
- 综合效应：ε_col(p) 可能不是单调函数

### 8.3 待验证的参数扫描

| p | t | 预期趋势 | 状态 |
|---|---|----------|------|
| 1.0 | 1.0 | 基准（已验证）| ✓ |
| 0.5 | 0.5 | 比较 | [ ] |
| 0.0 | 0.0 | 纯 Geant4 + TIR | [ ] |

---

## 9. 宏命令速查

### 9.1 几何参数

```bash
/SiPINLC/geometry/crystalXYZ 5 5 5
/SiPINLC/geometry/sideContactRatio 1.0    # p
/SiPINLC/geometry/topContactRatio 1.0     # t
/SiPINLC/geometry/bottomGapMaterial 0     # 0=Air, 1=Grease
/SiPINLC/geometry/crystalSigmaAlpha 0.1 rad
/SiPINLC/geometry/rebuild
```

### 9.2 验证模式

```bash
/SiPINLC/sipin/pdetMode 0                 # hit即计数
/SiPINLC/material/absorptionScale 10000   # 禁用晶体吸收
```

### 9.3 粒子源

```bash
/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.34 eV            # 530nm
/SiPINLC/source/isotropic true
```

---

## 10. 下一步工作

1. **验证 p, t < 1**：
   - 创建 p=0.5, t=0.5 的测试宏
   - 对比 p=1 和 p=0 的结果
   - 分析 TIR 对光收集的影响

2. **代入 TMM 表**：
   - 启用 `pdetMode=2`
   - 使用真实的 Si 界面反射率

3. **考虑 q**：
   - 实现底面贴合逻辑
   - 使用 GAGG→Si TMM 表

---

*更新时间：2025-12-28*

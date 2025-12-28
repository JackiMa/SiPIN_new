# 光学边界处理设计文档

> **文档版本**: 3.1  
> **更新日期**: 2025-12-28

---

## 1. 几何结构（新版 - SubtractionSolid）

### 1.1 层级关系

```
World
├── SiPIN
│   ├── sipin_si (Si 探测器)
│   └── sipin_ceramics
├── bottom_gap (Air 或 Grease)
├── wrapper (PTFE 壳, SubtractionSolid)  ← 用减法实心挖空
└── air_gap (独立于 wrapper)              ← World 的直接子体积
    └── crystal (GAGG)
```

### 1.2 结构示意图

```
                    z ↑
    ╔═════════════════════════════════════╗
    ║         wrapper (PTFE 壳)           ║  ← SubtractionSolid
    ║  ┌─────────────────────────────┐    ║
    ║  │      air_gap (空气)         │    ║  ← World 的子体积
    ║  │  ┌─────────────────────┐    │    ║
    ║  │  │      crystal        │    │    ║
    ║  │  └─────────────────────┘    │    ║
    ║  └─────────────────────────────┘    ║
    ╚═════════════════════════════════════╝ ← 底部开口
    ┌─────────────────────────────────────┐
    │         bottom_gap (air/grease)     │
    └─────────────────────────────────────┘
    ╔═════════════════════════════════════╗
    ║              SiPIN (Si)             ║
    ╚═════════════════════════════════════╝
```

### 1.3 为什么用 SubtractionSolid？

**问题**：旧结构中 `air_gap` 是 `wrapper` 的子体积，光子从 `air_gap` → `wrapper` 时边界处理不正确，导致光子穿透 PTFE。

**解决方案**：
- `wrapper` 用 `G4SubtractionSolid` 挖空成壳
- `air_gap` 独立放在 World 中
- `air_gap` 和 `wrapper` 是 World 的两个独立子体积
- 光子从 `air_gap` → `wrapper` 是明确的跨体积边界

---

## 2. 边界表面定义

### 2.1 PTFE 反射表面

```cpp
// SkinSurface：应用于 wrapper 的所有表面
new G4LogicalSkinSurface("WrapperSurface", l_wrapper, surf_Hreflex);

// BorderSurface：air_gap ↔ wrapper 边界
new G4LogicalBorderSurface("AirgapToWrapper", p_airgap, p_wrapper, surf_Hreflex);
new G4LogicalBorderSurface("WrapperToAirgap", p_wrapper, p_airgap, surf_Hreflex);
```

`surf_Hreflex` 定义：
- 类型：`dielectric_dielectric`
- 表面处理：`groundfrontpainted`（漫反射）
- 反射率：97.5%（2.5% 吸收）

### 2.2 晶体表面粗糙度

```cpp
if (g_crystal_sigma_alpha > 0.0) {
    auto* surfCrystal = new G4OpticalSurface("CrystalAir_UNIFIED");
    surfCrystal->SetType(dielectric_dielectric);
    surfCrystal->SetModel(unified);
    surfCrystal->SetFinish(ground);
    surfCrystal->SetSigmaAlpha(g_crystal_sigma_alpha);
    
    new G4LogicalBorderSurface("CrystalToAirgapSurface", p_crystal, p_airgap, surfCrystal);
    new G4LogicalBorderSurface("AirgapToCrystalSurface", p_airgap, p_crystal, surfCrystal);
}
```

---

## 3. 贴合概率处理（p, t）

### 3.1 物理模型

当光子到达晶体侧面/顶面时：

```
抽取随机数 U ∈ [0, 1]
├── U < p（贴合）: Kill+Spawn 处理 PTFE 反射
│   ├── 97.5%: 朗伯漫反射回晶体
│   └── 2.5%: 被 PTFE 吸收
│
└── U ≥ p（未贴合）: 交由 Geant4 处理
    ├── θ > θ_c: TIR（全反射），无损返回晶体
    └── θ ≤ θ_c: 透射进入 air_gap
        └── 到达 wrapper 边界 → PTFE 反射/吸收
```

### 3.2 TIR 临界角

```
θ_c = arcsin(n₂/n₁)

GAGG → Air:   θ_c = arcsin(1/1.86) ≈ 32.5°
GAGG → Grease: θ_c = arcsin(1.46/1.86) ≈ 51.7°
```

### 3.3 关键洞察

- **TIR 是无损的**：光子被反射回晶体，没有吸收
- **PTFE 有 2.5% 吸收**：每次接触 PTFE 都可能损失
- **p < 1 可能增加光收集**：大角度光子通过 TIR 避免 PTFE 吸收

---

## 4. Kill + Spawn 策略

### 4.1 为什么需要

在 `UserSteppingAction` 中直接调用 `SetPosition`/`SetMomentumDirection` 会被 Geant4 覆盖。

### 4.2 实现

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

---

## 5. 验证路线图

### 阶段一：p = t = 1（验证中）

验证新几何 + Kill+Spawn 策略

| 场景 | 理论值 | 目标 |
|------|--------|------|
| C_air | 69.8% | ~67% |
| C_grease | 83.2% | ~84% |

### 阶段二：p, t < 1

验证部分贴合 + TIR 效应

| p | t | 预期趋势 |
|---|---|----------|
| 1.0 | 1.0 | 基准 |
| 0.5 | 0.5 | TIR 效应 |
| 0.0 | 0.0 | 纯 Geant4 |

### 阶段三：TMM 表

启用 `pdetMode=2`，真实 Si 界面反射率

### 阶段四：q 贴合

底面直接贴合 Si 的效应

---

## 6. 配置参数

```cpp
// 贴合概率
g_side_contact_ratio    // p: 侧面贴合 [0, 1]
g_top_contact_ratio     // t: 顶面贴合 [0, 1]
g_bottom_contact_ratio  // q: 底面贴合 [0, 1]
g_ptfe_reflectivity     // PTFE 反射率，默认 0.975

// 空气层厚度
g_top_airgap_thickness     // 顶部空气层
g_side_airgap_thickness    // 侧面空气层
g_bottom_gap_thickness     // 底部间隙
g_bottom_gap_material      // 0=Air, 1=Grease

// TMM 探测模型
g_sipin_pdet_mode          // 0=off, 1=常数, 2=CSV
g_sipin_iqe                // IQE，默认 0.9739
```

---

## 7. 宏命令速查

```bash
# 几何参数
/SiPINLC/geometry/crystalXYZ 5 5 5
/SiPINLC/geometry/sideContactRatio 1.0
/SiPINLC/geometry/topContactRatio 1.0
/SiPINLC/geometry/bottomGapMaterial 0     # 0=Air, 1=Grease
/SiPINLC/geometry/crystalSigmaAlpha 0.1 rad
/SiPINLC/geometry/rebuild

# 验证模式
/SiPINLC/sipin/pdetMode 0                 # hit即计数
/SiPINLC/material/absorptionScale 10000   # 禁用晶体吸收

# 粒子源
/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.34 eV
/SiPINLC/source/isotropic true
```

---

*更新时间：2025-12-28*


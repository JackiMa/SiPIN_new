# 光学边界处理设计文档

> 本文档描述闪烁体光收集模拟中所有光学边界的处理逻辑。
> 
> **文档版本**: 2.0 (重构版)  
> **更新日期**: 2024-12-28

---

## 1. 几何结构概览

```
                    z ↑
                      │
    ┌─────────────────┴─────────────────┐
    │         PTFE wrapper (顶面)        │
    ├───────────────────────────────────┤
    │           top_airgap              │  ← 顶部空气层 (默认 100μm)
    ├───┬───────────────────────────┬───┤
    │   │                           │   │
    │ P │                           │ P │  ← side_airgap (默认 100μm)
    │ T │       GAGG 晶体           │ T │
    │ F │                           │ F │
    │ E │                           │ E │
    │   │                           │   │
    ├───┴───────────────────────────┴───┤
    │      sc_bottom_gap (无grease时)   │  ← 底部空气层 (默认 10μm)
    │      或 optical_grease (有grease) │  ← 光学耦合剂层
    └───────────────────────────────────┘
    ┌───────────────────────────────────┐
    │            sipin_si               │  ← SiPIN 探测器
    └───────────────────────────────────┘
```

---

## 2. 光子去向分类（守恒）

**守恒方程**：
```
TotalGenerated = Detected + LossIQE + AbsorbedCrystal + AbsorbedPTFE 
               + AbsorbedGrease + EscapedTop + EscapedSide + EscapedOther
```

| 分类 | 描述 | 统计变量 |
|------|------|----------|
| **Detected** | 被 Si 探测成功 | `fLightCollection` |
| **LossIQE** | 进入 Si 但 IQE 损失 | `fLossIQE` |
| **AbsorbedCrystal** | 被晶体自吸收 | `fEscapeAbsorbed` |
| **AbsorbedPTFE** | 被 PTFE 吸收 | `fEscapePTFE` |
| **AbsorbedGrease** | 被 grease 吸收 | `fEscapeGrease` |
| **EscapedTop** | 从顶面逃逸 | `fEscapeTopAir` |
| **EscapedSide** | 从侧面逃逸 | `fEscapeSideAir` |
| **EscapedOther** | 其他（MaxHits、逃出世界等）| `fEscapeOther` |

---

## 3. 边界类型与处理方式

| 边界 | 位置 | 处理方式 | 代码触发条件 |
|------|------|----------|--------------|
| **A** | 晶体侧面 → sc_gap | 概率贴合 (p) + PTFE 反射 | `HandleSideContact()` |
| **B** | 晶体顶面 → sc_gap | Geant4 默认 Fresnel/TIR | 不拦截 |
| **C** | 晶体底面 → sc_bottom_gap | 概率贴合 (q) + GAGG→Si TMM | `HandleBottomContact()` |
| **D** | 晶体底面 → optical_grease | Geant4 Fresnel | 不拦截 |
| **E** | sc_bottom_gap → sipin_si | Air→Si TMM 三分支 | `HandleSiInterface()` |
| **F** | optical_grease → sipin_si | Grease→Si TMM 三分支 | `HandleSiInterface()` |

---

## 4. 配置参数

```cpp
// === 贴合概率 ===
g_side_contact_ratio    // p: 侧面贴合 PTFE 的概率 [0, 1]
g_bottom_contact_ratio  // q: 底面贴合 Si 的概率（无 grease 时）[0, 1]

// === 空气层厚度 ===
g_top_airgap_thickness     // 顶部空气层，默认 100μm
g_gap_thickness            // 侧面空气层，默认 100μm
g_bottom_airgap_thickness  // 底部空气层（无 grease 时），默认 10μm

// === Grease ===
g_grease_thickness      // > 10μm 时创建 grease 层

// === TMM 表路径 ===
g_sipin_pdet_csv_air    // Air → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_grease // Grease → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_gagg   // GAGG → Si 的 p_det(λ, θ) 表（底面贴合时）

// === IQE ===
g_sipin_iqe             // 内部量子效率，默认 0.9739

// === Si 反射模型 ===
g_si_specular_fraction  // 镜面反射占比 [0,1]，默认 1.0（纯镜面）

// === 调试模式 ===
g_sanity_wall_model        // 0=OFF, 1=镜面, 2=朗伯（仅验证实验）
g_sanity_wall_reflectivity // 壁面反射率
```

---

## 5. p_det 物理含义

**TMM 计算的 p_det = 1 - R**，其中 R 是功率反射率。

| 符号 | 含义 | 范围 |
|------|------|------|
| p_det | 光子进入 Si 的概率 | 0~1 |
| IQE | 内部量子效率 | 0.9739 |
| **探测概率** | = p_det × IQE | 0~1 |

**三分支概率分配**：
- 反射：`1 - p_det`
- 探测：`p_det × IQE`
- IQE损失：`p_det × (1 - IQE)`

---

## 6. 处理流程图

```mermaid
flowchart TD
    S([光子 Step]) --> CHK{是光学光子?}
    CHK -- 否 --> END([return])
    CHK -- 是 --> GEN{第一步?}
    
    GEN -- 是 --> COUNT[统计产生: Scint/Cherenkov/GPS]
    GEN -- 否 --> PATH
    COUNT --> PATH[累加晶体内路程]
    
    PATH --> BC{底面贴合?<br>crystal→sc_bottom_gap}
    BC -- 是且U<q --> HBC[HandleBottomContact:<br>GAGG→Si TMM 三分支]
    BC -- 否 --> SI
    HBC --> END
    
    SI{Si界面?<br>grease/air→sipin_si} -- 是 --> HSI[HandleSiInterface:<br>TMM 三分支]
    SI -- 否 --> WALL
    HSI --> END
    
    WALL{wallModel?} -- 激活 --> HWM[HandleWallModel:<br>强制反射/吸收]
    WALL -- 关闭 --> SIDE
    HWM --> END
    
    SIDE{侧面贴合?<br>crystal→sc_gap} -- 是且U<p --> HSC[HandleSideContact:<br>PTFE 反射]
    SIDE -- 否 --> KILL
    HSC --> END
    
    KILL{光子被kill?} -- 是 --> CLASS[ClassifyPhotonFate:<br>按位置分类]
    KILL -- 否 --> END
    CLASS --> END
```

---

## 7. 代码结构

### 7.1 文件组织

```
include/
├── OpticalBoundaryHelper.hh    # 辅助函数（反射、位置计算等）
├── SiPINLCSteppingAction.hh    # 边界处理入口
├── SiPINLCEventAction.hh       # 事件级统计
├── SiPINLCRunStats.hh          # Run 级别统计（MT-safe）
└── SiPINLCRunAction.hh         # Run 管理

src/
├── OpticalBoundaryHelper.cc
├── SiPINLCSteppingAction.cc
├── SiPINLCEventAction.cc
├── SiPINLCRunStats.cc
└── SiPINLCRunAction.cc
```

### 7.2 OpticalBoundaryHelper 接口

```cpp
namespace OpticalBoundary {

// 常量
constexpr G4double kPushDistance = 0.1 * um;  // 100nm

// 几何
struct CrystalGeometry { ... };
enum class CrystalFace { SIDE_X_POS, SIDE_X_NEG, SIDE_Y_POS, SIDE_Y_NEG, TOP, BOTTOM, NONE };
CrystalFace IdentifyFace(const G4ThreeVector& pos, const CrystalGeometry& geo, G4double tol);
G4ThreeVector GetOutwardNormal(CrystalFace face);

// 反射
G4ThreeVector SpecularReflect(const G4ThreeVector& incident, const G4ThreeVector& normal);
G4ThreeVector LambertianReflect(const G4ThreeVector& inwardNormal);
G4ThreeVector MixedReflect(const G4ThreeVector& incident, const G4ThreeVector& normal, G4double specularFrac);

// 边界处理
enum class BoundaryResult { NOT_HANDLED, REFLECTED, DETECTED, ABSORBED };
BoundaryResult HandleTMMInterface(G4Track*, G4double pdet, G4double iqe, ...);
BoundaryResult HandlePTFEContact(G4Track*, G4double reflectivity, ...);

}
```

### 7.3 SteppingAction 结构

```cpp
void SiPINLCSteppingAction::UserSteppingAction(const G4Step* step) {
    // 1. 光子产生统计
    CountPhotonGeneration(track);
    
    // 2. 累加晶体内路程
    // 3. 底面贴合处理
    HandleBottomContact(track, step);
    
    // 4. Si 界面处理
    HandleSiInterface(track, step, preVolName);
    
    // 5. wallModel 调试拦截
    HandleWallModel(track, step);
    
    // 6. 侧面贴合处理
    HandleSideContact(track, step);
    
    // 7. 光子终止归类
    ClassifyPhotonFate(track, preVolName, postVolName);
}
```

---

## 8. 设计原则

| # | 原则 | 说明 |
|---|------|------|
| 1 | **反射方向 vs 推送方向分离** | 反射方向用于物理；推送方向只用于避免卡边界 |
| 2 | **push ≤ 100nm** | 远小于最薄层（1μm），避免穿透 |
| 3 | **贴合反射直接回晶体内侧** | 避免额外 Air↔GAGG 界面损失 |
| 4 | **θ 用 preStepPoint 动量** | 入射方向，避免被边界过程修改 |
| 5 | **Si 反射默认镜面** | 平面硅表面接近镜面 |
| 6 | **光子去向必须守恒** | 每个光子必须归类到 8 个分类之一 |

---

## 9. 输出统计

### 9.1 CSV 输出 (`run_summary.csv`)

每次 Run 结束后自动追加一行，包含：

| 列 | 说明 |
|----|------|
| RunID | 运行编号 |
| NEvents | 事件数 |
| ScintGenerated | 产生的闪烁光子数 |
| CherenkovGenerated | 产生的切伦科夫光子数 |
| TotalGenerated | 总产生光子数 |
| Detected | 探测到的光子数 |
| LossIQE | IQE 损失 |
| AbsorbedCrystal | 晶体自吸收 |
| AbsorbedPTFE | PTFE 吸收 |
| AbsorbedGrease | Grease 吸收 |
| EscapedTop | 顶面逃逸 |
| EscapedSide | 侧面逃逸 |
| EscapedOther | 其他损失 |
| TotalAccounted | 总归类数（应等于 TotalGenerated）|
| ConservationDelta | 守恒差异（应为 0）|
| LightCollectionEfficiency | 光收集效率 |
| MeanIncidenceAngle_deg | 平均入射角 |
| MeanHitCount | 平均撞击次数 |
| pdetMode | p_det 模式 |
| iqe | IQE 值 |
| sideContactRatio | 侧面贴合概率 |
| bottomContactRatio | 底面贴合概率 |
| greaseThickness_um | grease 厚度 |
| absorptionScale | 吸收缩放因子 |
| wallModel | 壁面模型 |
| wallReflectivity | 壁面反射率 |

### 9.2 ROOT 直方图

| ID | 名称 | 描述 |
|----|------|------|
| H1[0] | ScintillationWavelength | 闪烁光谱 |
| H1[1] | CherenkovLightWavelength | 切伦科夫光谱 |
| H1[2] | DetectedPhotonWavelength | 探测光子波长 |
| H1[3] | EnergyDepositionInCrystal | 晶体能量沉积 |
| H1[4] | DetectedPhotonsPerEvent | 每事件探测光子数 |
| H1[7] | IncidenceAngle | 入射角分布 |
| H1[8] | HitCountPerPhoton | 每光子撞击次数 |
| H1[9] | PhotonFateChannel | 光子去向分类 |
| H1[10] | GeneratedPhotonsPerEvent | 每事件产生光子数 |
| H1[11] | PhotonPathInCrystal | 晶体内路程 |
| H2[0] | SourcePosition | 源位置 |
| H2[1] | DetectedPhotonPosition | 探测位置 |

---

## 10. 验证实验

### 10.1 守恒检查

每次 Run 结束时自动检查：
```
TotalGenerated == TotalAccounted
```

如果不相等，会在输出中标记 `FAILED`。

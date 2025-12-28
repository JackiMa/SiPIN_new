# 光学边界处理设计文档

> 本文档描述闪烁体光收集模拟中所有光学边界的处理逻辑。
> 
> **文档版本**: 2.1  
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
| **A** | 晶体侧面 → air_gap | 概率贴合 (p) + PTFE 漫反射 | `HandleSideContact()` |
| **B** | 晶体顶面 → air_gap | 概率贴合 (t) + PTFE 漫反射 | `HandleTopContact()` |
| **C** | 晶体底面 → bottom_gap | 概率贴合 (q) + GAGG→Si TMM | `HandleBottomContact()` |
| **D** | 晶体底面 → grease | Geant4 Fresnel | 不拦截 |
| **E** | bottom_gap → sipin_si | Air→Si TMM 三分支 | `HandleSiInterface()` |
| **F** | grease → sipin_si | Grease→Si TMM 三分支 | `HandleSiInterface()` |
| **G** | air_gap → Scintillator (PTFE) | PTFE 反射 (g_ptfe_reflectivity) | `HandleAirGapToPTFE()` |

> **注意**: 当 p/t < 1 时，部分光子会进入 air_gap 并到达 PTFE 边界，由边界 G 处理。

---

## 4. 配置参数

### 4.1 贴合概率

```cpp
g_side_contact_ratio    // p: 侧面贴合 PTFE 的概率 [0, 1]，默认 0
g_top_contact_ratio     // t: 顶面贴合 PTFE 的概率 [0, 1]，默认 0
g_bottom_contact_ratio  // q: 底面贴合 Si 的概率（无 grease 时）[0, 1]，默认 0
g_ptfe_reflectivity     // PTFE 反射率，默认 0.975 (97.5%)
```

### 4.2 空气层厚度

```cpp
g_top_airgap_thickness     // 顶部空气层，默认 10μm
g_side_airgap_thickness    // 侧面空气层，默认 10μm
g_bottom_gap_thickness     // 底部间隙（air/grease），默认 10μm
g_bottom_gap_material      // 0=Air, 1=Grease
```

### 4.3 TMM 探测模型

```cpp
g_sipin_pdet_mode          // 0=off(hit即计数), 1=常数, 2=CSV查表
g_sipin_pdet_const         // 常数模式参数
g_sipin_pdet_csv_air       // Air → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_grease    // Grease → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_gagg      // GAGG → Si 的 p_det(λ, θ) 表（底面贴合时）
g_sipin_iqe                // 内部量子效率，默认 0.9739
g_si_specular_fraction     // 镜面反射占比 [0,1]，默认 1.0
```

### 4.4 调试模式

```cpp
g_sanity_wall_model        // 0=OFF, 1=镜面, 2=朗伯（仅验证实验）
g_sanity_wall_reflectivity // 壁面反射率
g_sanity_wall_apply_side   // 应用到侧面
g_sanity_wall_apply_top    // 应用到顶面
```

---

## 5. 粒子源配置

### 5.1 两种模式

| 模式 | 名称 | 位置 | 方向 | 粒子 |
|------|------|------|------|------|
| 0 | 调试模式 | 晶体中心 (0,0,0) | 球面均匀（各向同性） | 可配置 |
| 1 | 实验模式 | (0, 0, 3cm) | 晶体投影抽样 | gamma 662keV |

### 5.2 宏命令

```bash
# 调试模式（默认）
/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.0 eV
/SiPINLC/source/position 0 0 0 mm

# 实验模式
/SiPINLC/source/mode 1
/SiPINLC/source/height 3 cm
```

### 5.3 球面均匀抽样

```cpp
// 正确方法：cosθ 在 [-1, 1] 均匀分布
G4double cosTheta = 2.0 * G4UniformRand() - 1.0;
G4double sinTheta = std::sqrt(1.0 - cosTheta * cosTheta);
G4double phi = 2.0 * CLHEP::pi * G4UniformRand();
direction = (sinTheta*cos(phi), sinTheta*sin(phi), cosTheta);
```

**注意**：常见错误是对 θ 本身均匀分布 (`theta = pi * U`)，这会导致极点密度过高。

---

## 6. p_det 物理含义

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

## 7. 处理流程图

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
    WALL -- 关闭 --> TOP
    HWM --> END
    
    TOP{顶面贴合?<br>crystal→sc_gap且face=TOP} -- 是且U<t --> HTC[HandleTopContact:<br>PTFE 漫反射]
    TOP -- 否 --> SIDE
    HTC --> END
    
    SIDE{侧面贴合?<br>crystal→sc_gap} -- 是且U<p --> HSC[HandleSideContact:<br>PTFE 漫反射]
    SIDE -- 否 --> KILL
    HSC --> END
    
    KILL{光子被kill?} -- 是 --> CLASS[ClassifyPhotonFate:<br>按位置分类]
    KILL -- 否 --> END
    CLASS --> END
```

---

## 8. 代码结构

### 8.1 文件组织

```
include/
├── config.hh                   # 全局配置参数（分段整理）
├── OpticalBoundaryHelper.hh    # 辅助函数
├── SiPINLCSteppingAction.hh    # 边界处理入口
├── SiPINLCEventAction.hh       # 事件级统计
├── SiPINLCRunStats.hh          # Run 级别统计（MT-safe）
├── SiPINLCRunAction.hh         # Run 管理
├── SiPINLCPrimaryGeneratorAction.hh   # 粒子源
└── SiPINLCPrimaryGeneratorMessenger.hh # 源宏命令

src/
├── OpticalBoundaryHelper.cc
├── SiPINLCSteppingAction.cc
├── SiPINLCEventAction.cc
├── SiPINLCRunStats.cc
├── SiPINLCRunAction.cc
├── SiPINLCPrimaryGeneratorAction.cc
└── SiPINLCPrimaryGeneratorMessenger.cc
```

### 8.2 config.hh 结构

```cpp
// 1. 物理过程开关
// 2. 粒子源配置
// 3. 世界体积
// 4. 晶体与包覆层
// 5. SiPIN 探测器
// 6. 空气层与贴合率
// 7. TMM 探测模型
// 8. 调试/验证模式
// 9. 直方图 ID
// 10. 其他
```

### 8.3 OpticalBoundaryHelper 接口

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

---

## 9. 设计原则

| # | 原则 | 说明 |
|---|------|------|
| 1 | **反射方向 vs 推送方向分离** | 反射方向用于物理；推送方向只用于避免卡边界 |
| 2 | **push ≤ 100nm** | 远小于最薄层（1μm），避免穿透 |
| 3 | **贴合反射直接回晶体内侧** | 避免额外 Air↔GAGG 界面损失 |
| 4 | **θ 用 preStepPoint 动量** | 入射方向，避免被边界过程修改 |
| 5 | **Si 反射默认镜面** | 平面硅表面接近镜面 |
| 6 | **光子去向必须守恒** | 每个光子必须归类到 8 个分类之一 |
| 7 | **球面均匀用 cosθ 均匀** | 避免极点密度过高 |

---

## 10. 宏命令速查

### 10.1 几何参数

```bash
/SiPINLC/geometry/crystalXYZ 5 5 5        # 晶体尺寸 (mm)
/SiPINLC/geometry/topAirGap 10 um         # 顶部空气层
/SiPINLC/geometry/sideAirGap 10 um        # 侧面空气层
/SiPINLC/geometry/bottomGap 10 um         # 底部间隙
/SiPINLC/geometry/bottomGapMaterial 1     # 0=Air, 1=Grease
/SiPINLC/geometry/sideContactRatio 0.0    # p: 侧面贴合
/SiPINLC/geometry/topContactRatio 0.0     # t: 顶面贴合
/SiPINLC/geometry/rebuild                 # 重建几何
```

### 10.2 SiPIN 模型

```bash
/SiPINLC/sipin/pdetMode 2                 # 0=off, 1=const, 2=csv
/SiPINLC/sipin/pdetConst 1.0              # 常数 p_det
/SiPINLC/sipin/iqe 0.9739                 # IQE
/SiPINLC/sipin/bottomContactRatio 0.0     # q: 底面贴合
/SiPINLC/sipin/specularFraction 1.0       # Si反射类型
```

### 10.3 粒子源

```bash
/SiPINLC/source/mode 0                    # 0=调试, 1=实验
/SiPINLC/source/particle opticalphoton    # 粒子类型
/SiPINLC/source/energy 2.0 eV             # 能量
/SiPINLC/source/position 0 0 0 mm         # 位置（调试模式）
/SiPINLC/source/height 3 cm               # 源高度（实验模式）
```

### 10.4 验证模式

```bash
/SiPINLC/sanity/wallModel 2               # 0=off, 1=specular, 2=lambertian
/SiPINLC/sanity/wallReflectivity 0.975    # 壁面反射率
/SiPINLC/sanity/wallApplySide true        # 应用到侧面
/SiPINLC/sanity/wallApplyTop true         # 应用到顶面
/SiPINLC/material/absorptionScale 100     # 吸收弱化
```

---

## 11. 典型使用场景

### 11.1 调试：验证光收集（wallModel 朗伯）

```bash
# 弱化吸收 + 朗伯反射 → 理论上趋近 100% 光收集
/SiPINLC/material/absorptionScale 100
/SiPINLC/sanity/wallModel 2
/SiPINLC/sanity/wallReflectivity 1.0
/SiPINLC/sipin/pdetMode 0
/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.0 eV
/run/beamOn 10000
```

### 11.2 真实实验：gamma 照射

```bash
/SiPINLC/source/mode 1
/SiPINLC/source/height 3 cm
/SiPINLC/sipin/pdetMode 2
/SiPINLC/geometry/bottomGapMaterial 1     # Grease
/run/beamOn 1000
```

---

## 12. 验证实验结果

### 12.1 场景 C：侧/顶朗伯反射 (R=0.975)

使用 `wallModel=2, wallReflectivity=0.975, pdetMode=0, absorptionScale=100`

| 场景 | 理论值 | 仿真值 (1000光子) | 误差 |
|------|--------|-------------------|------|
| C_air | 69.8% | 75.1% | +7.6% |
| C_grease | 83.2% | 84.6% | +1.7% |

> **分析**: 仿真结果与理论值接近。差异可能来自：
> - 有限统计 (N=1000)
> - 理论模型假设完全充分混合，实际晶体几何有方向性
> - 底面开口效应

---

*创建时间：2024-12-28*  
*更新时间：2025-12-28*

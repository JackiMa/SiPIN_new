# 光学边界处理设计文档

> 本文档详细描述闪烁体光收集模拟中所有光学边界的处理逻辑。

---

## 1. 几何结构概览

```
                    z ↑
                      │
    ┌─────────────────┴─────────────────┐
    │         PTFE wrapper (顶面)        │
    ├───────────────────────────────────┤
    │           top_airgap              │  ← 顶部空气层 (默认 100μm，按 Geant4 默认处理)
    ├───┬───────────────────────────┬───┤
    │   │                           │   │
    │ P │                           │ P │  ← side_airgap (默认 1μm)
    │ T │       GAGG 晶体           │ T │
    │ F │                           │ F │
    │ E │                           │ E │
    │   │                           │   │
    ├───┴───────────────────────────┴───┤
    │      sc_bottom_gap (无grease时)   │  ← 底部空气层 (默认 1μm)
    │      或 optical_grease (有grease) │  ← 光学耦合剂层
    └───────────────────────────────────┘
    ┌───────────────────────────────────┐
    │            sipin_si               │  ← SiPIN 探测器
    └───────────────────────────────────┘
```

---

## 2. 边界类型分类

| 边界 | 位置 | 处理方式 |
|------|------|----------|
| **A** | 晶体侧面 → sc_gap | 概率贴合法 (p) + PTFE 反射 |
| **B** | 晶体顶面 → sc_gap | 视 top_airgap_thickness 而定 |
| **C** | 晶体底面 → sc_bottom_gap | 概率贴合法 (q) + TMM (无 grease) |
| **D** | 晶体底面 → optical_grease | Fresnel (有 grease) |
| **E** | sc_bottom_gap → sipin_si | TMM table_air |
| **F** | optical_grease → sipin_si | TMM table_grease |

### 2.1 代码-文档对照速查（当前实现）

| 文档边界 | 代码触发条件（`SiPINLCSteppingAction.cc`） | 备注 |
|---|---|---|
| A | `isBoundary && pre=crystal && post=sc_gap` 且 `isSide && U<p` | 贴合面片：反射留在 `sc_gap` 侧，方向指向晶体 |
| B | `isBoundary && pre=crystal && post=sc_gap` 且 **命中顶面** | **当前实现：顶面不做 p 贴合，始终 Geant4 Fresnel/TIR** |
| C | `isBoundary && pre=crystal && post=sc_bottom_gap` 且 `U<q` | 贴合：直接执行 **GAGG→Si** 三分支并 push 回晶体 |
| D | `isBoundary && pre=crystal && post=optical_grease` | **当前实现：不拦截**，交给 Geant4 Fresnel |
| E | `isBoundary && post=sipin_si && pre=sc_bottom_gap` | **当前实现：table_air**（q 已在 C 处处理） |
| F | `isBoundary && post=sipin_si && pre=optical_grease` | table_grease |

---

## 3. 配置参数

```cpp
// === 贴合概率 ===
g_side_contact_ratio    // p: 侧面贴合 PTFE 的概率 [0, 1]
g_bottom_contact_ratio  // q: 底面贴合 Si 的概率（无 grease 时）[0, 1]  [新增]

// === 空气层厚度 ===
g_top_airgap_thickness     // 顶部空气层，默认 100μm（>0 时按 Geant4 默认光学过程处理）
g_gap_thickness            // 侧面空气层，默认 1μm
g_bottom_airgap_thickness  // 底部空气层（无 grease 时），默认 1μm

// === Grease ===
g_grease_thickness      // > 10μm 时创建 grease 层

// === TMM 表路径 ===
g_sipin_pdet_csv_air    // Air → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_grease // Grease → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_gagg   // GAGG → Si 的 p_det(λ, θ) 表（底面贴合时）

// === IQE ===
g_sipin_iqe             // 内部量子效率，默认 0.9739

// === Si 反射模型 ===
g_si_specular_fraction  // 镜面反射占比 [0,1]，默认 1.0（纯镜面），0=纯漫反射
```

---

## 3.1 p_det 物理含义（重要！）

**TMM 计算的 p_det = 1 - R**，其中 R 是功率反射率。

| 符号 | 含义 | 范围 |
|------|------|------|
| p_det | 光子进入 Si 的概率（=吸收率 A） | 0~1 |
| IQE | 内部量子效率（载流子收集效率） | 0.9739 |
| **探测概率** | = p_det × IQE | 0~1 |

**三分支概率分配**：
- 反射：`1 - p_det`
- 探测：`p_det × IQE`
- 内部损失：`p_det × (1 - IQE)`

---

## 4. 详细流程图

### 4.1 主流程：光子边界处理

```
光子到达几何边界
        │
        ▼
┌───────────────────────────────────────┐
│ 判断边界类型 (preVolume → postVolume) │
└───────────────────────────────────────┘
        │
        ├─── crystal → sc_gap ─────────► [流程 4.2.1: 侧面/顶面]
        │
        ├─── crystal → sc_bottom_gap ──► [流程 4.2.2: 底面(无grease)]
        │
        ├─── crystal → optical_grease ─► [流程 4.2.3: 底面(有grease)]
        │
        ├─── sc_bottom_gap → sipin_si ─► [流程 4.3: Air→Si TMM]
        │
        ├─── optical_grease → sipin_si ► [流程 4.4: Grease→Si TMM]
        │
        └─── 其他边界 ─────────────────► Geant4 默认处理
```

### 4.1.1 **实现版本（as-built）**：`SiPINLCSteppingAction.cc` 的真实执行顺序（强烈建议按这个自查）

> 下面这张图是“代码实际执行顺序”，便于你/我逐条对照排查（尤其是同一步里既可能触发 q、又可能触发 Si TMM 的情况）。

```mermaid
flowchart TD
  S([UserSteppingAction: opticalphoton]) --> V[读取 preVol/postVol, isBoundary]

  %% 0) 底面贴合 q：优先级最高（当前实现）
  V --> Q{isBoundary && pre=crystal && post=sc_bottom_gap?}
  Q -- 否 --> H
  Q -- 是 --> Q2{U<q (g_bottom_contact_ratio)?}
  Q2 -- 否 --> H
  Q2 -- 是 --> Q3[直接按 GAGG→Si 查表/常数 p_det]
  Q3 --> Qb{三分支: U>=p_det?}
  Qb -- 反射 --> Qr[反射: 推回 crystal 内侧( +z*push )\n方向=镜面/漫反射混合]
  Qb -- 探测 --> Qd[探测: LC++ , kill, 标记 processed]
  Qb -- IQE损失 --> Qi[LossIQE++ , kill, 标记 processed]
  Qr --> END([return])
  Qd --> END
  Qi --> END

  %% 1) Si 界面 TMM（grease/air）
  H{isBoundary && post=sipin_si && pre∈{optical_grease,sc_gap,sc_bottom_gap}?} -- 否 --> W
  H -- 是 --> T[统计 hitCount++ 与 θ(建议用 preStepPoint 动量)]
  T --> T2{pdetMode==0?}
  T2 -- 是 --> T0[legacy: 首次到达Si计数+kill]
  T2 -- 否 --> Tcap{hitCount > maxInterfaceHits?}
  Tcap -- 是 --> Tk[EscOther++ , kill, 标记 processed]
  Tcap -- 否 --> Ttbl[选择表:\npre=optical_grease→GREASE\nelse→AIR]
  Ttbl --> Tb{三分支: U>=p_det?}
  Tb -- 反射 --> Tr[反射: 推回入射介质侧(+z*push)\n方向=镜面/漫反射混合]
  Tb -- 探测 --> Td[探测: LC++ , kill, 标记 processed]
  Tb -- IQE损失 --> Ti[LossIQE++ , kill, 标记 processed]
  Tr --> END2([继续传播])
  Td --> END2
  Ti --> END2
  Tk --> END2
  T0 --> END2

  %% 2) debug wallModel（analytic_check2）
  W{wallModel!=OFF && isBoundary &&\n( crystal→sc_gap || sc_gap→wrapper )?} -- 否 --> P
  W -- 是 --> W2{命中侧/顶面 && applyHere?}
  W2 -- 否 --> P
  W2 -- 是 --> W3{U < wallReflectivity?}
  W3 -- 反射 --> Wr[按 wallModel 强制反射\n并推回 crystal 内侧]
  W3 -- 吸收 --> Wa[EscPTFE++ , kill]
  Wr --> END3([return])
  Wa --> END3

  %% 3) 侧面贴合 p（概率面片）
  P{p>0 && isBoundary && pre=crystal && post=sc_gap?} -- 否 --> K
  P -- 是 --> P2{命中侧面 && U<p?}
  P2 -- 否 --> K
  P2 -- 是 --> P3{U < R_ptfe(λ)?}
  P3 -- 反射 --> Pr[保持在 sc_gap 内侧( +n*push )\n方向=Lambertian 指向晶体]
  P3 -- 吸收 --> Pa[EscPTFE++ , kill]
  Pr --> END4([return])
  Pa --> END4

  %% 4) kill 渠道归类（未 processed 的）
  K{trackStatus==Kill && !processed?} -- 否 --> DONE([end])
  K -- 是 --> K2[按 preVol 归类:\ncrystal→EscCrystal\nwrapper→EscPTFE\nsc_gap→EscSideAir(当前实现)\nOutOfWorld/其他→EscOther]
  K2 --> DONE
```

### 4.2 晶体出射处理

**边界类型说明**：

| 边界 | 触发条件 | 物理位置 |
|------|----------|----------|
| `crystal → sc_gap` | 侧面、顶面 | 晶体四周和顶部 |
| `crystal → sc_bottom_gap` | 底面（无 grease） | 晶体底部 |
| `crystal → optical_grease` | 底面（有 grease） | 晶体底部 |

#### 4.2.1 侧面/顶面 (crystal → sc_gap)

```
crystal → sc_gap 边界
        │
        ▼
┌─────────────────────────┐
│ 判断出射面 (local z 坐标)│
└─────────────────────────┘
        │
        ├─── 侧面 (|x| ≈ hx 或 |y| ≈ hy)
        │         │
        │         ▼
        │    ┌────────────────┐
        │    │ U < p (贴合)?  │
        │    └────────────────┘
        │         │
        │    ┌────┴────┐
        │    │ YES     │ NO
        │    ▼         ▼
        │  [PTFE反射]  [Geant4 Fresnel]
        │  (见 4.5)    (可能 TIR)
        │
        └─── 顶面 (z ≈ +hz)
                  │
                  ▼
             [Geant4 默认 Fresnel/TIR]
             
说明（与当前代码一致）：
- 顶面是否存在 `top_airgap` 只影响几何与路径长度；
- **当前实现没有“顶面按 p 概率贴合 PTFE”的分支**，顶面一律走 Geant4 默认光学边界。
```

#### 4.2.2 底面（无 grease）(crystal → sc_bottom_gap)

```
crystal → sc_bottom_gap 边界
        │
        ▼
┌────────────────────────────┐
│ U < q (底面贴合 Si)?       │
└────────────────────────────┘
        │
   ┌────┴────┐
   │ YES     │ NO
   ▼         ▼
 [GAGG→Si   [Geant4 Fresnel]
  TMM]      (可能 TIR)
 (见 4.6)   → 进入 sc_bottom_gap
            → 之后见 4.3
```

#### 4.2.3 底面（有 grease）(crystal → optical_grease)

```
crystal → optical_grease 边界
        │
        ▼
┌─────────────────────────────┐
│ Geant4 Fresnel 处理         │
│ (GAGG n≈1.9 → Grease n≈1.46)│
└─────────────────────────────┘
        │
   ┌────┴────┐
   │ 反射    │ 透射
   ▼         ▼
 [返回      [进入 Grease]
  晶体]      → 继续传播
             → 到达 sipin_si 时见 4.4
```

### 4.3 Air→Si TMM 处理 (sc_bottom_gap → sipin_si)

```
sc_bottom_gap → sipin_si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_air → p_det(λ, θ)      │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
```

### 4.4 Grease→Si TMM 处理 (optical_grease → sipin_si)

```
optical_grease → sipin_si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_grease → p_det(λ, θ)   │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
```

### 4.5 PTFE 反射处理（侧面/顶面贴合）

```
PTFE 贴合反射
        │
        ▼
┌─────────────────────────────────┐
│ 获取 PTFE 反射率 R(λ)           │
│ (surf_Hreflex, 默认 97.5%)      │
└─────────────────────────────────┘
        │
        ▼
┌─────────────────────────────────┐
│ U < R ?                         │
└─────────────────────────────────┘
        │
   ┌────┴────┐
   │ YES     │ NO
   ▼         ▼
┌────────┐  ┌────────────┐
│ 反射   │  │ PTFE 吸收  │
│        │  │            │
│ 采样   │  │ kill       │
│ Lamber-│  │ fEscapePTFE│
│ tian   │  │ ++         │
│ 方向   │  └────────────┘
│        │
│ 设置   │
│ 新位置 │
│ 和方向 │
└────────┘
```

### 4.6 GAGG→Si TMM 处理（底面贴合）

```
底面贴合：GAGG → Si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_gagg → p_det(λ, θ)     │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
    
注意：贴合时光子跳过 sc_bottom_gap，
     直接在晶体边界处处理
```

**实现细节（与当前代码一致）**：

当底面贴合（q 分支命中）时，代码会在 `crystal → sc_bottom_gap` 这一步**直接执行 GAGG→Si 的 TMM 三分支**，并且：

- **探测/损失**：直接 kill，并标记 `processedTrackIDs`
- **反射**：**把光子推回晶体内部**（`prePos + (+z)*push`），避免它再经历一次 Air↔GAGG 边界；反射方向使用 `g_si_specular_fraction` 控制的镜面/漫反射混合模型

> 注意：这与“把光子留在 sc_bottom_gap 再让它回晶体”的旧口径不同；当前实现是更严格的“贴合反射直接回晶体”，避免额外的 Air↔GAGG 反射损失。

### 4.7 Si 界面三分支处理（核心）

```
Si 界面三分支
        │
        ▼
┌─────────────────────────────────┐
│ 已知 p_det(λ, θ)                │
│ 生成随机数 U ∈ [0, 1)           │
└─────────────────────────────────┘
        │
        ▼
┌─────────────────────────────────────────────────┐
│                                                 │
│  U < (1 - p_det)         (1-p_det) ≤ U < ...   │
│       │                        │                │
│       ▼                        ▼                │
│   ┌────────┐            ┌───────────────┐       │
│   │ 反射   │            │ U < (1-p_det) │       │
│   │        │            │ + p_det*IQE ? │       │
│   │ Lamber-│            └───────────────┘       │
│   │ tian   │                   │                │
│   │ 漫反射 │              ┌────┴────┐           │
│   │        │              │ YES     │ NO        │
│   │ 回到   │              ▼         ▼           │
│   │ 入射   │         ┌────────┐ ┌──────────┐   │
│   │ 介质   │         │ 探测   │ │ 内部损失 │   │
│   └────────┘         │        │ │          │   │
│                      │ 计数++ │ │ kill     │   │
│                      │ kill   │ │ fLossIQE │   │
│                      └────────┘ │ ++       │   │
│                                 └──────────┘   │
└─────────────────────────────────────────────────┘

概率分布：
├─ 反射:     1 - p_det
├─ 探测:     p_det × IQE
└─ 内部损失: p_det × (1 - IQE)

总计: (1 - p_det) + p_det × IQE + p_det × (1 - IQE) = 1 ✓
```

---

## 5. 几何创建逻辑

### 5.1 有 Grease 时

```
World
├── sipin (ceramics + si)
│   └── sipin_si (顶部)
├── sc_gap (空气容器，在 World 中)
│   ├── optical_grease (底部，与 sipin_si 接触)
│   └── crystal (GAGG 晶体)
└── wrapper (PTFE 壳，开口底部)
```

### 5.2 无 Grease 时

```
World
├── sipin (ceramics + si)
│   └── sipin_si (顶部)
├── sc_gap (空气容器，在 World 中)
│   ├── sc_bottom_gap (底部薄空气层，1μm)  [新增]
│   └── crystal (GAGG 晶体)
└── wrapper (PTFE 壳，开口底部)
```

---

## 6. 代码设计方案

### 6.1 新增/修改的文件

| 文件 | 修改内容 |
|------|----------|
| `config.hh` | 新增参数：`g_bottom_contact_ratio`, `g_sipin_pdet_csv_*`, `g_sipin_iqe`, `g_si_specular_fraction` |
| `SipinPDETable.hh/cc` | 支持加载多个表（air, grease, gagg） |
| `SiPINLCDetectorConstruction.cc` | 创建 `sc_bottom_gap` 层（无 grease 时） |
| `SiPINLCSteppingAction.cc` | 重构边界处理逻辑，分离反射方向和推送方向 |
| `SiPINLCEventAction.hh/cc` | 新增 `fLossIQE` 统计计数器 |
| `SiPINLCRunStats.hh/cc` | 新增 IQE 损失的 Accumulable |
| `MyMaterials.cc` | 移除 Si 的 RINDEX（让 TMM 完全控制） |
| `SiPINLCParameterMessenger.cc` | 新增宏命令：`/SiPINLC/sipin/bottomContactRatio`, `/SiPINLC/sipin/iqe`, `/SiPINLC/sipin/specularFraction` |

### 6.2 代码复用设计

```cpp
// === 可复用的辅助函数 ===

namespace OpticalBoundary {

// ===== 常量 =====
constexpr G4double kMinLayerThickness = 1.0 * um;
constexpr G4double kPushDistance = 0.1 * kMinLayerThickness;  // 100nm

// ===== 晶体面识别 =====
enum class CrystalFace { SIDE_X, SIDE_Y, TOP, BOTTOM, NONE };
CrystalFace IdentifyCrystalFace(const G4ThreeVector& localPos, 
                                 G4double hx, G4double hy, G4double hz);

// 获取出射面的外法向量（指向晶体外部）
G4ThreeVector GetOutwardNormal(CrystalFace face, const G4ThreeVector& localPos);

// ===== 反射方向采样 =====
// 镜面反射
G4ThreeVector SpecularReflection(const G4ThreeVector& incidentDir,
                                  const G4ThreeVector& surfaceNormal);

// Lambertian 漫反射
G4ThreeVector SampleLambertianHemisphere(const G4ThreeVector& axisUnit);

// 混合反射（镜面 + 漫反射）
G4ThreeVector MixedReflection(const G4ThreeVector& incidentDir,
                               const G4ThreeVector& surfaceNormal,
                               G4double specularFraction);

// ===== 位置计算 =====
// 计算安全的目标位置（在目标体积内侧）
G4ThreeVector CalcTargetPosition(const G4ThreeVector& boundaryPos,
                                  const G4ThreeVector& inwardNormal);

// ===== 边界处理 =====
// PTFE 反射处理（侧面贴合时）
bool HandlePTFEContact(G4Track* track, 
                       const G4ThreeVector& inwardNormal,  // 指向晶体内侧
                       const G4ThreeVector& targetPos,     // 晶体内侧位置
                       G4double ptfeReflectivity,
                       G4int& escapePTFECounter);

// Si 界面三分支处理
bool HandleSiInterface(G4Track* track,
                       const G4ThreeVector& incidentDir,   // 入射方向（步前点）
                       const G4ThreeVector& surfaceNormal, // 指向入射介质
                       const G4ThreeVector& targetPos,     // 反射目标位置
                       G4double pdet,
                       G4double iqe,
                       G4double specularFraction,
                       G4int& lightCollectionCounter,
                       G4int& lossIQECounter,
                       std::set<G4int>& processedTrackIDs);

} // namespace OpticalBoundary
```

### 6.3 SteppingAction 主逻辑伪代码

```cpp
void SiPINLCSteppingAction::UserSteppingAction(const G4Step* step)
{
    // ... 现有的光子生成统计、路程累加 ...
    
    if (!IsOpticalPhoton(track)) return;
    
    const auto preVol = GetVolumeName(preStepPoint);
    const auto postVol = GetVolumeName(postStepPoint);
    const G4bool isBoundary = (postStepPoint->GetStepStatus() == fGeomBoundary);
    
    // 【重要】用步前点动量计算入射方向，避免使用被边界过程修改后的动量
    const G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
    const G4ThreeVector prePos = preStepPoint->GetPosition();
    const G4ThreeVector postPos = postStepPoint->GetPosition();
    
    // ======================================================
    // 1. 晶体侧面/顶面出射 (crystal → sc_gap)
    // ======================================================
    if (isBoundary && preVol == gN_sc_crystal && postVol == "sc_gap")
    {
        auto face = IdentifyCrystalFace(localPos, hx, hy, hz);
        
        // --- 侧面 ---
        if (face == SIDE_X || face == SIDE_Y)
        {
            if (G4UniformRand() < g_side_contact_ratio)
            {
                // 贴合：直接与 PTFE 交互
                G4ThreeVector outwardNormal = GetOutwardNormal(face, localPos);
                G4ThreeVector inwardNormal = -outwardNormal;  // 指向晶体内侧
                
                // 反射后放回晶体内侧（不经过空气层！）
                G4ThreeVector targetPos = CalcTargetPosition(prePos, inwardNormal);
                
                HandlePTFEContact(track, inwardNormal, targetPos,
                                  GetPTFEReflectivity(energy), fEscapePTFE);
                return;
            }
            // 不贴合：Geant4 Fresnel（已完成，不干预）
            // 光子会进入 sc_gap，之后撞到 PTFE 内壁（已有 SkinSurface）
        }
        // --- 顶面 ---
        else if (face == TOP)
        {
            // 有顶部空气层：按 Geant4 默认处理（Fresnel 到空气层）
            // 不做任何干预
        }
        // 注意：底面不会触发 crystal → sc_gap
    }
    
    // ======================================================
    // 2. 晶体底面出射（无 grease）(crystal → sc_bottom_gap)
    // ======================================================
    if (isBoundary && preVol == gN_sc_crystal && postVol == "sc_bottom_gap")
    {
        if (G4UniformRand() < g_bottom_contact_ratio)
        {
            // 贴合 Si：直接使用 GAGG→Si TMM
            G4double wavelength = GetWavelength(track);
            // 用入射方向（步前点）计算 θ
            G4ThreeVector siNormal(0, 0, +1);  // Si 表面法向，指向晶体
            G4double cosTheta = std::abs(incidentDir.dot(siNormal));
            G4double thetaDeg = std::acos(cosTheta) * 180.0 / CLHEP::pi;
            
            G4double pdet = table_gagg.GetPdet(wavelength / nm, thetaDeg);
            
            // 【关键】贴合反射直接回晶体内侧，不经过空气层！
            G4ThreeVector targetPos = CalcTargetPosition(prePos, siNormal);
            
            HandleSiInterface(track, incidentDir, siNormal, targetPos,
                              pdet, g_sipin_iqe, g_si_specular_fraction,
                              fLightCollection, fLossIQE, processedTrackIDs);
            return;
        }
        // 不贴合：Geant4 Fresnel（可能 TIR）
        // 透射后进入 sc_bottom_gap，之后在 4 中处理
    }
    
    // ======================================================
    // 3. 晶体底面出射（有 grease）(crystal → optical_grease)
    // ======================================================
    // Geant4 Fresnel 自动处理，不干预
    // 之后光子会在 grease → Si 边界触发处理（见 4）
    
    // ======================================================
    // 4. 进入 Si 界面 (任何介质 → sipin_si)
    // ======================================================
    if (isBoundary && postVol == gN_sipin_si)
    {
        G4double wavelength = GetWavelength(track);
        G4ThreeVector siNormal(0, 0, +1);  // 指向入射介质
        G4double cosTheta = std::abs(incidentDir.dot(siNormal));
        G4double thetaDeg = std::acos(cosTheta) * 180.0 / CLHEP::pi;
        
        G4double pdet = 0.0;
        if (preVol == "optical_grease")
        {
            pdet = table_grease.GetPdet(wavelength / nm, thetaDeg);
        }
        else if (preVol == "sc_bottom_gap" || preVol == "sc_gap")
        {
            pdet = table_air.GetPdet(wavelength / nm, thetaDeg);
        }
        else
        {
            pdet = table_air.GetPdet(wavelength / nm, thetaDeg);  // fallback
        }
        
        // 反射后放回入射介质内侧
        G4ThreeVector targetPos = CalcTargetPosition(prePos, siNormal);
        
        HandleSiInterface(track, incidentDir, siNormal, targetPos,
                          pdet, g_sipin_iqe, g_si_specular_fraction,
                          fLightCollection, fLossIQE, processedTrackIDs);
        return;
    }
    
    // ======================================================
    // 5. 逃逸/损失统计（光子被 kill 时）
    // ======================================================
    // ... 现有逻辑 ...
}
```

### 6.4 辅助函数实现

**关键设计原则**（根据评审反馈）：

1. **反射方向 vs 推送方向 必须分开**
   - `a_return`：决定反射后光子的方向（用于镜面/漫反射）
   - `n_push`：只负责把位置推入目标体积（避免卡边界）

2. **push 距离必须远小于最薄层**
   - 最薄层 = 1μm（side_airgap / bottom_airgap）
   - push ≤ 0.1×最薄层 = 100nm

3. **贴合反射必须直接回到晶体内侧**
   - 不能让光子经历额外的 Air↔GAGG 界面（会多损失 ~10%）

4. **Si 反射默认用镜面反射**
   - 可调参数 `g_si_specular_fraction` 控制镜面/漫反射比例

5. **入射角 θ 用步前点动量计算**
   - 避免使用被边界过程修改后的动量

```cpp
// ===== 常量 =====
const G4double kMinLayerThickness = 1.0 * um;  // 最薄层厚度
const G4double kPushDistance = 0.1 * kMinLayerThickness;  // = 100nm

// ===== 反射方向采样 =====

// 镜面反射
G4ThreeVector SpecularReflection(const G4ThreeVector& incidentDir,
                                  const G4ThreeVector& surfaceNormal)
{
    // n 应该指向入射侧
    return incidentDir - 2.0 * incidentDir.dot(surfaceNormal) * surfaceNormal;
}

// 混合反射（镜面 + 漫反射）
G4ThreeVector MixedReflection(const G4ThreeVector& incidentDir,
                               const G4ThreeVector& surfaceNormal,
                               G4double specularFraction)
{
    if (G4UniformRand() < specularFraction)
    {
        return SpecularReflection(incidentDir, surfaceNormal);
    }
    else
    {
        return SampleLambertianHemisphere(surfaceNormal);
    }
}

// ===== Si 界面三分支处理 =====
// 参数说明：
//   incidentDir: 入射方向（用步前点动量！）
//   surfaceNormal: 指向入射介质的法向量
//   targetPos: 反射后光子应该放置的位置（晶体内侧或入射介质内侧）
bool HandleSiInterface(G4Track* track,
                       const G4ThreeVector& incidentDir,
                       const G4ThreeVector& surfaceNormal,
                       const G4ThreeVector& targetPos,
                       G4double pdet,
                       G4double iqe,
                       G4double specularFrac,
                       G4int& lightCount,
                       G4int& lossCount,
                       std::set<G4int>& processed)
{
    const G4int trackID = track->GetTrackID();
    const G4double U = G4UniformRand();
    
    // 概率边界
    const G4double P_reflect = 1.0 - pdet;
    const G4double P_detect = pdet * iqe;
    
    if (U < P_reflect)
    {
        // === 反射 ===
        // 用入射方向（步前点）计算反射方向
        G4ThreeVector newDir = MixedReflection(incidentDir, surfaceNormal, specularFrac);
        
        // 把光子放到目标位置（由调用者指定，确保在正确的体积内）
        track->SetPosition(targetPos);
        track->SetMomentumDirection(newDir.unit());
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(targetPos);
        return true;
    }
    else if (U < P_reflect + P_detect)
    {
        // === 探测 ===
        lightCount++;
        processed.insert(trackID);
        track->SetTrackStatus(fStopAndKill);
        // 填充直方图（波长、位置等）
        return true;
    }
    else
    {
        // === 内部损失 ===
        lossCount++;
        track->SetTrackStatus(fStopAndKill);
        return true;
    }
}

// ===== PTFE 贴合反射处理 =====
// PTFE 用漫反射（合理，因为 PTFE 是粗糙的漫反射体）
bool HandlePTFEContact(G4Track* track,
                       const G4ThreeVector& surfaceNormal,  // 指向晶体内侧
                       const G4ThreeVector& targetPos,      // 晶体内侧位置
                       G4double reflectivity,
                       G4int& absorbCount)
{
    if (G4UniformRand() < reflectivity)
    {
        // 漫反射回晶体
        G4ThreeVector newDir = SampleLambertianHemisphere(surfaceNormal);
        
        track->SetPosition(targetPos);
        track->SetMomentumDirection(newDir.unit());
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(targetPos);
        return true;
    }
    else
    {
        // PTFE 吸收
        absorbCount++;
        track->SetTrackStatus(fStopAndKill);
        return true;
    }
}

// ===== 计算目标位置 =====
// 根据当前位置和目标体积，计算一个安全的放置位置
G4ThreeVector CalcTargetPosition(const G4ThreeVector& boundaryPos,
                                  const G4ThreeVector& inwardNormal)
{
    // 沿 inwardNormal 方向推入目标体积
    return boundaryPos + kPushDistance * inwardNormal.unit();
}
```

---

## 7. 验证实验设计

### 7.1 实验 A：正入射单光子直达（最简单）

**设置**：
- 单个 530nm 光子，从晶体中心向下（-z）发射
- 侧面/顶面反射率 = 100%（或使用完美镜面边界）
- 无 grease，底面贴合概率 q = 1

**几何简化**：光子直接打到 Si，无侧面/顶面逃逸

```
理论预期：
  p_det(GAGG→Si, 530nm, 0°) = 0.8994
  
  探测概率 = p_det × IQE = 0.8994 × 0.9739 = 0.8759
  反射概率 = 1 - p_det = 0.1006
  损失概率 = p_det × (1-IQE) = 0.8994 × 0.0261 = 0.0235

验证方法：
  发射 N = 10000 光子
  预期：fLightCollection ≈ 8759 ± 统计误差
        fLossIQE ≈ 235 ± 统计误差
```

### 7.2 实验 B：100% 反射测试（p_det = 0）

**设置**：
- 使用一个特殊的 CSV 表，所有 p_det = 0
- 或者设置 `g_sipin_pdet_mode = 1`, `g_sipin_pdet_const = 0`

**预期**：
- 所有光子都应该反射
- `fLightCollection = 0`
- 光子会一直反射直到被其他渠道吸收（PTFE、晶体自吸收）

**验证点**：
- 确认没有光子被误计数
- 观察光子最终去向（应该是 PTFE 吸收或晶体自吸收）

### 7.3 实验 C：100% 探测测试（p_det = 1, IQE = 1）

**设置**：
- `g_sipin_pdet_mode = 1`, `g_sipin_pdet_const = 1.0`
- `g_sipin_iqe = 1.0`

**预期**：
- 所有到达 Si 界面的光子都被探测
- `fLossIQE = 0`

**验证点**：
- 光收集效率 = (到达 Si 的光子数) / (产生的光子数)

### 7.4 实验 D：贴合概率 q 的线性响应

**设置**：
- 无 grease
- 扫描 q = 0, 0.25, 0.5, 0.75, 1.0
- 其他参数固定

**预期行为**：

| q | 底面处理 | 预期效应 |
|---|----------|----------|
| 0 | 100% Fresnel（GAGG→Air） | TIR 占主导，底面逃逸少 |
| 1 | 100% 贴合（GAGG→Si） | 无 TIR，但 p_det(GAGG) < p_det(Air) |

```
定性预期：
  q=0 时：大量光子 TIR 回晶体，最终从侧面/顶面逃逸或被 PTFE 吸收
  q=1 时：所有光子直接打到 Si，使用 GAGG→Si TMM 表

注意：q=0 不一定比 q=1 效率低！
      TIR 会让光子有更多机会从其他角度再次尝试
```

### 7.5 实验 E：Grease vs No-Grease 对比

**设置对比**：

| 场景 | 参数 |
|------|------|
| 有 Grease | g_grease_thickness = 0.1mm |
| 无 Grease, q=0 | g_grease_thickness = 0, q = 0 |
| 无 Grease, q=1 | g_grease_thickness = 0, q = 1 |

**预期**：
```
有 Grease：
  底面 Fresnel（GAGG→Grease）+ Grease→Si TMM
  p_det(Grease→Si) = 0.9481 @ 530nm,0°

无 Grease, q=1：
  直接 GAGG→Si TMM
  p_det(GAGG→Si) = 0.8994 @ 530nm,0°
  
理论上 Grease 的 p_det 更高（AR 涂层匹配更好）
```

### 7.6 实验 F：守恒性检查

**设置**：任意典型配置

**验证**：
```
fPhotonGenerated = fLightCollection 
                 + fLossIQE 
                 + fEscapePTFE 
                 + fEscapeAbsorbed (晶体自吸收)
                 + fEscapeSideAir 
                 + fEscapeOther
```

**实现**：在 `EndOfRunAction` 中打印并检查这个等式

### 7.7 实验 G：入射角分布验证

**设置**：
- 晶体中心各向同性发射光子
- 记录到达 Si 的光子入射角分布

**验证**：
- 直方图 `gID_H1_sipin_theta` 应该合理分布
- 大角度光子应该更少（TIR + 几何因素）

### 7.8 实验 H：镜面 vs 漫反射对比

**设置**：
- `g_si_specular_fraction = 1.0`（纯镜面）
- `g_si_specular_fraction = 0.0`（纯漫反射）

**预期差异**：
- 漫反射会使反射光子角度分布更均匀
- 可能影响多次反射后的收集效率

---

### 7.9 实验参数简化（便于验证）

为了让验证实验更容易解析计算，建议使用以下简化参数：

```cpp
// === 简化晶体材料（消除自吸收干扰） ===
// 将晶体吸收长度设为正常值的 100 倍
// 例如：GAGG_Ce_Mg(20000, 1, -1) → GAGG_Ce_Mg(20000, 100, -1)
// 或者直接用 absLength = 1000mm

// === 简化侧面/顶面（减少逃逸渠道） ===
g_side_contact_ratio = 1.0      // 100% 贴合
g_top_airgap_thickness = 0.0    // 无顶部空气层（或设为 1μm）
// PTFE 反射率保持 97.5%

// === 简化 Si 界面 ===
g_si_specular_fraction = 1.0    // 纯镜面反射（更可预测）
```

### 7.10 两阶段验证流程

**阶段 1：快速冒烟测试（N = 100 光子）**

目的：检查代码逻辑是否大致正确

```
运行时间：< 1 秒
检查点：
  ✓ 程序不崩溃
  ✓ 没有 GeomNav 警告
  ✓ 守恒检查通过（fPhotonGenerated = Σ各渠道）
  ✓ fLightCollection > 0（有光子被探测）
  ✓ 各统计量在合理范围内
```

如果阶段 1 失败，立即 debug，不要浪费时间跑大量光子。

**阶段 2：精确统计验证（N = 100000 光子）**

目的：精确对比仿真结果与理论值

```
运行时间：~分钟级
统计误差：~0.3%（1/√N）
可以区分：5% 以上的系统偏差
```

### 7.11 验证实验优先级（更新）

| 优先级 | 实验 | 阶段1检查点 | 阶段2验证 |
|--------|------|------------|-----------|
| **P0** | F 守恒 | 等式成立 | 完全相等 |
| **P0** | A 正入射 | LC > 80% | 87.6 ± 0.3% |
| **P1** | B p_det=0 | LC = 0 | LC = 0 |
| **P1** | C p_det=1 | LossIQE = 0 | LossIQE = 0 |
| **P2** | D q扫描 | 趋势合理 | 定量曲线 |

### 7.12 快速验证 Mac 脚本示例

```mac
# verify_quick.mac - 阶段1快速验证

# 简化材料（无自吸收）
# 注：需要在 config.hh 中设置或通过宏命令

# 简化几何
/SiPINLC/geometry/greaseThickness 0 mm
/SiPINLC/sipin/bottomContactRatio 1.0
/SiPINLC/sipin/iqe 0.9739
/SiPINLC/sipin/specularFraction 1.0

# 调试模式：发射单色光子
/SiPINLC/source/debugOpticalPhoton true

# 只跑 100 个光子
/run/beamOn 100
```

```mac
# verify_precise.mac - 阶段2精确验证

# 同上设置...

# 跑 100000 个光子
/run/beamOn 100000
```

### 7.13 预期结果速查表

**实验 A（正入射，q=1，无自吸收）**

| 光子数 N | fLightCollection | fLossIQE | 反射后重入 |
|----------|------------------|----------|-----------|
| 100 | ~88 ± 9 | ~2 ± 2 | ~10 |
| 10000 | ~8759 ± 93 | ~235 ± 15 | ~1006 |
| 100000 | ~87590 ± 294 | ~2350 ± 48 | ~10060 |

**理论值**：
- 探测概率 = 0.8994 × 0.9739 = 87.59%
- IQE损失 = 0.8994 × 0.0261 = 2.35%
- 反射概率 = 1 - 0.8994 = 10.06%

注：反射后光子会再次尝试，所以实际 LC 会略高于单次概率。
    需要考虑多次反射的几何级数。

---

## 8. 附录：当前代码中侧面贴合的处理方式

当前实现（保留作为参考）：

1. 检测 `crystal → sc_gap` 边界
2. 判断是否在侧面（通过 local 坐标）
3. 以概率 p 贴合：
   - 获取 PTFE 反射率 R(λ)
   - U < R：Lambertian 反射
   - U ≥ R：PTFE 吸收
4. 以概率 1-p：Geant4 Fresnel

**关键技巧**：
- 反射时，光子保持在 `sc_gap` 侧（post 位置）
- 方向设为指向晶体
- 这样下一步光子会自然重新进入晶体
- 避免了"传送回晶体"导致的 Navigator 警告

---

## 9. 设计决策与注意事项（评审反馈总结）

### 9.1 必须遵守的原则

| # | 原则 | 原因 |
|---|------|------|
| 1 | **反射方向 vs 推送方向 必须分开** | 混用会导致光子被推到错误的体积 |
| 2 | **push ≤ 100nm**（0.1×最薄层） | 避免穿越 1μm 薄空气层 |
| 3 | **贴合反射直接回晶体内侧** | 避免额外经历 Air↔GAGG 界面损失 ~10% |
| 4 | **θ 用步前点动量计算** | 避免使用被边界过程修改后的动量 |
| 5 | **Si 反射默认用镜面** | 平面硅表面更接近镜面；粗糙效应后加 |

### 9.6 当前实现与文档仍存在的“待对齐点”（建议你优先帮我一起核查）

1. **入射角 θ 的统计口径**  
   - 文档口径：θ 用 `preStepPoint->GetMomentumDirection()`（入射前方向）。  
   - 当前代码：在“命中 Si 界面时的统计”处使用了 `aTrack->GetMomentumDirection()`（可能已被边界过程/我们改向影响）。  
   - 影响：`Mean_IncidenceAngle_deg` 与直方图 `IncidenceAngle` 可能偏差。

2. **sc_gap 中的“顶面逃逸 vs 侧面逃逸”**  
   - 文档口径：应区分 `Escaped_TopAir` 与 `Escaped_SideAir`。  
   - 当前代码：`preVol==sc_gap` 被 kill 时**统一记为 `Escaped_SideAir`**（尚未实现 top/side 精确判别）。

3. **maxInterfaceHits 的统计归类**  
   - 当前代码：超过 `g_sipin_max_interface_hits` 的光子 kill 并计入 `Escaped_Other`。  
   - 如果你希望把它单独成一个通道（如 `Escape_Other_MaxHits`），需要再加一个计数器与 CSV 列。

4. **debug wallModel 的面判别容差/坐标系**  
   - 文档（早期口径）强调用局部坐标与很小 tol；  
   - 当前代码：wallModel 用“估计晶体中心的全局坐标”+ `tol≈10µm`。这可能让 wallModel 在边缘点上误判面类型（只影响 analytic_check2/debug）。

### 9.2 p_det 物理含义（必须明确）

```
p_det = 1 - R（TMM 计算的功率反射率）
      = 光子进入 Si 被吸收的概率

探测概率 = p_det × IQE
         = 0.96 × 0.9739 ≈ 0.94（Air@530nm正入射）

三分支：
  反射:     1 - p_det
  探测:     p_det × IQE
  内部损失: p_det × (1 - IQE)
```

### 9.3 贴合反射的正确处理

**错误做法**（会多损失 ~10%）：
```
光子在 crystal→sc_bottom_gap 边界贴合反射
  → 光子被放到 sc_bottom_gap 中
  → 下一步 sc_bottom_gap→crystal（Geant4 Fresnel）
  → 额外损失 ~10%（GAGG n≈1.9 vs Air n=1）
```

**正确做法**：
```
光子在 crystal→sc_bottom_gap 边界贴合反射
  → 光子直接被放到 crystal 内侧
  → 不经过 Air↔GAGG 界面
  → 无额外损失
```

### 9.4 PTFE 内壁已有光学表面

在 `SiPINLCDetectorConstruction.cc` 中：
```cpp
new G4LogicalSkinSurface("WrapperGapSurface", l_wrapper, surf_Hreflex);
```

所以"不贴合"路径的光子进入空气层后，撞到 PTFE 内壁会正确按照 PTFE 反射率处理。

### 9.5 顶面空气层处理

- **有顶部空气层**（`g_top_airgap_thickness > 0`）：按 Geant4 默认光学过程处理
- **无顶部空气层**：暂不实现（几何上保留极薄空气层 ≥ 1μm）

---

## 10. 场景 C 理论分析（analytic_check2）

### 10.1 场景设置

| 参数 | 值 | 说明 |
|------|-----|------|
| wallModel | 2 (朗伯) | 壁面强制朗伯反射 |
| wallReflectivity | 0.975 | PTFE 反射率 |
| pdetMode | 0 | 透射到 Si 即探测 |
| absorptionScale | 100 | 禁用晶体自吸收 |
| greaseThickness | 0 (air) / 0.1mm (grease) | 底面介质 |

### 10.2 关键发现：朗伯 vs 镜面反射

| 场景 | 反射类型 | R | 探测率 | 说明 |
|------|----------|---|--------|------|
| C_air | 朗伯 | 0.975 | **78.4%** | 模拟结果 |
| C_air | 镜面 | 0.975 | **15.1%** | 镜面导致 TIR 捕获 |
| C_air | 朗伯 | 1.0 | **100%** | 完美反射：所有光子最终透射 |
| C_grease | 朗伯 | 0.975 | **83.8%** | Grease 折射率匹配 |

**关键发现**：
1. **朗伯反射比镜面反射探测率高 5 倍**：朗伯反射每次随机化角度，增加透射机会
2. **R=1.0 时 100% 探测**：光子最终总能找到有利角度透射
3. **Grease 效果更好**：折射率匹配减少 TIR

### 10.3 修正后的理论公式

**简化理论（不正确）**：

$$\eta_{simple} = \frac{p \cdot s}{p \cdot s + (1-R)(1-p \cdot s)}$$

- 假设每次底面入射是独立的朗伯分布
- 没有考虑 TIR 后再次尝试的累积效应
- 预测 η = 74.0%

**修正理论（马尔可夫模型）**：

光子状态转移：
- 晶体 → 底面透射(探测): `p × s`
- 晶体 → 底面TIR(回晶体): `p × (1-s)`
- 晶体 → 壁面反射(回晶体): `(1-p) × R`
- 晶体 → 壁面吸收: `(1-p) × (1-R)`

$$\eta_{corrected} = \frac{p \cdot s}{1 - p(1-s) - (1-p)R}$$

**参数**：
- p = 0.24 (底面面积比)
- s = sin²(θc) = (1/1.9)² = 0.277 (单次朗伯透射率)
- R = 0.975 (壁面反射率)

**结果对比**：
| 理论 | 公式 | 预期 η |
|------|------|--------|
| 简化理论 | p·s / (p·s + (1-R)(1-p·s)) | 74.0% |
| **修正理论** | p·s / (1 - p(1-s) - (1-p)R) | **77.8%** |
| 模拟结果 | - | **78.4%** |

**匹配度：99.2%**

### 10.4 代码逻辑验证

场景 C_air (pdetMode=0, wallModel=2) 的光子生命周期：

```
1. 光子在晶体中心产生，随机方向

2. 到达 crystal → sc_gap 边界（侧面/顶面）
   └── wallModel 拦截 → 朗伯反射 (R=0.975) 回晶体

3. 到达 crystal → sc_bottom_gap 边界（底面）
   └── Geant4 Fresnel 自动处理：
       ├── 入射角 < θc (31.8°) → 透射到 sc_bottom_gap
       └── 入射角 > θc → TIR 反射回 crystal

4. 透射后 sc_bottom_gap → sipin_si
   └── pdetMode=0：直接探测并 kill (100% 探测)
```

**验证结论**：
- 代码逻辑正确
- 理论需要使用马尔可夫模型而非简化公式
- 模拟结果与修正理论吻合

---

*文档创建时间: 2024-12-27*
*文档更新时间: 2024-12-28（添加场景 C 理论分析）*
*对应代码版本: 已验证*


> 本文档详细描述闪烁体光收集模拟中所有光学边界的处理逻辑。

---

## 1. 几何结构概览

```
                    z ↑
                      │
    ┌─────────────────┴─────────────────┐
    │         PTFE wrapper (顶面)        │
    ├───────────────────────────────────┤
    │           top_airgap              │  ← 顶部空气层 (默认 100μm，按 Geant4 默认处理)
    ├───┬───────────────────────────┬───┤
    │   │                           │   │
    │ P │                           │ P │  ← side_airgap (默认 1μm)
    │ T │       GAGG 晶体           │ T │
    │ F │                           │ F │
    │ E │                           │ E │
    │   │                           │   │
    ├───┴───────────────────────────┴───┤
    │      sc_bottom_gap (无grease时)   │  ← 底部空气层 (默认 1μm)
    │      或 optical_grease (有grease) │  ← 光学耦合剂层
    └───────────────────────────────────┘
    ┌───────────────────────────────────┐
    │            sipin_si               │  ← SiPIN 探测器
    └───────────────────────────────────┘
```

---

## 2. 边界类型分类

| 边界 | 位置 | 处理方式 |
|------|------|----------|
| **A** | 晶体侧面 → sc_gap | 概率贴合法 (p) + PTFE 反射 |
| **B** | 晶体顶面 → sc_gap | 视 top_airgap_thickness 而定 |
| **C** | 晶体底面 → sc_bottom_gap | 概率贴合法 (q) + TMM (无 grease) |
| **D** | 晶体底面 → optical_grease | Fresnel (有 grease) |
| **E** | sc_bottom_gap → sipin_si | TMM table_air |
| **F** | optical_grease → sipin_si | TMM table_grease |

### 2.1 代码-文档对照速查（当前实现）

| 文档边界 | 代码触发条件（`SiPINLCSteppingAction.cc`） | 备注 |
|---|---|---|
| A | `isBoundary && pre=crystal && post=sc_gap` 且 `isSide && U<p` | 贴合面片：反射留在 `sc_gap` 侧，方向指向晶体 |
| B | `isBoundary && pre=crystal && post=sc_gap` 且 **命中顶面** | **当前实现：顶面不做 p 贴合，始终 Geant4 Fresnel/TIR** |
| C | `isBoundary && pre=crystal && post=sc_bottom_gap` 且 `U<q` | 贴合：直接执行 **GAGG→Si** 三分支并 push 回晶体 |
| D | `isBoundary && pre=crystal && post=optical_grease` | **当前实现：不拦截**，交给 Geant4 Fresnel |
| E | `isBoundary && post=sipin_si && pre=sc_bottom_gap` | **当前实现：table_air**（q 已在 C 处处理） |
| F | `isBoundary && post=sipin_si && pre=optical_grease` | table_grease |

---

## 3. 配置参数

```cpp
// === 贴合概率 ===
g_side_contact_ratio    // p: 侧面贴合 PTFE 的概率 [0, 1]
g_bottom_contact_ratio  // q: 底面贴合 Si 的概率（无 grease 时）[0, 1]  [新增]

// === 空气层厚度 ===
g_top_airgap_thickness     // 顶部空气层，默认 100μm（>0 时按 Geant4 默认光学过程处理）
g_gap_thickness            // 侧面空气层，默认 1μm
g_bottom_airgap_thickness  // 底部空气层（无 grease 时），默认 1μm

// === Grease ===
g_grease_thickness      // > 10μm 时创建 grease 层

// === TMM 表路径 ===
g_sipin_pdet_csv_air    // Air → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_grease // Grease → Si 的 p_det(λ, θ) 表
g_sipin_pdet_csv_gagg   // GAGG → Si 的 p_det(λ, θ) 表（底面贴合时）

// === IQE ===
g_sipin_iqe             // 内部量子效率，默认 0.9739

// === Si 反射模型 ===
g_si_specular_fraction  // 镜面反射占比 [0,1]，默认 1.0（纯镜面），0=纯漫反射
```

---

## 3.1 p_det 物理含义（重要！）

**TMM 计算的 p_det = 1 - R**，其中 R 是功率反射率。

| 符号 | 含义 | 范围 |
|------|------|------|
| p_det | 光子进入 Si 的概率（=吸收率 A） | 0~1 |
| IQE | 内部量子效率（载流子收集效率） | 0.9739 |
| **探测概率** | = p_det × IQE | 0~1 |

**三分支概率分配**：
- 反射：`1 - p_det`
- 探测：`p_det × IQE`
- 内部损失：`p_det × (1 - IQE)`

---

## 4. 详细流程图

### 4.1 主流程：光子边界处理

```
光子到达几何边界
        │
        ▼
┌───────────────────────────────────────┐
│ 判断边界类型 (preVolume → postVolume) │
└───────────────────────────────────────┘
        │
        ├─── crystal → sc_gap ─────────► [流程 4.2.1: 侧面/顶面]
        │
        ├─── crystal → sc_bottom_gap ──► [流程 4.2.2: 底面(无grease)]
        │
        ├─── crystal → optical_grease ─► [流程 4.2.3: 底面(有grease)]
        │
        ├─── sc_bottom_gap → sipin_si ─► [流程 4.3: Air→Si TMM]
        │
        ├─── optical_grease → sipin_si ► [流程 4.4: Grease→Si TMM]
        │
        └─── 其他边界 ─────────────────► Geant4 默认处理
```

### 4.1.1 **实现版本（as-built）**：`SiPINLCSteppingAction.cc` 的真实执行顺序（强烈建议按这个自查）

> 下面这张图是“代码实际执行顺序”，便于你/我逐条对照排查（尤其是同一步里既可能触发 q、又可能触发 Si TMM 的情况）。

```mermaid
flowchart TD
  S([UserSteppingAction: opticalphoton]) --> V[读取 preVol/postVol, isBoundary]

  %% 0) 底面贴合 q：优先级最高（当前实现）
  V --> Q{isBoundary && pre=crystal && post=sc_bottom_gap?}
  Q -- 否 --> H
  Q -- 是 --> Q2{U<q (g_bottom_contact_ratio)?}
  Q2 -- 否 --> H
  Q2 -- 是 --> Q3[直接按 GAGG→Si 查表/常数 p_det]
  Q3 --> Qb{三分支: U>=p_det?}
  Qb -- 反射 --> Qr[反射: 推回 crystal 内侧( +z*push )\n方向=镜面/漫反射混合]
  Qb -- 探测 --> Qd[探测: LC++ , kill, 标记 processed]
  Qb -- IQE损失 --> Qi[LossIQE++ , kill, 标记 processed]
  Qr --> END([return])
  Qd --> END
  Qi --> END

  %% 1) Si 界面 TMM（grease/air）
  H{isBoundary && post=sipin_si && pre∈{optical_grease,sc_gap,sc_bottom_gap}?} -- 否 --> W
  H -- 是 --> T[统计 hitCount++ 与 θ(建议用 preStepPoint 动量)]
  T --> T2{pdetMode==0?}
  T2 -- 是 --> T0[legacy: 首次到达Si计数+kill]
  T2 -- 否 --> Tcap{hitCount > maxInterfaceHits?}
  Tcap -- 是 --> Tk[EscOther++ , kill, 标记 processed]
  Tcap -- 否 --> Ttbl[选择表:\npre=optical_grease→GREASE\nelse→AIR]
  Ttbl --> Tb{三分支: U>=p_det?}
  Tb -- 反射 --> Tr[反射: 推回入射介质侧(+z*push)\n方向=镜面/漫反射混合]
  Tb -- 探测 --> Td[探测: LC++ , kill, 标记 processed]
  Tb -- IQE损失 --> Ti[LossIQE++ , kill, 标记 processed]
  Tr --> END2([继续传播])
  Td --> END2
  Ti --> END2
  Tk --> END2
  T0 --> END2

  %% 2) debug wallModel（analytic_check2）
  W{wallModel!=OFF && isBoundary &&\n( crystal→sc_gap || sc_gap→wrapper )?} -- 否 --> P
  W -- 是 --> W2{命中侧/顶面 && applyHere?}
  W2 -- 否 --> P
  W2 -- 是 --> W3{U < wallReflectivity?}
  W3 -- 反射 --> Wr[按 wallModel 强制反射\n并推回 crystal 内侧]
  W3 -- 吸收 --> Wa[EscPTFE++ , kill]
  Wr --> END3([return])
  Wa --> END3

  %% 3) 侧面贴合 p（概率面片）
  P{p>0 && isBoundary && pre=crystal && post=sc_gap?} -- 否 --> K
  P -- 是 --> P2{命中侧面 && U<p?}
  P2 -- 否 --> K
  P2 -- 是 --> P3{U < R_ptfe(λ)?}
  P3 -- 反射 --> Pr[保持在 sc_gap 内侧( +n*push )\n方向=Lambertian 指向晶体]
  P3 -- 吸收 --> Pa[EscPTFE++ , kill]
  Pr --> END4([return])
  Pa --> END4

  %% 4) kill 渠道归类（未 processed 的）
  K{trackStatus==Kill && !processed?} -- 否 --> DONE([end])
  K -- 是 --> K2[按 preVol 归类:\ncrystal→EscCrystal\nwrapper→EscPTFE\nsc_gap→EscSideAir(当前实现)\nOutOfWorld/其他→EscOther]
  K2 --> DONE
```

### 4.2 晶体出射处理

**边界类型说明**：

| 边界 | 触发条件 | 物理位置 |
|------|----------|----------|
| `crystal → sc_gap` | 侧面、顶面 | 晶体四周和顶部 |
| `crystal → sc_bottom_gap` | 底面（无 grease） | 晶体底部 |
| `crystal → optical_grease` | 底面（有 grease） | 晶体底部 |

#### 4.2.1 侧面/顶面 (crystal → sc_gap)

```
crystal → sc_gap 边界
        │
        ▼
┌─────────────────────────┐
│ 判断出射面 (local z 坐标)│
└─────────────────────────┘
        │
        ├─── 侧面 (|x| ≈ hx 或 |y| ≈ hy)
        │         │
        │         ▼
        │    ┌────────────────┐
        │    │ U < p (贴合)?  │
        │    └────────────────┘
        │         │
        │    ┌────┴────┐
        │    │ YES     │ NO
        │    ▼         ▼
        │  [PTFE反射]  [Geant4 Fresnel]
        │  (见 4.5)    (可能 TIR)
        │
        └─── 顶面 (z ≈ +hz)
                  │
                  ▼
             [Geant4 默认 Fresnel/TIR]
             
说明（与当前代码一致）：
- 顶面是否存在 `top_airgap` 只影响几何与路径长度；
- **当前实现没有“顶面按 p 概率贴合 PTFE”的分支**，顶面一律走 Geant4 默认光学边界。
```

#### 4.2.2 底面（无 grease）(crystal → sc_bottom_gap)

```
crystal → sc_bottom_gap 边界
        │
        ▼
┌────────────────────────────┐
│ U < q (底面贴合 Si)?       │
└────────────────────────────┘
        │
   ┌────┴────┐
   │ YES     │ NO
   ▼         ▼
 [GAGG→Si   [Geant4 Fresnel]
  TMM]      (可能 TIR)
 (见 4.6)   → 进入 sc_bottom_gap
            → 之后见 4.3
```

#### 4.2.3 底面（有 grease）(crystal → optical_grease)

```
crystal → optical_grease 边界
        │
        ▼
┌─────────────────────────────┐
│ Geant4 Fresnel 处理         │
│ (GAGG n≈1.9 → Grease n≈1.46)│
└─────────────────────────────┘
        │
   ┌────┴────┐
   │ 反射    │ 透射
   ▼         ▼
 [返回      [进入 Grease]
  晶体]      → 继续传播
             → 到达 sipin_si 时见 4.4
```

### 4.3 Air→Si TMM 处理 (sc_bottom_gap → sipin_si)

```
sc_bottom_gap → sipin_si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_air → p_det(λ, θ)      │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
```

### 4.4 Grease→Si TMM 处理 (optical_grease → sipin_si)

```
optical_grease → sipin_si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_grease → p_det(λ, θ)   │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
```

### 4.5 PTFE 反射处理（侧面/顶面贴合）

```
PTFE 贴合反射
        │
        ▼
┌─────────────────────────────────┐
│ 获取 PTFE 反射率 R(λ)           │
│ (surf_Hreflex, 默认 97.5%)      │
└─────────────────────────────────┘
        │
        ▼
┌─────────────────────────────────┐
│ U < R ?                         │
└─────────────────────────────────┘
        │
   ┌────┴────┐
   │ YES     │ NO
   ▼         ▼
┌────────┐  ┌────────────┐
│ 反射   │  │ PTFE 吸收  │
│        │  │            │
│ 采样   │  │ kill       │
│ Lamber-│  │ fEscapePTFE│
│ tian   │  │ ++         │
│ 方向   │  └────────────┘
│        │
│ 设置   │
│ 新位置 │
│ 和方向 │
└────────┘
```

### 4.6 GAGG→Si TMM 处理（底面贴合）

```
底面贴合：GAGG → Si
        │
        ▼
┌─────────────────────────────────┐
│ 计算 (λ, θ)                     │
│ 查 table_gagg → p_det(λ, θ)     │
└─────────────────────────────────┘
        │
        ▼
    [Si 界面三分支]
    (见 4.7)
    
注意：贴合时光子跳过 sc_bottom_gap，
     直接在晶体边界处处理
```

**实现细节（与当前代码一致）**：

当底面贴合（q 分支命中）时，代码会在 `crystal → sc_bottom_gap` 这一步**直接执行 GAGG→Si 的 TMM 三分支**，并且：

- **探测/损失**：直接 kill，并标记 `processedTrackIDs`
- **反射**：**把光子推回晶体内部**（`prePos + (+z)*push`），避免它再经历一次 Air↔GAGG 边界；反射方向使用 `g_si_specular_fraction` 控制的镜面/漫反射混合模型

> 注意：这与“把光子留在 sc_bottom_gap 再让它回晶体”的旧口径不同；当前实现是更严格的“贴合反射直接回晶体”，避免额外的 Air↔GAGG 反射损失。

### 4.7 Si 界面三分支处理（核心）

```
Si 界面三分支
        │
        ▼
┌─────────────────────────────────┐
│ 已知 p_det(λ, θ)                │
│ 生成随机数 U ∈ [0, 1)           │
└─────────────────────────────────┘
        │
        ▼
┌─────────────────────────────────────────────────┐
│                                                 │
│  U < (1 - p_det)         (1-p_det) ≤ U < ...   │
│       │                        │                │
│       ▼                        ▼                │
│   ┌────────┐            ┌───────────────┐       │
│   │ 反射   │            │ U < (1-p_det) │       │
│   │        │            │ + p_det*IQE ? │       │
│   │ Lamber-│            └───────────────┘       │
│   │ tian   │                   │                │
│   │ 漫反射 │              ┌────┴────┐           │
│   │        │              │ YES     │ NO        │
│   │ 回到   │              ▼         ▼           │
│   │ 入射   │         ┌────────┐ ┌──────────┐   │
│   │ 介质   │         │ 探测   │ │ 内部损失 │   │
│   └────────┘         │        │ │          │   │
│                      │ 计数++ │ │ kill     │   │
│                      │ kill   │ │ fLossIQE │   │
│                      └────────┘ │ ++       │   │
│                                 └──────────┘   │
└─────────────────────────────────────────────────┘

概率分布：
├─ 反射:     1 - p_det
├─ 探测:     p_det × IQE
└─ 内部损失: p_det × (1 - IQE)

总计: (1 - p_det) + p_det × IQE + p_det × (1 - IQE) = 1 ✓
```

---

## 5. 几何创建逻辑

### 5.1 有 Grease 时

```
World
├── sipin (ceramics + si)
│   └── sipin_si (顶部)
├── sc_gap (空气容器，在 World 中)
│   ├── optical_grease (底部，与 sipin_si 接触)
│   └── crystal (GAGG 晶体)
└── wrapper (PTFE 壳，开口底部)
```

### 5.2 无 Grease 时

```
World
├── sipin (ceramics + si)
│   └── sipin_si (顶部)
├── sc_gap (空气容器，在 World 中)
│   ├── sc_bottom_gap (底部薄空气层，1μm)  [新增]
│   └── crystal (GAGG 晶体)
└── wrapper (PTFE 壳，开口底部)
```

---

## 6. 代码设计方案

### 6.1 新增/修改的文件

| 文件 | 修改内容 |
|------|----------|
| `config.hh` | 新增参数：`g_bottom_contact_ratio`, `g_sipin_pdet_csv_*`, `g_sipin_iqe`, `g_si_specular_fraction` |
| `SipinPDETable.hh/cc` | 支持加载多个表（air, grease, gagg） |
| `SiPINLCDetectorConstruction.cc` | 创建 `sc_bottom_gap` 层（无 grease 时） |
| `SiPINLCSteppingAction.cc` | 重构边界处理逻辑，分离反射方向和推送方向 |
| `SiPINLCEventAction.hh/cc` | 新增 `fLossIQE` 统计计数器 |
| `SiPINLCRunStats.hh/cc` | 新增 IQE 损失的 Accumulable |
| `MyMaterials.cc` | 移除 Si 的 RINDEX（让 TMM 完全控制） |
| `SiPINLCParameterMessenger.cc` | 新增宏命令：`/SiPINLC/sipin/bottomContactRatio`, `/SiPINLC/sipin/iqe`, `/SiPINLC/sipin/specularFraction` |

### 6.2 代码复用设计

```cpp
// === 可复用的辅助函数 ===

namespace OpticalBoundary {

// ===== 常量 =====
constexpr G4double kMinLayerThickness = 1.0 * um;
constexpr G4double kPushDistance = 0.1 * kMinLayerThickness;  // 100nm

// ===== 晶体面识别 =====
enum class CrystalFace { SIDE_X, SIDE_Y, TOP, BOTTOM, NONE };
CrystalFace IdentifyCrystalFace(const G4ThreeVector& localPos, 
                                 G4double hx, G4double hy, G4double hz);

// 获取出射面的外法向量（指向晶体外部）
G4ThreeVector GetOutwardNormal(CrystalFace face, const G4ThreeVector& localPos);

// ===== 反射方向采样 =====
// 镜面反射
G4ThreeVector SpecularReflection(const G4ThreeVector& incidentDir,
                                  const G4ThreeVector& surfaceNormal);

// Lambertian 漫反射
G4ThreeVector SampleLambertianHemisphere(const G4ThreeVector& axisUnit);

// 混合反射（镜面 + 漫反射）
G4ThreeVector MixedReflection(const G4ThreeVector& incidentDir,
                               const G4ThreeVector& surfaceNormal,
                               G4double specularFraction);

// ===== 位置计算 =====
// 计算安全的目标位置（在目标体积内侧）
G4ThreeVector CalcTargetPosition(const G4ThreeVector& boundaryPos,
                                  const G4ThreeVector& inwardNormal);

// ===== 边界处理 =====
// PTFE 反射处理（侧面贴合时）
bool HandlePTFEContact(G4Track* track, 
                       const G4ThreeVector& inwardNormal,  // 指向晶体内侧
                       const G4ThreeVector& targetPos,     // 晶体内侧位置
                       G4double ptfeReflectivity,
                       G4int& escapePTFECounter);

// Si 界面三分支处理
bool HandleSiInterface(G4Track* track,
                       const G4ThreeVector& incidentDir,   // 入射方向（步前点）
                       const G4ThreeVector& surfaceNormal, // 指向入射介质
                       const G4ThreeVector& targetPos,     // 反射目标位置
                       G4double pdet,
                       G4double iqe,
                       G4double specularFraction,
                       G4int& lightCollectionCounter,
                       G4int& lossIQECounter,
                       std::set<G4int>& processedTrackIDs);

} // namespace OpticalBoundary
```

### 6.3 SteppingAction 主逻辑伪代码

```cpp
void SiPINLCSteppingAction::UserSteppingAction(const G4Step* step)
{
    // ... 现有的光子生成统计、路程累加 ...
    
    if (!IsOpticalPhoton(track)) return;
    
    const auto preVol = GetVolumeName(preStepPoint);
    const auto postVol = GetVolumeName(postStepPoint);
    const G4bool isBoundary = (postStepPoint->GetStepStatus() == fGeomBoundary);
    
    // 【重要】用步前点动量计算入射方向，避免使用被边界过程修改后的动量
    const G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
    const G4ThreeVector prePos = preStepPoint->GetPosition();
    const G4ThreeVector postPos = postStepPoint->GetPosition();
    
    // ======================================================
    // 1. 晶体侧面/顶面出射 (crystal → sc_gap)
    // ======================================================
    if (isBoundary && preVol == gN_sc_crystal && postVol == "sc_gap")
    {
        auto face = IdentifyCrystalFace(localPos, hx, hy, hz);
        
        // --- 侧面 ---
        if (face == SIDE_X || face == SIDE_Y)
        {
            if (G4UniformRand() < g_side_contact_ratio)
            {
                // 贴合：直接与 PTFE 交互
                G4ThreeVector outwardNormal = GetOutwardNormal(face, localPos);
                G4ThreeVector inwardNormal = -outwardNormal;  // 指向晶体内侧
                
                // 反射后放回晶体内侧（不经过空气层！）
                G4ThreeVector targetPos = CalcTargetPosition(prePos, inwardNormal);
                
                HandlePTFEContact(track, inwardNormal, targetPos,
                                  GetPTFEReflectivity(energy), fEscapePTFE);
                return;
            }
            // 不贴合：Geant4 Fresnel（已完成，不干预）
            // 光子会进入 sc_gap，之后撞到 PTFE 内壁（已有 SkinSurface）
        }
        // --- 顶面 ---
        else if (face == TOP)
        {
            // 有顶部空气层：按 Geant4 默认处理（Fresnel 到空气层）
            // 不做任何干预
        }
        // 注意：底面不会触发 crystal → sc_gap
    }
    
    // ======================================================
    // 2. 晶体底面出射（无 grease）(crystal → sc_bottom_gap)
    // ======================================================
    if (isBoundary && preVol == gN_sc_crystal && postVol == "sc_bottom_gap")
    {
        if (G4UniformRand() < g_bottom_contact_ratio)
        {
            // 贴合 Si：直接使用 GAGG→Si TMM
            G4double wavelength = GetWavelength(track);
            // 用入射方向（步前点）计算 θ
            G4ThreeVector siNormal(0, 0, +1);  // Si 表面法向，指向晶体
            G4double cosTheta = std::abs(incidentDir.dot(siNormal));
            G4double thetaDeg = std::acos(cosTheta) * 180.0 / CLHEP::pi;
            
            G4double pdet = table_gagg.GetPdet(wavelength / nm, thetaDeg);
            
            // 【关键】贴合反射直接回晶体内侧，不经过空气层！
            G4ThreeVector targetPos = CalcTargetPosition(prePos, siNormal);
            
            HandleSiInterface(track, incidentDir, siNormal, targetPos,
                              pdet, g_sipin_iqe, g_si_specular_fraction,
                              fLightCollection, fLossIQE, processedTrackIDs);
            return;
        }
        // 不贴合：Geant4 Fresnel（可能 TIR）
        // 透射后进入 sc_bottom_gap，之后在 4 中处理
    }
    
    // ======================================================
    // 3. 晶体底面出射（有 grease）(crystal → optical_grease)
    // ======================================================
    // Geant4 Fresnel 自动处理，不干预
    // 之后光子会在 grease → Si 边界触发处理（见 4）
    
    // ======================================================
    // 4. 进入 Si 界面 (任何介质 → sipin_si)
    // ======================================================
    if (isBoundary && postVol == gN_sipin_si)
    {
        G4double wavelength = GetWavelength(track);
        G4ThreeVector siNormal(0, 0, +1);  // 指向入射介质
        G4double cosTheta = std::abs(incidentDir.dot(siNormal));
        G4double thetaDeg = std::acos(cosTheta) * 180.0 / CLHEP::pi;
        
        G4double pdet = 0.0;
        if (preVol == "optical_grease")
        {
            pdet = table_grease.GetPdet(wavelength / nm, thetaDeg);
        }
        else if (preVol == "sc_bottom_gap" || preVol == "sc_gap")
        {
            pdet = table_air.GetPdet(wavelength / nm, thetaDeg);
        }
        else
        {
            pdet = table_air.GetPdet(wavelength / nm, thetaDeg);  // fallback
        }
        
        // 反射后放回入射介质内侧
        G4ThreeVector targetPos = CalcTargetPosition(prePos, siNormal);
        
        HandleSiInterface(track, incidentDir, siNormal, targetPos,
                          pdet, g_sipin_iqe, g_si_specular_fraction,
                          fLightCollection, fLossIQE, processedTrackIDs);
        return;
    }
    
    // ======================================================
    // 5. 逃逸/损失统计（光子被 kill 时）
    // ======================================================
    // ... 现有逻辑 ...
}
```

### 6.4 辅助函数实现

**关键设计原则**（根据评审反馈）：

1. **反射方向 vs 推送方向 必须分开**
   - `a_return`：决定反射后光子的方向（用于镜面/漫反射）
   - `n_push`：只负责把位置推入目标体积（避免卡边界）

2. **push 距离必须远小于最薄层**
   - 最薄层 = 1μm（side_airgap / bottom_airgap）
   - push ≤ 0.1×最薄层 = 100nm

3. **贴合反射必须直接回到晶体内侧**
   - 不能让光子经历额外的 Air↔GAGG 界面（会多损失 ~10%）

4. **Si 反射默认用镜面反射**
   - 可调参数 `g_si_specular_fraction` 控制镜面/漫反射比例

5. **入射角 θ 用步前点动量计算**
   - 避免使用被边界过程修改后的动量

```cpp
// ===== 常量 =====
const G4double kMinLayerThickness = 1.0 * um;  // 最薄层厚度
const G4double kPushDistance = 0.1 * kMinLayerThickness;  // = 100nm

// ===== 反射方向采样 =====

// 镜面反射
G4ThreeVector SpecularReflection(const G4ThreeVector& incidentDir,
                                  const G4ThreeVector& surfaceNormal)
{
    // n 应该指向入射侧
    return incidentDir - 2.0 * incidentDir.dot(surfaceNormal) * surfaceNormal;
}

// 混合反射（镜面 + 漫反射）
G4ThreeVector MixedReflection(const G4ThreeVector& incidentDir,
                               const G4ThreeVector& surfaceNormal,
                               G4double specularFraction)
{
    if (G4UniformRand() < specularFraction)
    {
        return SpecularReflection(incidentDir, surfaceNormal);
    }
    else
    {
        return SampleLambertianHemisphere(surfaceNormal);
    }
}

// ===== Si 界面三分支处理 =====
// 参数说明：
//   incidentDir: 入射方向（用步前点动量！）
//   surfaceNormal: 指向入射介质的法向量
//   targetPos: 反射后光子应该放置的位置（晶体内侧或入射介质内侧）
bool HandleSiInterface(G4Track* track,
                       const G4ThreeVector& incidentDir,
                       const G4ThreeVector& surfaceNormal,
                       const G4ThreeVector& targetPos,
                       G4double pdet,
                       G4double iqe,
                       G4double specularFrac,
                       G4int& lightCount,
                       G4int& lossCount,
                       std::set<G4int>& processed)
{
    const G4int trackID = track->GetTrackID();
    const G4double U = G4UniformRand();
    
    // 概率边界
    const G4double P_reflect = 1.0 - pdet;
    const G4double P_detect = pdet * iqe;
    
    if (U < P_reflect)
    {
        // === 反射 ===
        // 用入射方向（步前点）计算反射方向
        G4ThreeVector newDir = MixedReflection(incidentDir, surfaceNormal, specularFrac);
        
        // 把光子放到目标位置（由调用者指定，确保在正确的体积内）
        track->SetPosition(targetPos);
        track->SetMomentumDirection(newDir.unit());
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(targetPos);
        return true;
    }
    else if (U < P_reflect + P_detect)
    {
        // === 探测 ===
        lightCount++;
        processed.insert(trackID);
        track->SetTrackStatus(fStopAndKill);
        // 填充直方图（波长、位置等）
        return true;
    }
    else
    {
        // === 内部损失 ===
        lossCount++;
        track->SetTrackStatus(fStopAndKill);
        return true;
    }
}

// ===== PTFE 贴合反射处理 =====
// PTFE 用漫反射（合理，因为 PTFE 是粗糙的漫反射体）
bool HandlePTFEContact(G4Track* track,
                       const G4ThreeVector& surfaceNormal,  // 指向晶体内侧
                       const G4ThreeVector& targetPos,      // 晶体内侧位置
                       G4double reflectivity,
                       G4int& absorbCount)
{
    if (G4UniformRand() < reflectivity)
    {
        // 漫反射回晶体
        G4ThreeVector newDir = SampleLambertianHemisphere(surfaceNormal);
        
        track->SetPosition(targetPos);
        track->SetMomentumDirection(newDir.unit());
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(targetPos);
        return true;
    }
    else
    {
        // PTFE 吸收
        absorbCount++;
        track->SetTrackStatus(fStopAndKill);
        return true;
    }
}

// ===== 计算目标位置 =====
// 根据当前位置和目标体积，计算一个安全的放置位置
G4ThreeVector CalcTargetPosition(const G4ThreeVector& boundaryPos,
                                  const G4ThreeVector& inwardNormal)
{
    // 沿 inwardNormal 方向推入目标体积
    return boundaryPos + kPushDistance * inwardNormal.unit();
}
```

---

## 7. 验证实验设计

### 7.1 实验 A：正入射单光子直达（最简单）

**设置**：
- 单个 530nm 光子，从晶体中心向下（-z）发射
- 侧面/顶面反射率 = 100%（或使用完美镜面边界）
- 无 grease，底面贴合概率 q = 1

**几何简化**：光子直接打到 Si，无侧面/顶面逃逸

```
理论预期：
  p_det(GAGG→Si, 530nm, 0°) = 0.8994
  
  探测概率 = p_det × IQE = 0.8994 × 0.9739 = 0.8759
  反射概率 = 1 - p_det = 0.1006
  损失概率 = p_det × (1-IQE) = 0.8994 × 0.0261 = 0.0235

验证方法：
  发射 N = 10000 光子
  预期：fLightCollection ≈ 8759 ± 统计误差
        fLossIQE ≈ 235 ± 统计误差
```

### 7.2 实验 B：100% 反射测试（p_det = 0）

**设置**：
- 使用一个特殊的 CSV 表，所有 p_det = 0
- 或者设置 `g_sipin_pdet_mode = 1`, `g_sipin_pdet_const = 0`

**预期**：
- 所有光子都应该反射
- `fLightCollection = 0`
- 光子会一直反射直到被其他渠道吸收（PTFE、晶体自吸收）

**验证点**：
- 确认没有光子被误计数
- 观察光子最终去向（应该是 PTFE 吸收或晶体自吸收）

### 7.3 实验 C：100% 探测测试（p_det = 1, IQE = 1）

**设置**：
- `g_sipin_pdet_mode = 1`, `g_sipin_pdet_const = 1.0`
- `g_sipin_iqe = 1.0`

**预期**：
- 所有到达 Si 界面的光子都被探测
- `fLossIQE = 0`

**验证点**：
- 光收集效率 = (到达 Si 的光子数) / (产生的光子数)

### 7.4 实验 D：贴合概率 q 的线性响应

**设置**：
- 无 grease
- 扫描 q = 0, 0.25, 0.5, 0.75, 1.0
- 其他参数固定

**预期行为**：

| q | 底面处理 | 预期效应 |
|---|----------|----------|
| 0 | 100% Fresnel（GAGG→Air） | TIR 占主导，底面逃逸少 |
| 1 | 100% 贴合（GAGG→Si） | 无 TIR，但 p_det(GAGG) < p_det(Air) |

```
定性预期：
  q=0 时：大量光子 TIR 回晶体，最终从侧面/顶面逃逸或被 PTFE 吸收
  q=1 时：所有光子直接打到 Si，使用 GAGG→Si TMM 表

注意：q=0 不一定比 q=1 效率低！
      TIR 会让光子有更多机会从其他角度再次尝试
```

### 7.5 实验 E：Grease vs No-Grease 对比

**设置对比**：

| 场景 | 参数 |
|------|------|
| 有 Grease | g_grease_thickness = 0.1mm |
| 无 Grease, q=0 | g_grease_thickness = 0, q = 0 |
| 无 Grease, q=1 | g_grease_thickness = 0, q = 1 |

**预期**：
```
有 Grease：
  底面 Fresnel（GAGG→Grease）+ Grease→Si TMM
  p_det(Grease→Si) = 0.9481 @ 530nm,0°

无 Grease, q=1：
  直接 GAGG→Si TMM
  p_det(GAGG→Si) = 0.8994 @ 530nm,0°
  
理论上 Grease 的 p_det 更高（AR 涂层匹配更好）
```

### 7.6 实验 F：守恒性检查

**设置**：任意典型配置

**验证**：
```
fPhotonGenerated = fLightCollection 
                 + fLossIQE 
                 + fEscapePTFE 
                 + fEscapeAbsorbed (晶体自吸收)
                 + fEscapeSideAir 
                 + fEscapeOther
```

**实现**：在 `EndOfRunAction` 中打印并检查这个等式

### 7.7 实验 G：入射角分布验证

**设置**：
- 晶体中心各向同性发射光子
- 记录到达 Si 的光子入射角分布

**验证**：
- 直方图 `gID_H1_sipin_theta` 应该合理分布
- 大角度光子应该更少（TIR + 几何因素）

### 7.8 实验 H：镜面 vs 漫反射对比

**设置**：
- `g_si_specular_fraction = 1.0`（纯镜面）
- `g_si_specular_fraction = 0.0`（纯漫反射）

**预期差异**：
- 漫反射会使反射光子角度分布更均匀
- 可能影响多次反射后的收集效率

---

### 7.9 实验参数简化（便于验证）

为了让验证实验更容易解析计算，建议使用以下简化参数：

```cpp
// === 简化晶体材料（消除自吸收干扰） ===
// 将晶体吸收长度设为正常值的 100 倍
// 例如：GAGG_Ce_Mg(20000, 1, -1) → GAGG_Ce_Mg(20000, 100, -1)
// 或者直接用 absLength = 1000mm

// === 简化侧面/顶面（减少逃逸渠道） ===
g_side_contact_ratio = 1.0      // 100% 贴合
g_top_airgap_thickness = 0.0    // 无顶部空气层（或设为 1μm）
// PTFE 反射率保持 97.5%

// === 简化 Si 界面 ===
g_si_specular_fraction = 1.0    // 纯镜面反射（更可预测）
```

### 7.10 两阶段验证流程

**阶段 1：快速冒烟测试（N = 100 光子）**

目的：检查代码逻辑是否大致正确

```
运行时间：< 1 秒
检查点：
  ✓ 程序不崩溃
  ✓ 没有 GeomNav 警告
  ✓ 守恒检查通过（fPhotonGenerated = Σ各渠道）
  ✓ fLightCollection > 0（有光子被探测）
  ✓ 各统计量在合理范围内
```

如果阶段 1 失败，立即 debug，不要浪费时间跑大量光子。

**阶段 2：精确统计验证（N = 100000 光子）**

目的：精确对比仿真结果与理论值

```
运行时间：~分钟级
统计误差：~0.3%（1/√N）
可以区分：5% 以上的系统偏差
```

### 7.11 验证实验优先级（更新）

| 优先级 | 实验 | 阶段1检查点 | 阶段2验证 |
|--------|------|------------|-----------|
| **P0** | F 守恒 | 等式成立 | 完全相等 |
| **P0** | A 正入射 | LC > 80% | 87.6 ± 0.3% |
| **P1** | B p_det=0 | LC = 0 | LC = 0 |
| **P1** | C p_det=1 | LossIQE = 0 | LossIQE = 0 |
| **P2** | D q扫描 | 趋势合理 | 定量曲线 |

### 7.12 快速验证 Mac 脚本示例

```mac
# verify_quick.mac - 阶段1快速验证

# 简化材料（无自吸收）
# 注：需要在 config.hh 中设置或通过宏命令

# 简化几何
/SiPINLC/geometry/greaseThickness 0 mm
/SiPINLC/sipin/bottomContactRatio 1.0
/SiPINLC/sipin/iqe 0.9739
/SiPINLC/sipin/specularFraction 1.0

# 调试模式：发射单色光子
/SiPINLC/source/debugOpticalPhoton true

# 只跑 100 个光子
/run/beamOn 100
```

```mac
# verify_precise.mac - 阶段2精确验证

# 同上设置...

# 跑 100000 个光子
/run/beamOn 100000
```

### 7.13 预期结果速查表

**实验 A（正入射，q=1，无自吸收）**

| 光子数 N | fLightCollection | fLossIQE | 反射后重入 |
|----------|------------------|----------|-----------|
| 100 | ~88 ± 9 | ~2 ± 2 | ~10 |
| 10000 | ~8759 ± 93 | ~235 ± 15 | ~1006 |
| 100000 | ~87590 ± 294 | ~2350 ± 48 | ~10060 |

**理论值**：
- 探测概率 = 0.8994 × 0.9739 = 87.59%
- IQE损失 = 0.8994 × 0.0261 = 2.35%
- 反射概率 = 1 - 0.8994 = 10.06%

注：反射后光子会再次尝试，所以实际 LC 会略高于单次概率。
    需要考虑多次反射的几何级数。

---

## 8. 附录：当前代码中侧面贴合的处理方式

当前实现（保留作为参考）：

1. 检测 `crystal → sc_gap` 边界
2. 判断是否在侧面（通过 local 坐标）
3. 以概率 p 贴合：
   - 获取 PTFE 反射率 R(λ)
   - U < R：Lambertian 反射
   - U ≥ R：PTFE 吸收
4. 以概率 1-p：Geant4 Fresnel

**关键技巧**：
- 反射时，光子保持在 `sc_gap` 侧（post 位置）
- 方向设为指向晶体
- 这样下一步光子会自然重新进入晶体
- 避免了"传送回晶体"导致的 Navigator 警告

---

## 9. 设计决策与注意事项（评审反馈总结）

### 9.1 必须遵守的原则

| # | 原则 | 原因 |
|---|------|------|
| 1 | **反射方向 vs 推送方向 必须分开** | 混用会导致光子被推到错误的体积 |
| 2 | **push ≤ 100nm**（0.1×最薄层） | 避免穿越 1μm 薄空气层 |
| 3 | **贴合反射直接回晶体内侧** | 避免额外经历 Air↔GAGG 界面损失 ~10% |
| 4 | **θ 用步前点动量计算** | 避免使用被边界过程修改后的动量 |
| 5 | **Si 反射默认用镜面** | 平面硅表面更接近镜面；粗糙效应后加 |

### 9.6 当前实现与文档仍存在的“待对齐点”（建议你优先帮我一起核查）

1. **入射角 θ 的统计口径**  
   - 文档口径：θ 用 `preStepPoint->GetMomentumDirection()`（入射前方向）。  
   - 当前代码：在“命中 Si 界面时的统计”处使用了 `aTrack->GetMomentumDirection()`（可能已被边界过程/我们改向影响）。  
   - 影响：`Mean_IncidenceAngle_deg` 与直方图 `IncidenceAngle` 可能偏差。

2. **sc_gap 中的“顶面逃逸 vs 侧面逃逸”**  
   - 文档口径：应区分 `Escaped_TopAir` 与 `Escaped_SideAir`。  
   - 当前代码：`preVol==sc_gap` 被 kill 时**统一记为 `Escaped_SideAir`**（尚未实现 top/side 精确判别）。

3. **maxInterfaceHits 的统计归类**  
   - 当前代码：超过 `g_sipin_max_interface_hits` 的光子 kill 并计入 `Escaped_Other`。  
   - 如果你希望把它单独成一个通道（如 `Escape_Other_MaxHits`），需要再加一个计数器与 CSV 列。

4. **debug wallModel 的面判别容差/坐标系**  
   - 文档（早期口径）强调用局部坐标与很小 tol；  
   - 当前代码：wallModel 用“估计晶体中心的全局坐标”+ `tol≈10µm`。这可能让 wallModel 在边缘点上误判面类型（只影响 analytic_check2/debug）。

### 9.2 p_det 物理含义（必须明确）

```
p_det = 1 - R（TMM 计算的功率反射率）
      = 光子进入 Si 被吸收的概率

探测概率 = p_det × IQE
         = 0.96 × 0.9739 ≈ 0.94（Air@530nm正入射）

三分支：
  反射:     1 - p_det
  探测:     p_det × IQE
  内部损失: p_det × (1 - IQE)
```

### 9.3 贴合反射的正确处理

**错误做法**（会多损失 ~10%）：
```
光子在 crystal→sc_bottom_gap 边界贴合反射
  → 光子被放到 sc_bottom_gap 中
  → 下一步 sc_bottom_gap→crystal（Geant4 Fresnel）
  → 额外损失 ~10%（GAGG n≈1.9 vs Air n=1）
```

**正确做法**：
```
光子在 crystal→sc_bottom_gap 边界贴合反射
  → 光子直接被放到 crystal 内侧
  → 不经过 Air↔GAGG 界面
  → 无额外损失
```

### 9.4 PTFE 内壁已有光学表面

在 `SiPINLCDetectorConstruction.cc` 中：
```cpp
new G4LogicalSkinSurface("WrapperGapSurface", l_wrapper, surf_Hreflex);
```

所以"不贴合"路径的光子进入空气层后，撞到 PTFE 内壁会正确按照 PTFE 反射率处理。

### 9.5 顶面空气层处理

- **有顶部空气层**（`g_top_airgap_thickness > 0`）：按 Geant4 默认光学过程处理
- **无顶部空气层**：暂不实现（几何上保留极薄空气层 ≥ 1μm）

---

## 10. 场景 C 理论分析（analytic_check2）

### 10.1 场景设置

| 参数 | 值 | 说明 |
|------|-----|------|
| wallModel | 2 (朗伯) | 壁面强制朗伯反射 |
| wallReflectivity | 0.975 | PTFE 反射率 |
| pdetMode | 0 | 透射到 Si 即探测 |
| absorptionScale | 100 | 禁用晶体自吸收 |
| greaseThickness | 0 (air) / 0.1mm (grease) | 底面介质 |

### 10.2 关键发现：朗伯 vs 镜面反射

| 场景 | 反射类型 | R | 探测率 | 说明 |
|------|----------|---|--------|------|
| C_air | 朗伯 | 0.975 | **78.4%** | 模拟结果 |
| C_air | 镜面 | 0.975 | **15.1%** | 镜面导致 TIR 捕获 |
| C_air | 朗伯 | 1.0 | **100%** | 完美反射：所有光子最终透射 |
| C_grease | 朗伯 | 0.975 | **83.8%** | Grease 折射率匹配 |

**关键发现**：
1. **朗伯反射比镜面反射探测率高 5 倍**：朗伯反射每次随机化角度，增加透射机会
2. **R=1.0 时 100% 探测**：光子最终总能找到有利角度透射
3. **Grease 效果更好**：折射率匹配减少 TIR

### 10.3 修正后的理论公式

**简化理论（不正确）**：

$$\eta_{simple} = \frac{p \cdot s}{p \cdot s + (1-R)(1-p \cdot s)}$$

- 假设每次底面入射是独立的朗伯分布
- 没有考虑 TIR 后再次尝试的累积效应
- 预测 η = 74.0%

**修正理论（马尔可夫模型）**：

光子状态转移：
- 晶体 → 底面透射(探测): `p × s`
- 晶体 → 底面TIR(回晶体): `p × (1-s)`
- 晶体 → 壁面反射(回晶体): `(1-p) × R`
- 晶体 → 壁面吸收: `(1-p) × (1-R)`

$$\eta_{corrected} = \frac{p \cdot s}{1 - p(1-s) - (1-p)R}$$

**参数**：
- p = 0.24 (底面面积比)
- s = sin²(θc) = (1/1.9)² = 0.277 (单次朗伯透射率)
- R = 0.975 (壁面反射率)

**结果对比**：
| 理论 | 公式 | 预期 η |
|------|------|--------|
| 简化理论 | p·s / (p·s + (1-R)(1-p·s)) | 74.0% |
| **修正理论** | p·s / (1 - p(1-s) - (1-p)R) | **77.8%** |
| 模拟结果 | - | **78.4%** |

**匹配度：99.2%**

### 10.4 代码逻辑验证

场景 C_air (pdetMode=0, wallModel=2) 的光子生命周期：

```
1. 光子在晶体中心产生，随机方向

2. 到达 crystal → sc_gap 边界（侧面/顶面）
   └── wallModel 拦截 → 朗伯反射 (R=0.975) 回晶体

3. 到达 crystal → sc_bottom_gap 边界（底面）
   └── Geant4 Fresnel 自动处理：
       ├── 入射角 < θc (31.8°) → 透射到 sc_bottom_gap
       └── 入射角 > θc → TIR 反射回 crystal

4. 透射后 sc_bottom_gap → sipin_si
   └── pdetMode=0：直接探测并 kill (100% 探测)
```

**验证结论**：
- 代码逻辑正确
- 理论需要使用马尔可夫模型而非简化公式
- 模拟结果与修正理论吻合

---

*文档创建时间: 2024-12-27*
*文档更新时间: 2024-12-28（添加场景 C 理论分析）*
*对应代码版本: 已验证*


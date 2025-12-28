# 变更日志 2025-12-28

## 操作概要

1. **光子守恒问题修复**：解决了 0.13% 光子丢失问题，根因是 `G4Accumulable` 在单例模式下的 MT 竞态条件
2. **SteppingAction 重构**：添加光子追踪系统用于调试
3. **几何体控制简化**：新增 `/SiPINLC/geometry/crystalXYZ` 命令，一键设置晶体三边长
4. **几何体注册表**：新增 `GeometryRegistry` 全局注册表，可在 SteppingAction 中通过名字获取几何体位置
5. **ParameterMessenger 适配**：更新命令以适配新的 DetectorConstruction 结构

---

## 详细变更

### 1. 光子守恒问题修复

**问题**：Run 级别统计显示 0.1%~0.13% 光子丢失（Delta ≠ 0），但事件级别统计完全守恒

**根因**：`SiPINLCRunStats` 使用单例模式 + `G4Accumulable`，但 `G4Accumulable` 设计上是让每个线程有自己的副本再合并，单例模式下多线程并发写入导致数据丢失

**解决方案**：将 `G4Accumulable<G4int>` 替换为 `std::atomic<G4int>`

**修改文件**：
- `include/SiPINLCRunStats.hh` - 用 `std::atomic` 替换 `G4Accumulable`
- `src/SiPINLCRunStats.cc` - 移除 `RegisterAccumulables()` 和 `Merge()`，用 `fetch_add()` 原子操作
- `src/SiPINLCRunAction.cc` - 移除 `G4AccumulableManager` 相关调用

**验证结果**：
```
--- Conservation Check ---
  Status: PASSED (Delta = 0)
```

---

### 2. 光子追踪系统

**目的**：调试丢失光子，追踪每个光子的完整历史

**新增功能**：
- `EventAction::generatedTrackIDs` - 记录所有产生的光子 trackID
- `EventAction::photonFate` - 记录每个光子的最终去向
- `EventAction::photonHistory` - 记录前 100 个光子的完整步骤历史
- `EventAction::CheckAndReportMissingPhotons()` - 检查并报告未归类光子

**修改文件**：
- `include/SiPINLCEventAction.hh` - 添加追踪数据结构和方法
- `src/SiPINLCEventAction.cc` - 实现追踪逻辑
- `src/SiPINLCSteppingAction.cc` - 在各处理分支中设置 photonFate

---

### 3. 几何体注册表

**新文件**：`include/GeometryRegistry.hh`

**功能**：全局静态注册表，可通过名字获取 `MyPhysicalVolume` 指针和位置

**API**：
```cpp
// 注册（DetectorConstruction 中自动完成）
GeometryRegistry::Register("crystal", p_crystal);

// 获取指针
auto* crystal = GeometryRegistry::Get("crystal");

// 获取位置（不存在返回零向量）
G4ThreeVector pos = GeometryRegistry::GetPosition("crystal");

// 清除（重建几何时调用）
GeometryRegistry::Clear();

// 打印所有注册的几何体
GeometryRegistry::Print();
```

**已注册的几何体**：
- `crystal` - 晶体（中心在原点）
- `Scintillator` - 闪烁体腔（包含晶体）
- `wrapper` - PTFE 外壳
- `bottom_gap` - 底部间隙层
- `sipin_si` - Si 层
- `sipin_ceramics` - 陶瓷基底
- `SiPIN` - SiPIN 容器

**修改文件**：
- `src/SiPINLCDetectorConstruction.cc` - 创建完几何体后注册到 `GeometryRegistry`
- `src/SiPINLCSteppingAction.cc` - 添加 `#include "GeometryRegistry.hh"`

---

### 4. ParameterMessenger 命令更新

**新增命令**：
| 命令 | 说明 | 示例 |
|------|------|------|
| `/SiPINLC/geometry/crystalXYZ` | 设置晶体三边长 (mm) | `crystalXYZ 5 5 10` |
| `/SiPINLC/geometry/topAirGap` | 顶面空气层厚度 | `topAirGap 100 um` |
| `/SiPINLC/geometry/sideAirGap` | 侧面空气层厚度 | `sideAirGap 100 um` |
| `/SiPINLC/geometry/bottomGap` | 底部间隙厚度 | `bottomGap 10 um` |
| `/SiPINLC/geometry/bottomGapMaterial` | 底部材料 (0=Air, 1=Grease) | `bottomGapMaterial 0` |
| `/SiPINLC/geometry/rebuild` | **一键重建几何和刷新可视化** | `rebuild` |

**移除的旧命令**：
- `/SiPINLC/geometry/greaseThickness`
- `/SiPINLC/geometry/bottomAirGap`
- `/SiPINLC/geometry/sideGap`
- `/SiPINLC/geometry/sideContact`

**修改文件**：
- `include/SiPINLCParameterMessenger.hh`
- `src/SiPINLCParameterMessenger.cc`

---

### 5. CSV 输出更新

**新增列**：
- `bottomGapThickness_um` - 底部间隙厚度
- `bottomGapMaterial` - 底部材料 (air/grease)
- `topAirGap_um` - 顶面空气层厚度
- `sideAirGap_um` - 侧面空气层厚度

**修改文件**：
- `src/SiPINLCRunAction.cc`

---

### 6. OpticalBoundaryHelper 修复

**问题**：`CrystalGeometry::FromConfig()` 使用了不存在的变量 `g_grease_thickness`

**解决**：简化为晶体居中于原点的计算逻辑

**修改文件**：
- `src/OpticalBoundaryHelper.cc`

---

## 测试验证

### 光子守恒测试
```bash
cd build && ./SiPINLC -m ../mac/analytic_check2_C_air.mac
```

**结果**：
```
=== Registered Geometry Volumes ===
  crystal: (0, 0, 0) mm
  sipin_si: (0, 0, -2.66) mm
  ...

--- Conservation Check ---
  Status: PASSED (Delta = 0)
```

---

## GUI 使用流程

1. 设置参数：
   ```
   /SiPINLC/geometry/crystalXYZ 6 6 12
   /SiPINLC/geometry/topAirGap 50 um
   /SiPINLC/geometry/sideAirGap 50 um
   ```

2. 一键刷新：
   ```
   /SiPINLC/geometry/rebuild
   ```

3. 运行模拟：
   ```
   /run/beamOn 1000
   ```

---

## 在 SteppingAction 中使用 GeometryRegistry

```cpp
#include "GeometryRegistry.hh"

void SiPINLCSteppingAction::UserSteppingAction(const G4Step* step) {
    // 获取几何体位置
    G4ThreeVector crystalPos = GeometryRegistry::GetPosition("crystal");
    G4ThreeVector siPos = GeometryRegistry::GetPosition("sipin_si");
    
    // 计算边界 Z 坐标
    G4double crystalBottomZ = crystalPos.z() - 0.5 * g_crystalZ;
    G4double siTopZ = siPos.z() + 0.5 * g_si_thickness;
    
    // 判断光子位置
    G4ThreeVector pos = step->GetPostStepPoint()->GetPosition();
    if (std::abs(pos.z() - siTopZ) < 0.01*mm) {
        // 在 Si 顶面附近
    }
}
```

---

## 文件变更列表

| 文件 | 操作 |
|------|------|
| `include/SiPINLCRunStats.hh` | 修改：G4Accumulable → std::atomic |
| `src/SiPINLCRunStats.cc` | 修改：移除 Merge，用 fetch_add |
| `src/SiPINLCRunAction.cc` | 修改：移除 AccumulableManager，更新 CSV 列 |
| `include/SiPINLCEventAction.hh` | 修改：添加光子追踪系统 |
| `src/SiPINLCEventAction.cc` | 修改：实现追踪逻辑 |
| `src/SiPINLCSteppingAction.cc` | 修改：设置 photonFate，添加 GeometryRegistry |
| `include/GeometryRegistry.hh` | **新增**：全局几何体注册表 |
| `src/SiPINLCDetectorConstruction.cc` | 修改：注册几何体到 GeometryRegistry |
| `include/SiPINLCParameterMessenger.hh` | 修改：命令结构更新 |
| `src/SiPINLCParameterMessenger.cc` | 修改：适配新命令 |
| `src/OpticalBoundaryHelper.cc` | 修改：修复变量引用 |
| `mac/analytic_check2_C_air.mac` | 修改：使用新命令格式 |


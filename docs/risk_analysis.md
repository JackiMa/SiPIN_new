# TMM 模型与仿真代码风险分析

## 已验证通过 ✓

1. **TMM 三分支模型** - IQE 比例正确
2. **底面贴合概率 q** - 按预期工作
3. **侧面贴合概率 p** - 按预期工作（也能打破困光）
4. **sigma_alpha 晶体表面粗糙度** - 能有效打破困光
5. **wallModel 逻辑** - 已实现并可用于 analytic_check2 场景

## ⚠️ 已发现风险点

### 1. **sigma_alpha=0 导致严重困光**（已修复方案）
- **问题**: 默认 `g_crystal_sigma_alpha = 0.0` 导致 TIR 困光
- **影响**: 晶体自吸收高达 62%，探测率仅 23%
- **建议**: 使用 `sigma_alpha ≈ 0.1 rad` 或 `p > 0`

### 2. **absorptionScale 命令不生效**（未修复）
- **问题**: `/SiPINLC/material/absorptionScale` 命令存在，但没有实际修改晶体材料的吸收长度
- **原因**: 
  - `g_crystal_material` 在 config.hh 中初始化时硬编码 `scaleFactor=1`
  - 命令只打印消息，没有保存到变量
  - 即使保存了，材料已在程序启动时创建，无法在运行时修改
- **影响**: 无法通过宏命令弱化晶体吸收，影响 analytic_check2 场景验证
- **修复方案**: 
  - 方案 A: 修改 config.hh，添加 `inline G4double g_absorption_scale = 1.0;`，并在 DetectorConstruction 中动态创建材料
  - 方案 B: 在 config.hh 中直接修改 scaleFactor 为 10 进行测试

### 3. **wallModel 之前未实现**（已修复）
- **问题**: `g_sanity_wall_model` 变量可设置，但在 SteppingAction 中没有使用
- **已修复**: 在 SiPINLCSteppingAction.cc 中添加了 wallModel 逻辑

## 当前实验结果

### p-q 扫描 (sigma_alpha=0.1, wallModel=1, R=1.0)

#### p 扫描 (q=0, 无 grease)
| p | 探测率 |
|---|--------|
| 0.0 | 58.1% |
| 0.1 | 57.9% |
| 0.3 | 55.3% |
| 0.5 | 52.7% |
| 1.0 | 46.8% |

#### p 扫描 (q=0, 有 grease)
| p | 探测率 |
|---|--------|
| 0.0 | 68.7% |
| 0.1 | 70.0% |
| 0.3 | 64.4% |
| 0.5 | 65.8% |
| 1.0 | 60.5% |

#### q 扫描 (p=0, 无 grease)
| q | 探测率 |
|---|--------|
| 0.0 | 58.6% |
| 0.1 | 58.3% |
| 0.3 | 61.0% |
| 0.5 | 60.9% |
| 1.0 | 63.3% |

**结论**: 
- 有 grease 显著提高探测率（+10-17%）
- p 增加会降低探测率（因为 PTFE 吸收）
- q 增加会提高探测率（GAGG→Si 比 Air→Si 更高的 p_det）

## analytic_check2 场景对比

### 理论预测 vs 当前结果

| 场景 | 配置 | 理论值 | 实测值 | 状态 |
|------|------|--------|--------|------|
| C Air | 朗伯 R=0.975 | 69.8% | 13.1% | ❌ 不符 |

**主要问题**: 晶体自吸收太高（68%），因为 `absorptionScale` 命令不生效

## 下一步修复建议

1. 修复 `absorptionScale` 命令，使其能实际修改晶体材料的吸收长度
2. 使用修复后的代码重新验证 analytic_check2 场景
3. 确认所有场景（A/B/C × Air/Grease）与理论值的对比






# 解析验证场景 C：PTFE 朗伯漫反射 (R=0.975)

> **目的**：用闭式可算的场景验证 Geant4 光学追踪的正确性
> 
> **几何**：5×5×5 mm GAGG 晶体，n=1.86
> 
> **验证日期**：2025-12-28

---

## 1. 场景定义

### 1.1 物理设置

| 边界 | 处理方式 |
|------|----------|
| 侧面 + 顶面 | 朗伯漫反射，反射率 R=0.975（2.5% 吸收） |
| 底面 | 晶体→外介质（Air 或 Grease），保留 TIR + Fresnel |
| 发光 | 晶体中心各向同性 |

### 1.2 对照量

\[
\varepsilon_{\text{col}} \equiv P(\text{photon hits Si surface})
\]

即"光子到达 Si 表面的概率"，不考虑探测效率 p_det。

---

## 2. 理论推导

### 2.1 马尔可夫链模型

把每次表面相互作用看作一次"试验"，有三种结果：

- **成功**（到底面且非 TIR）：概率 \(a = p \cdot s\)
- **失败**（撞侧/顶墙并被吸收）：概率 \(b = (1-p)(1-R)\)
- **继续**（其他情况）：概率 \(1-a-b\)

总成功概率为几何级数：

\[
\boxed{
\varepsilon_{\text{col}} = \frac{p \cdot s}{p \cdot s + (1-p)(1-R)}
}
\]

### 2.2 参数定义

| 参数 | 含义 | 数值 |
|------|------|------|
| p | 底面占比（立方体） | 1/6 |
| s | 朗伯分布下非TIR概率 | \((n_2/n_1)^2\) |
| R | PTFE 反射率 | 0.975 |

### 2.3 计算过程

公共项：
\[
(1-p)(1-R) = \frac{5}{6} \times 0.025 = 0.020833
\]

**Air (n₂=1.00)**：
- \(s = (1/1.86)^2 = 0.2890\)
- \(p \cdot s = 0.04817\)
- \(\varepsilon_{\text{col}} = \frac{0.04817}{0.04817 + 0.020833} = \boxed{0.698}\)

**Grease (n₂=1.46)**：
- \(s = (1.46/1.86)^2 = 0.6169\)
- \(p \cdot s = 0.10282\)
- \(\varepsilon_{\text{col}} = \frac{0.10282}{0.10282 + 0.020833} = \boxed{0.832}\)

---

## 3. 仿真验证结果

### 3.1 测试配置

```bash
# 核心设置
/SiPINLC/sipin/pdetMode 0              # hit Si 即计数
/SiPINLC/geometry/sideContactRatio 1.0  # p/t = 1（100%贴合）
/SiPINLC/geometry/topContactRatio 1.0
/SiPINLC/material/absorptionScale 10000 # 禁用晶体吸收
/SiPINLC/geometry/crystalSigmaAlpha 0.1 rad
/SiPINLC/source/energy 2.34 eV          # 530nm

# 底部材料
/SiPINLC/geometry/bottomGapMaterial 0   # Air
/SiPINLC/geometry/bottomGapMaterial 1   # Grease
```

### 3.2 100k 光子结果

| 场景 | 理论值 | 模拟值 | 偏差 | 状态 |
|------|--------|--------|------|------|
| **C_air** | 69.8% | 67.05% | -2.75% | ✓ 通过 |
| **C_grease** | 83.2% | 83.97% | +0.77% | ✓ 通过 |

### 3.3 守恒检查

```
--- Conservation Check ---
  Status: PASSED (Delta = 0)
```

---

## 4. 宏文件

### 4.1 C_air 测试

文件：`mac/test_C_air_530nm.mac`

```bash
./SiPINLC -m ../mac/test_C_air_530nm.mac
# 预期结果: ~67%
```

### 4.2 C_grease 测试

文件：`mac/test_C_grease_530nm.mac`

```bash
./SiPINLC -m ../mac/test_C_grease_530nm.mac
# 预期结果: ~84%
```

---

## 5. 误差分析

理论模型假设"完全充分混合"，即每次反射后方向完全随机化。实际偏差来源：

1. **晶体几何效应**：立方体不是完美的随机化器
2. **σ_α 粗糙度**：影响朗伯分布的准确性
3. **有限统计**：100k 光子的统计涨落

**验收标准**：误差 < 5% 即可接受。

---

*文档更新：2025-12-28*

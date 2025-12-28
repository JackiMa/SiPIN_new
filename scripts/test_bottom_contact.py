#!/usr/bin/env python3
"""
测试底面贴合概率 q 的效果
验证 crystal → sc_bottom_gap 边界的正确处理

场景：
- 无 grease
- 光子从晶体中心向下发射
- 扫描 q = 0, 0.5, 1.0

理论预测：
- q=0: 光子经历 GAGG→Air (TIR 很严重)，然后 Air→Si
- q=1: 光子直接用 GAGG→Si TMM（无 TIR）
"""

import os
import subprocess
import pandas as pd

BUILD_DIR = "/home/wsl2/myGeant4/SiPINLC/build"
MAC_DIR = "/home/wsl2/myGeant4/SiPINLC/macros"
N_PHOTONS = 10000

# 场景定义
SCENARIOS = {
    "q0": {"q": 0.0, "desc": "不贴合 (GAGG→Air→Si)"},
    "q05": {"q": 0.5, "desc": "50% 贴合"},
    "q1": {"q": 1.0, "desc": "完全贴合 (GAGG→Si)"},
}

def create_mac(name, cfg):
    """生成宏文件"""
    content = f"""# ============================================================================
# 底面贴合测试: q={cfg['q']} ({cfg['desc']})
# ============================================================================

# --- 几何设置（无 grease，有底部空气层）---
/SiPINLC/geometry/greaseThickness 0.0 mm
/SiPINLC/geometry/bottomAirGap 10 um
/SiPINLC/sipin/bottomContactRatio {cfg['q']}
/SiPINLC/geometry/topAirGap 0.1 mm
/SiPINLC/geometry/sideGap 0.1 mm

# --- 晶体表面粗糙度 = 0（保持理论假设）---
/SiPINLC/geometry/crystalSigmaAlpha 0.0 rad

# --- 吸收长度缩放 ×100（弱化晶体吸收）---
/SiPINLC/material/absorptionScale 100

# --- SiPIN 模型：pdetMode=2（CSV 查表）---
/SiPINLC/sipin/pdetMode 2
/SiPINLC/sipin/iqe 0.9739
/SiPINLC/sipin/maxInterfaceHits 100000

# --- 侧面贴合 = 0（不启用）---
/SiPINLC/geometry/sideContactRatio 0.0

# --- 壁面设置（朗伯 R=1，理想反射）---
/SiPINLC/sanity/wallModel 2
/SiPINLC/sanity/wallReflectivity 1.0
/SiPINLC/sanity/wallApplySide true
/SiPINLC/sanity/wallApplyTop true

# --- 初始化 ---
/run/initialize

# --- 光子发射（晶体中心，各向同性，550nm = 2.254eV）---
/gun/particle opticalphoton
/gun/energy 2.254 eV
/gun/position 0 0 -10.19 mm

/run/beamOn {N_PHOTONS}
"""
    mac_path = os.path.join(MAC_DIR, f"test_bottom_q_{name}.mac")
    with open(mac_path, 'w') as f:
        f.write(content)
    return mac_path

def run_scenario(name, cfg):
    """运行一个场景"""
    mac_path = create_mac(name, cfg)
    csv_path = os.path.join(BUILD_DIR, "run_data.csv")
    
    if os.path.exists(csv_path):
        os.remove(csv_path)
    
    cmd = f"cd {BUILD_DIR} && ./SiPINLC -m {mac_path}"
    result = subprocess.run(cmd, shell=True, capture_output=True, text=True)
    
    if os.path.exists(csv_path):
        df = pd.read_csv(csv_path)
        if len(df) > 0:
            row = df.iloc[0]
            return {
                "detected": int(row.get("Photon Hit si", 0)),
                "crystal_abs": int(row.get("Escaped_CrystalAbsorbed", 0)),
                "top_air": int(row.get("Escaped_TopAir", 0)),
                "side_air": int(row.get("Escaped_SideAir", 0)),
                "ptfe": int(row.get("Escaped_PTFE", 0)),
                "other": int(row.get("Escaped_Other", 0)),
                "loss_iqe": int(row.get("Loss_IQE", 0)),
            }
    return None

def main():
    print("=" * 80)
    print("底面贴合概率 q 测试")
    print("=" * 80)
    print()
    
    results = []
    
    for name, cfg in SCENARIOS.items():
        print(f"运行场景 {name} (q={cfg['q']})...", end=" ", flush=True)
        res = run_scenario(name, cfg)
        if res:
            res["scenario"] = name
            res["q"] = cfg["q"]
            res["desc"] = cfg["desc"]
            res["total"] = res["detected"] + res["crystal_abs"] + res["top_air"] + res["side_air"] + res["ptfe"] + res["other"] + res["loss_iqe"]
            res["eff"] = res["detected"] / N_PHOTONS
            results.append(res)
            print(f"探测率 = {res['eff']*100:.1f}%, IQE损失 = {res['loss_iqe']}")
        else:
            print("失败!")
    
    print()
    print("=" * 80)
    print("结果汇总")
    print("=" * 80)
    
    # 表头
    print(f"{'场景':<8} {'q':>4} {'探测':>7} {'IQE损失':>8} {'晶体吸收':>8} {'PTFE':>6} {'其他':>6} {'总计':>6} {'探测率':>8}")
    print("-" * 80)
    
    for r in results:
        print(f"{r['scenario']:<8} {r['q']:>4.1f} {r['detected']:>7} {r['loss_iqe']:>8} {r['crystal_abs']:>8} {r['ptfe']:>6} {r['other']:>6} {r['total']:>6} {r['eff']*100:>7.1f}%")
    
    print()
    print("=" * 80)
    print("详细光子去向表格")
    print("=" * 80)
    
    for r in results:
        print(f"\n### 场景 {r['scenario']} (q={r['q']}, {r['desc']})")
        print(f"| 去向 | 数量 | 比例 |")
        print(f"|------|------|------|")
        print(f"| 探测到 (hit Si) | {r['detected']} | {r['detected']/N_PHOTONS*100:.1f}% |")
        print(f"| IQE 损失 | {r['loss_iqe']} | {r['loss_iqe']/N_PHOTONS*100:.1f}% |")
        print(f"| 晶体自吸收 | {r['crystal_abs']} | {r['crystal_abs']/N_PHOTONS*100:.1f}% |")
        print(f"| PTFE 吸收 | {r['ptfe']} | {r['ptfe']/N_PHOTONS*100:.1f}% |")
        print(f"| 其他 | {r['other']} | {r['other']/N_PHOTONS*100:.1f}% |")
        print(f"| **总计** | **{r['total']}** | **{r['total']/N_PHOTONS*100:.1f}%** |")
    
    print()
    print("=" * 80)
    print("分析")
    print("=" * 80)
    
    if len(results) >= 3:
        q0_eff = results[0]["eff"]
        q05_eff = results[1]["eff"]
        q1_eff = results[2]["eff"]
        
        print(f"q=0 探测率: {q0_eff*100:.1f}%")
        print(f"q=0.5 探测率: {q05_eff*100:.1f}%")
        print(f"q=1 探测率: {q1_eff*100:.1f}%")
        print()
        
        # 检查 q=0.5 是否接近 q=0 和 q=1 的平均值
        expected_q05 = (q0_eff + q1_eff) / 2
        print(f"q=0.5 理论预期 (q=0 和 q=1 的平均): {expected_q05*100:.1f}%")
        print(f"q=0.5 实测与理论差异: {abs(q05_eff - expected_q05)*100:.1f}%")
        
        if abs(q05_eff - expected_q05) < 0.05:  # 5% 误差范围
            print("✓ q 参数线性响应验证通过!")
        else:
            print("⚠ q 参数响应可能有问题")

if __name__ == "__main__":
    main()


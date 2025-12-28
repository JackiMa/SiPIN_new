#!/usr/bin/env python3
"""
运行 analytic_check2 的所有场景 (A/B/C × Air/Grease)
并输出光子去向表格用于验证

理论预测（n1=1.86 GAGG）:
- A (镜面 R=1): Air=0.157, Grease=0.381
- B (朗伯 R=1): Air→1, Grease→1
- C (朗伯 R=0.975): Air=0.698, Grease=0.832
"""

import os
import subprocess
import pandas as pd

BUILD_DIR = "/home/wsl2/myGeant4/SiPINLC/build"
MAC_DIR = "/home/wsl2/myGeant4/SiPINLC/macros"
N_PHOTONS = 10000

# 场景定义
SCENARIOS = {
    "A_air": {"wall_model": 1, "wall_R": 1.0, "grease": 0.0, "theory": 0.157},
    "A_grease": {"wall_model": 1, "wall_R": 1.0, "grease": 0.1, "theory": 0.381},
    "B_air": {"wall_model": 2, "wall_R": 1.0, "grease": 0.0, "theory": 1.0},
    "B_grease": {"wall_model": 2, "wall_R": 1.0, "grease": 0.1, "theory": 1.0},
    "C_air": {"wall_model": 2, "wall_R": 0.975, "grease": 0.0, "theory": 0.698},
    "C_grease": {"wall_model": 2, "wall_R": 0.975, "grease": 0.1, "theory": 0.832},
}

def create_mac(name, cfg):
    """生成宏文件"""
    wall_type = "镜面" if cfg["wall_model"] == 1 else "朗伯"
    grease_desc = f"{cfg['grease']*1000:.0f}um" if cfg['grease'] > 0 else "无"
    
    content = f"""# ============================================================================
# Analytic Check 场景 {name}: {wall_type} R={cfg['wall_R']}, Grease={grease_desc}
# 理论预测: ε_col ≈ {cfg['theory']:.3f}
# ============================================================================

# --- 几何设置（initialize 之前）---
/SiPINLC/geometry/greaseThickness {cfg['grease']} mm
/SiPINLC/geometry/bottomAirGap 10 um
/SiPINLC/geometry/topAirGap 0.1 mm
/SiPINLC/geometry/sideGap 0.1 mm

# --- 晶体表面粗糙度 = 0（保持理论假设：只有边界反射影响）---
/SiPINLC/geometry/crystalSigmaAlpha 0.0 rad

# --- 吸收长度缩放 ×100（极度弱化晶体吸收，接近无吸收）---
/SiPINLC/material/absorptionScale 100

# --- SiPIN 模型：pdetMode=0（hit Si 就计数+kill）---
/SiPINLC/sipin/pdetMode 0
/SiPINLC/sipin/maxInterfaceHits 100000

# --- 侧面贴合 = 0（不启用）---
/SiPINLC/geometry/sideContactRatio 0.0

# --- 壁面设置 ---
/SiPINLC/sanity/wallModel {cfg['wall_model']}
/SiPINLC/sanity/wallReflectivity {cfg['wall_R']}
/SiPINLC/sanity/wallApplySide true
/SiPINLC/sanity/wallApplyTop true

# --- 初始化 ---
/run/initialize

# --- 光子发射（晶体中心，各向同性，550nm = 2.254eV）---
# 晶体位置：sipin_top + bottomAirGap + crystalZ/2 ≈ -12.7 + 0.01 + 2.5 = -10.19 mm
# 根据几何输出：晶体 z 范围约 -12.69 到 -7.69 mm，中心约 -10.19 mm
/gun/particle opticalphoton
/gun/energy 2.254 eV
/gun/position 0 0 -10.19 mm

/run/beamOn {N_PHOTONS}
"""
    mac_path = os.path.join(MAC_DIR, f"analytic_{name}.mac")
    with open(mac_path, 'w') as f:
        f.write(content)
    return mac_path

def run_scenario(name, cfg):
    """运行一个场景"""
    mac_path = create_mac(name, cfg)
    csv_path = os.path.join(BUILD_DIR, "run_data.csv")
    
    if os.path.exists(csv_path):
        os.remove(csv_path)
    
    # 使用多线程模式（已修复统计合并问题）
    cmd = f"cd {BUILD_DIR} && ./SiPINLC -m {mac_path} -t 4"
    result = subprocess.run(cmd, shell=True, capture_output=True, text=True)
    
    if os.path.exists(csv_path):
        df = pd.read_csv(csv_path)
        if len(df) > 0:
            row = df.iloc[0]
            return {
                "scint_generated": int(row.get("Scintillation Photon Count", 0)),
                "cherenkov_generated": int(row.get("Cherenkov Photon Count", 0)),
                "detected": int(row.get("Photon Hit si", 0)),
                "crystal_abs": int(row.get("Escaped_CrystalAbsorbed", 0)),
                "top_air": int(row.get("Escaped_TopAir", 0)),
                "side_air": int(row.get("Escaped_SideAir", 0)),
                "ptfe": int(row.get("Escaped_PTFE", 0)),
                "grease": int(row.get("Escaped_Grease", 0)),
                "other": int(row.get("Escaped_Other", 0)),
                "loss_iqe": int(row.get("Loss_IQE", 0)),
            }
    return None

def main():
    print("=" * 80)
    print("Analytic Check 2: 理论场景验证")
    print("=" * 80)
    print()
    
    results = []
    
    for name, cfg in SCENARIOS.items():
        print(f"运行场景 {name}...", end=" ", flush=True)
        res = run_scenario(name, cfg)
        if res:
            res["scenario"] = name
            res["theory"] = cfg["theory"]
            res["total"] = res["detected"] + res["crystal_abs"] + res["top_air"] + res["side_air"] + res["ptfe"] + res["other"]
            res["eff"] = res["detected"] / N_PHOTONS
            results.append(res)
            print(f"探测率 = {res['eff']*100:.1f}% (理论: {cfg['theory']*100:.1f}%)")
        else:
            print("失败!")
    
    print()
    print("=" * 100)
    print("光子去向详细表（所有场景）")
    print("=" * 100)
    print()
    
    # 表头
    header = f"{'场景':<12} {'理论':>6} {'实测':>6} {'探测':>6} {'晶体吸':>6} {'顶逃':>5} {'侧逃':>5} {'PTFE':>5} {'Grease':>6} {'IQE损':>5} {'其他':>5} {'总计':>6} {'闭合':>4}"
    print(header)
    print("-" * 110)
    
    for r in results:
        grease = r.get("grease", 0)
        total = r["detected"] + r["crystal_abs"] + r["top_air"] + r["side_air"] + r["ptfe"] + grease + r["other"] + r["loss_iqe"]
        closed = "✓" if abs(total - N_PHOTONS) < 100 else "✗"
        print(f"{r['scenario']:<12} {r['theory']*100:>5.1f}% {r['eff']*100:>5.1f}% {r['detected']:>6} {r['crystal_abs']:>6} {r['top_air']:>5} {r['side_air']:>5} {r['ptfe']:>5} {grease:>6} {r['loss_iqe']:>5} {r['other']:>5} {total:>6} {closed:>4}")
    
    print()
    print("=" * 100)
    print("各场景详细分解")
    print("=" * 100)
    
    for r in results:
        grease = r.get("grease", 0)
        total = r["detected"] + r["crystal_abs"] + r["top_air"] + r["side_air"] + r["ptfe"] + grease + r["other"] + r["loss_iqe"]
        
        print(f"\n### 场景 {r['scenario']}")
        print(f"理论预测: {r['theory']*100:.1f}% | 实测: {r['eff']*100:.1f}% | 差距: {(r['eff']-r['theory'])*100:+.1f}%")
        print(f"| 去向 | 数量 | 比例 | 说明 |")
        print(f"|------|------|------|------|")
        print(f"| **探测到** | {r['detected']} | {r['detected']/N_PHOTONS*100:.2f}% | 到达SiPIN并被计数 |")
        print(f"| 晶体自吸收 | {r['crystal_abs']} | {r['crystal_abs']/N_PHOTONS*100:.2f}% | 在晶体内被OpAbsorption |")
        print(f"| 顶面逃逸 | {r['top_air']} | {r['top_air']/N_PHOTONS*100:.2f}% | 从顶面空气层逃逸 |")
        print(f"| 侧面逃逸 | {r['side_air']} | {r['side_air']/N_PHOTONS*100:.2f}% | 从侧面空气层逃逸 |")
        print(f"| PTFE吸收 | {r['ptfe']} | {r['ptfe']/N_PHOTONS*100:.2f}% | 被PTFE反射膜吸收 |")
        print(f"| Grease吸收 | {grease} | {grease/N_PHOTONS*100:.2f}% | 在光学耦合剂中被吸收 |")
        print(f"| IQE损失 | {r['loss_iqe']} | {r['loss_iqe']/N_PHOTONS*100:.2f}% | 到达Si但未产生光电子 |")
        print(f"| 未分类 | {r['other']} | {r['other']/N_PHOTONS*100:.2f}% | 需进一步追踪 |")
        print(f"| **统计总计** | {total} | {total/N_PHOTONS*100:.2f}% | 闭合检查 |")

if __name__ == "__main__":
    main()


#!/usr/bin/env python3
"""
扫描侧面贴合率 p 和 底面贴合率 q，分别测试有无 grease
sigma_alpha 固定为 0.1 rad（打破困光）

生成宏文件并运行仿真，收集结果画曲线
"""

import os
import subprocess
import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
from datetime import datetime

# 配置
BUILD_DIR = "/home/wsl2/myGeant4/SiPINLC/build"
MAC_DIR = "/home/wsl2/myGeant4/SiPINLC/macros/scan_pq"
RESULT_DIR = "/home/wsl2/myGeant4/SiPINLC/results/scan_pq"
N_PHOTONS = 10000  # 每次运行的光子数

# 扫描参数
P_VALUES = [0.0, 0.1, 0.3, 0.5, 1.0]
Q_VALUES = [0.0, 0.1, 0.3, 0.5, 1.0]
GREASE_CONFIGS = {
    "no_grease": 0.0,  # mm
    "with_grease": 0.1  # mm
}
SIGMA_ALPHA = 0.1  # rad

def create_mac_file(p, q, grease_mm, grease_name, mac_path):
    """生成宏文件"""
    content = f"""# ============================================================================
# 扫描实验: p={p}, q={q}, grease={grease_name}
# sigma_alpha={SIGMA_ALPHA} rad
# ============================================================================

# --- 几何设置 (在 initialize 之前) ---
/SiPINLC/geometry/greaseThickness {grease_mm} mm
/SiPINLC/geometry/bottomAirGap 10 um
/SiPINLC/geometry/topAirGap 0.1 mm
/SiPINLC/geometry/sideGap 0.1 mm

# --- 晶体表面粗糙度 ---
/SiPINLC/geometry/crystalSigmaAlpha {SIGMA_ALPHA} rad

# --- SiPIN 模型设置 ---
/SiPINLC/sipin/pdetMode 2
/SiPINLC/sipin/iqe 0.9739
/SiPINLC/sipin/bottomContactRatio {q}
/SiPINLC/sipin/specularFraction 1.0
/SiPINLC/sipin/maxInterfaceHits 1000

# --- 侧面贴合概率 ---
/SiPINLC/geometry/sideContactRatio {p}

# --- 壁面设置：理想镜面反射 (R=1) ---
/SiPINLC/sanity/wallModel 1
/SiPINLC/sanity/wallReflectivity 1.0
/SiPINLC/sanity/wallApplySide true
/SiPINLC/sanity/wallApplyTop true

# --- 初始化 ---
/run/initialize

# --- 光子发射 ---
/gun/particle opticalphoton
/gun/energy 2.0 eV
/gun/position 0 0 0 mm

/run/beamOn {N_PHOTONS}
"""
    os.makedirs(os.path.dirname(mac_path), exist_ok=True)
    with open(mac_path, 'w') as f:
        f.write(content)
    return mac_path

def run_simulation(mac_path):
    """运行仿真并返回结果"""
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
                "detected": row.get("Photon Hit si", 0),
                "loss_iqe": row.get("Loss_IQE", 0),
                "crystal_abs": row.get("Escaped_CrystalAbsorbed", 0),
                "ptfe": row.get("Escaped_PTFE", 0),
                "other": row.get("Escaped_Other", 0),
            }
    return None

def main():
    os.makedirs(MAC_DIR, exist_ok=True)
    os.makedirs(RESULT_DIR, exist_ok=True)
    
    results = []
    
    # 1. 扫描 p（固定 q=0）
    print("=== 扫描侧面贴合率 p (q=0) ===")
    for grease_name, grease_mm in GREASE_CONFIGS.items():
        for p in P_VALUES:
            mac_name = f"scan_p{p:.1f}_q0_{grease_name}.mac"
            mac_path = os.path.join(MAC_DIR, mac_name)
            create_mac_file(p, 0.0, grease_mm, grease_name, mac_path)
            
            print(f"  Running: p={p}, q=0, {grease_name}...", end=" ", flush=True)
            res = run_simulation(mac_path)
            if res:
                res.update({"p": p, "q": 0.0, "grease": grease_name})
                results.append(res)
                print(f"detected={res['detected']}")
            else:
                print("FAILED")
    
    # 2. 扫描 q（固定 p=0，且无 grease 才有意义）
    print("\n=== 扫描底面贴合率 q (p=0, no_grease) ===")
    for q in Q_VALUES:
        mac_name = f"scan_p0_q{q:.1f}_no_grease.mac"
        mac_path = os.path.join(MAC_DIR, mac_name)
        create_mac_file(0.0, q, 0.0, "no_grease", mac_path)
        
        print(f"  Running: p=0, q={q}, no_grease...", end=" ", flush=True)
        res = run_simulation(mac_path)
        if res:
            res.update({"p": 0.0, "q": q, "grease": "no_grease"})
            results.append(res)
            print(f"detected={res['detected']}")
        else:
            print("FAILED")
    
    # 保存结果
    df = pd.DataFrame(results)
    csv_path = os.path.join(RESULT_DIR, "scan_pq_results.csv")
    df.to_csv(csv_path, index=False)
    print(f"\n结果保存到: {csv_path}")
    
    # 画图
    plot_results(df)

def plot_results(df):
    """画扫描结果曲线"""
    fig, axes = plt.subplots(1, 2, figsize=(14, 5))
    
    # 图1: p 扫描（q=0）
    ax1 = axes[0]
    for grease in ["no_grease", "with_grease"]:
        subset = df[(df["q"] == 0.0) & (df["grease"] == grease)]
        if len(subset) > 0:
            subset = subset.sort_values("p")
            label = "No Grease" if grease == "no_grease" else "With Grease"
            eff = subset["detected"] / N_PHOTONS * 100
            ax1.plot(subset["p"], eff, 'o-', label=label, linewidth=2, markersize=8)
    
    ax1.set_xlabel("Side Contact Ratio (p)", fontsize=12)
    ax1.set_ylabel("Detection Efficiency (%)", fontsize=12)
    ax1.set_title(f"Effect of Side Contact Ratio p\n(sigma_alpha={SIGMA_ALPHA}, q=0)", fontsize=14)
    ax1.legend(fontsize=11)
    ax1.grid(True, alpha=0.3)
    ax1.set_xlim(-0.05, 1.05)
    
    # 图2: q 扫描（p=0, no grease）
    ax2 = axes[1]
    subset = df[(df["p"] == 0.0) & (df["grease"] == "no_grease")]
    if len(subset) > 0:
        subset = subset.sort_values("q")
        eff = subset["detected"] / N_PHOTONS * 100
        ax2.plot(subset["q"], eff, 'o-', color='tab:green', linewidth=2, markersize=8)
    
    ax2.set_xlabel("Bottom Contact Ratio (q)", fontsize=12)
    ax2.set_ylabel("Detection Efficiency (%)", fontsize=12)
    ax2.set_title(f"Effect of Bottom Contact Ratio q\n(sigma_alpha={SIGMA_ALPHA}, p=0, no grease)", fontsize=14)
    ax2.grid(True, alpha=0.3)
    ax2.set_xlim(-0.05, 1.05)
    
    plt.tight_layout()
    fig_path = os.path.join(RESULT_DIR, "scan_pq_curves.png")
    plt.savefig(fig_path, dpi=150)
    print(f"曲线图保存到: {fig_path}")
    plt.close()

if __name__ == "__main__":
    main()






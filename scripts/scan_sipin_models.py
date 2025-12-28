#!/usr/bin/env python3
"""
对比扫描：Air vs Grease, S3590-09 vs S3590-08
忽略 q 参数（设为 0）
"""

import subprocess
import os
import re
from pathlib import Path

BUILD_DIR = Path("/home/wsl2/myGeant4/SiPINLC/build")
EXECUTABLE = BUILD_DIR / "SiPINLC"
MAC_DIR = BUILD_DIR / "scan_macs"
RESULTS_FILE = BUILD_DIR / "scan_sipin_models.csv"

# 扫描参数
PT_VALUES = [0.0, 0.5, 1.0]           # p=t 贴合比例
BOTTOM_GAP_MATERIALS = [0, 1]          # 0=Air, 1=Grease
SIPIN_MODELS = [0, 1]                  # 0=S3590-09, 1=S3590-08
SIGMA = 0.1
N_PHOTONS = 30000

def generate_mac(pt, bottom_gap, sipin_model, mac_path):
    content = f"""# Auto-generated scan macro
/run/numberOfThreads 16
/run/initialize

/SiPINLC/sipin/pdetMode 2
/SiPINLC/sipin/model {sipin_model}
/SiPINLC/geometry/bottomGapMaterial {bottom_gap}
/SiPINLC/sipin/bottomContactRatio 0.0
/SiPINLC/geometry/sideContactRatio {pt}
/SiPINLC/geometry/topContactRatio {pt}
/SiPINLC/material/absorptionScale 10000.0
/SiPINLC/geometry/crystalSigmaAlpha {SIGMA} rad
/SiPINLC/sanity/wallModel 0
/SiPINLC/geometry/rebuild

/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.34 eV
/SiPINLC/source/position 0 0 0 mm
/SiPINLC/source/isotropic true

/run/beamOn {N_PHOTONS}
"""
    with open(mac_path, 'w') as f:
        f.write(content)

def run_simulation(mac_path):
    result = subprocess.run(
        [str(EXECUTABLE), "-m", str(mac_path)],
        capture_output=True, text=True, cwd=str(BUILD_DIR)
    )
    output = result.stdout + result.stderr
    
    match = re.search(r'Light Collection Efficiency:\s+([\d.]+)\s*%', output)
    lce = float(match.group(1)) if match else -1
    
    match = re.search(r'IQE Loss:\s+(\d+)', output)
    iqe_loss = int(match.group(1)) if match else -1
    
    match = re.search(r'Detected:\s+(\d+)', output)
    detected = int(match.group(1)) if match else -1
    
    return lce, iqe_loss, detected

def main():
    MAC_DIR.mkdir(exist_ok=True)
    
    with open(RESULTS_FILE, 'w') as f:
        f.write("pt,bottomGap,sipinModel,LCE_percent,IQE_loss,Detected\n")
    
    total = len(PT_VALUES) * len(BOTTOM_GAP_MATERIALS) * len(SIPIN_MODELS)
    count = 0
    
    gap_names = {0: "Air", 1: "Grease"}
    model_names = {0: "S3590-09", 1: "S3590-08"}
    
    print(f"开始扫描，共 {total} 个参数点...")
    print(f"p=t: {PT_VALUES}")
    print(f"底层: Air (0) / Grease (1)")
    print(f"SiPIN: S3590-09 (0) / S3590-08 (1)")
    print("-" * 80)
    
    results = []
    
    for pt in PT_VALUES:
        for bottom_gap in BOTTOM_GAP_MATERIALS:
            for sipin_model in SIPIN_MODELS:
                count += 1
                mac_name = f"scan_pt{pt:.1f}_gap{bottom_gap}_model{sipin_model}.mac"
                mac_path = MAC_DIR / mac_name
                
                gap_name = gap_names[bottom_gap]
                model_name = model_names[sipin_model]
                
                print(f"[{count}/{total}] p=t={pt}, {gap_name}, {model_name} ... ", end="", flush=True)
                
                generate_mac(pt, bottom_gap, sipin_model, mac_path)
                lce, iqe_loss, detected = run_simulation(mac_path)
                
                print(f"LCE={lce:.2f}%")
                
                with open(RESULTS_FILE, 'a') as f:
                    f.write(f"{pt},{bottom_gap},{sipin_model},{lce},{iqe_loss},{detected}\n")
                
                results.append((pt, gap_name, model_name, lce))
    
    print("-" * 80)
    print(f"扫描完成！结果保存到: {RESULTS_FILE}")
    
    # 打印摘要表格
    print("\n=== 结果摘要 (LCE %) ===")
    print(f"{'p=t':>6} | {'Air+S3590-09':>14} {'Air+S3590-08':>14} | {'Grease+S3590-09':>16} {'Grease+S3590-08':>16}")
    print("-" * 80)
    
    # 按 pt 分组
    from collections import defaultdict
    grouped = defaultdict(dict)
    for pt, gap_name, model_name, lce in results:
        key = f"{gap_name}+{model_name}"
        grouped[pt][key] = lce
    
    for pt in sorted(grouped.keys()):
        data = grouped[pt]
        a09 = data.get("Air+S3590-09", 0)
        a08 = data.get("Air+S3590-08", 0)
        g09 = data.get("Grease+S3590-09", 0)
        g08 = data.get("Grease+S3590-08", 0)
        print(f"{pt:>6.1f} | {a09:>14.2f} {a08:>14.2f} | {g09:>16.2f} {g08:>16.2f}")

if __name__ == "__main__":
    main()


#!/usr/bin/env python3
"""
完整参数扫描：p=t, q, pdetMode 对光收集效率的影响
"""

import subprocess
import os
import re
from pathlib import Path

# 配置（默认基于当前工程目录；可用环境变量覆盖）
#
# - SIPINLC_BUILD_DIR: 指定 build 目录（需包含可执行文件 SiPINLC）
# - SIPINLC_SCAN_FULL_RESULTS_FILE: 指定输出 CSV 路径
PROJECT_ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = Path(os.environ.get("SIPINLC_BUILD_DIR", str(PROJECT_ROOT / "build"))).expanduser().resolve()
EXECUTABLE = BUILD_DIR / "SiPINLC"
MAC_DIR = BUILD_DIR / "scan_macs"
RESULTS_FILE = Path(
    os.environ.get("SIPINLC_SCAN_FULL_RESULTS_FILE", str(BUILD_DIR / "scan_full_results.csv"))
).expanduser().resolve()

# 扫描参数
PT_VALUES = [0.0, 0.5, 1.0]        # p=t 贴合比例
Q_VALUES = [0.0, 0.5, 1.0]         # q 底面贴合比例
PDET_MODES = [0, 2]                # 0=直接探测, 2=TMM
SIGMA = 0.1                        # 固定 sigma
N_PHOTONS = 30000

def generate_mac(pt, q, pdet_mode, mac_path):
    content = f"""# Auto-generated scan macro
/run/numberOfThreads 16
/run/initialize

/SiPINLC/sipin/pdetMode {pdet_mode}
/SiPINLC/geometry/bottomGapMaterial 0
/SiPINLC/sipin/bottomContactRatio {q}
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
    
    match = re.search(r'PTFE Absorbed:\s+(\d+)', output)
    ptfe = int(match.group(1)) if match else -1
    
    return lce, iqe_loss, ptfe

def main():
    print(f"[scan_full_parameters] PROJECT_ROOT = {PROJECT_ROOT}")
    print(f"[scan_full_parameters] BUILD_DIR     = {BUILD_DIR}")
    print(f"[scan_full_parameters] EXECUTABLE    = {EXECUTABLE}")
    print(f"[scan_full_parameters] RESULTS_FILE  = {RESULTS_FILE}")
    if not EXECUTABLE.exists():
        raise FileNotFoundError(f"SiPINLC executable not found: {EXECUTABLE}")

    MAC_DIR.mkdir(exist_ok=True)
    
    RESULTS_FILE.parent.mkdir(parents=True, exist_ok=True)
    with open(RESULTS_FILE, 'w') as f:
        f.write("pt,q,pdetMode,LCE_percent,IQE_loss,PTFE_absorbed\n")
    
    total = len(PT_VALUES) * len(Q_VALUES) * len(PDET_MODES)
    count = 0
    
    print(f"开始扫描，共 {total} 个参数点...")
    print(f"p=t: {PT_VALUES}")
    print(f"q: {Q_VALUES}")
    print(f"pdetMode: {PDET_MODES}")
    print("-" * 70)
    
    results = []
    
    for pt in PT_VALUES:
        for q in Q_VALUES:
            for pdet_mode in PDET_MODES:
                count += 1
                mac_name = f"scan_pt{pt:.1f}_q{q:.1f}_pdet{pdet_mode}.mac"
                mac_path = MAC_DIR / mac_name
                
                print(f"[{count}/{total}] p=t={pt}, q={q}, pdetMode={pdet_mode} ... ", end="", flush=True)
                
                generate_mac(pt, q, pdet_mode, mac_path)
                lce, iqe_loss, ptfe = run_simulation(mac_path)
                
                print(f"LCE={lce:.2f}%, IQE_loss={iqe_loss}")
                
                with open(RESULTS_FILE, 'a') as f:
                    f.write(f"{pt},{q},{pdet_mode},{lce},{iqe_loss},{ptfe}\n")
                
                results.append((pt, q, pdet_mode, lce, iqe_loss))
    
    print("-" * 70)
    print(f"扫描完成！结果保存到: {RESULTS_FILE}")
    
    # 打印摘要表格
    print("\n=== 结果摘要 (LCE %) ===")
    print(f"{'p=t':>6} {'q':>6} {'pdet=0':>10} {'pdet=2':>10} {'Δ':>8}")
    
    # 按 pt, q 分组
    from collections import defaultdict
    grouped = defaultdict(dict)
    for pt, q, pdet_mode, lce, _ in results:
        grouped[(pt, q)][pdet_mode] = lce
    
    for (pt, q), modes in sorted(grouped.items()):
        lce0 = modes.get(0, 0)
        lce2 = modes.get(2, 0)
        delta = lce2 - lce0
        print(f"{pt:>6.1f} {q:>6.1f} {lce0:>10.2f} {lce2:>10.2f} {delta:>+8.2f}")

if __name__ == "__main__":
    main()


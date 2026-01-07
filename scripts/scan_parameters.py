#!/usr/bin/env python3
"""
参数扫描脚本：扫描 p, t, crystalSigmaAlpha 对光收集效率的影响
"""

import subprocess
import os
import re
import itertools
from pathlib import Path

# 配置（默认基于当前工程目录；可用环境变量覆盖，方便在不同机器/目录复现）
#
# - SIPINLC_BUILD_DIR: 指定 build 目录（需包含可执行文件 SiPINLC）
# - SIPINLC_SCAN_RESULTS_FILE: 指定输出 CSV 路径（默认写到 build 目录）
PROJECT_ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = Path(os.environ.get("SIPINLC_BUILD_DIR", str(PROJECT_ROOT / "build"))).expanduser().resolve()
EXECUTABLE = BUILD_DIR / "SiPINLC"
MAC_DIR = BUILD_DIR / "scan_macs"
RESULTS_FILE = Path(
    os.environ.get("SIPINLC_SCAN_RESULTS_FILE", str(BUILD_DIR / "scan_results.csv"))
).expanduser().resolve()

# 扫描参数（粗扫描，假设 p=t）
PT_VALUES = [0.0, 0.25, 0.5, 0.75, 1.0]  # 贴合比例 (p=t)
SIGMA_VALUES = [0.05, 0.1, 0.2]  # 晶体表面粗糙度 (rad)，避免 sigma=0

# 固定参数
N_PHOTONS = 30000  # 每个点的光子数（粗扫描用较少光子）
BOTTOM_GAP = 0  # 0=Air, 1=Grease

def generate_mac(p, t, sigma, mac_path):
    """生成宏文件"""
    content = f"""# Auto-generated scan macro
/run/numberOfThreads 16
/run/initialize

# 参数设置
/SiPINLC/sipin/pdetMode 0
/SiPINLC/geometry/bottomGapMaterial {BOTTOM_GAP}
/SiPINLC/geometry/sideContactRatio {p}
/SiPINLC/geometry/topContactRatio {t}
/SiPINLC/material/absorptionScale 10000.0
/SiPINLC/geometry/crystalSigmaAlpha {sigma} rad
/SiPINLC/sanity/wallModel 0
/SiPINLC/geometry/rebuild

# 光源设置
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
    """运行模拟并提取结果"""
    result = subprocess.run(
        [str(EXECUTABLE), "-m", str(mac_path)],
        capture_output=True,
        text=True,
        cwd=str(BUILD_DIR)
    )
    
    output = result.stdout + result.stderr
    
    # 提取光收集效率
    match = re.search(r'Light Collection Efficiency:\s+([\d.]+)\s*%', output)
    if match:
        lce = float(match.group(1))
    else:
        lce = -1
    
    # 提取 PTFE 吸收
    match = re.search(r'PTFE Absorbed:\s+(\d+)', output)
    ptfe = int(match.group(1)) if match else -1
    
    # 提取 Escaped World
    match = re.search(r'\(to World:\s+(\d+)\)', output)
    world = int(match.group(1)) if match else -1
    
    return lce, ptfe, world

def main():
    print(f"[scan_parameters] PROJECT_ROOT = {PROJECT_ROOT}")
    print(f"[scan_parameters] BUILD_DIR     = {BUILD_DIR}")
    print(f"[scan_parameters] EXECUTABLE    = {EXECUTABLE}")
    print(f"[scan_parameters] RESULTS_FILE  = {RESULTS_FILE}")
    if not EXECUTABLE.exists():
        raise FileNotFoundError(f"SiPINLC executable not found: {EXECUTABLE}")

    # 创建宏目录
    MAC_DIR.mkdir(exist_ok=True)
    
    # 写入结果文件头
    RESULTS_FILE.parent.mkdir(parents=True, exist_ok=True)
    with open(RESULTS_FILE, 'w') as f:
        f.write("p,t,sigma_rad,LCE_percent,PTFE_absorbed,Escaped_World\n")
    
    # 计算总任务数（假设 p=t）
    total = len(PT_VALUES) * len(SIGMA_VALUES)
    count = 0
    
    print(f"开始扫描，共 {total} 个参数点...")
    print(f"p=t 值: {PT_VALUES}")
    print(f"sigma 值: {SIGMA_VALUES}")
    print("-" * 60)
    
    results = []
    
    for pt, sigma in itertools.product(PT_VALUES, SIGMA_VALUES):
        p = t = pt  # 假设 p = t
        count += 1
        mac_name = f"scan_pt{pt:.2f}_s{sigma:.2f}.mac"
        mac_path = MAC_DIR / mac_name
        
        print(f"[{count}/{total}] p=t={pt}, sigma={sigma} rad ... ", end="", flush=True)
        
        generate_mac(p, t, sigma, mac_path)
        lce, ptfe, world = run_simulation(mac_path)
        
        print(f"LCE={lce:.2f}%")
        
        # 保存结果
        with open(RESULTS_FILE, 'a') as f:
            f.write(f"{p},{t},{sigma},{lce},{ptfe},{world}\n")
        
        results.append((pt, sigma, lce))
    
    print("-" * 60)
    print(f"扫描完成！结果保存到: {RESULTS_FILE}")
    
    # 打印摘要
    print("\n=== 结果摘要 ===")
    print(f"{'p=t':>8} {'sigma':>8} {'LCE(%)':>10}")
    for pt, sigma, lce in results:
        print(f"{pt:>8.2f} {sigma:>8.2f} {lce:>10.2f}")

if __name__ == "__main__":
    main()


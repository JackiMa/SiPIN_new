#!/usr/bin/env python3
"""
验证实验：分离 PTFE 吸收和晶体自吸收对 LCE 的影响

实验矩阵 (2×2×5 = 20 配置，每配置 5 次重复 = 100 组)
- PTFE 反射率: 0.975 (标准) / 1.0 (无吸收)
- 晶体吸收: 1.0 (标准) / 10000 (近乎无吸收)
- Air gap: 1μm, 100μm, 500μm, 1mm, 2mm
"""

import subprocess
import os
import re
import csv
from datetime import datetime
from multiprocessing import Pool, cpu_count
import sys
from pathlib import Path

# 配置
# - SIPINLC_BUILD_DIR: 指定 build 目录（需包含可执行文件 SiPINLC）
# - SIPINLC_VERIFY_ABS_OUTPUT_DIR: 指定输出目录（默认写到当前工程 results/analysis_mega）
PROJECT_ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = Path(os.environ.get("SIPINLC_BUILD_DIR", str(PROJECT_ROOT / "build"))).expanduser().resolve()
EXECUTABLE = BUILD_DIR / "SiPINLC"
N_GAMMA = 5000
N_REPEATS = 1
N_THREADS = max(1, cpu_count() - 1)

# 实验参数
PTFE_REFLECTIVITIES = [0.9, 0.95, 0.975, 1.0]  # 标准 / 无吸收
ABSORPTION_SCALES = [0.1, 1.0, 10000.0]  # 标准 / 近乎无吸收
AIR_GAPS_UM = [1, 100, 500, 1000, 2000]  # μm

def create_macro(ptfe_refl, abs_scale, gap_um, run_id):
    """创建临时 macro 文件"""
    gap_mm = gap_um / 1000.0
    macro = f"""
/run/numberOfThreads 8
/run/initialize
/SiPINLC/sipin/pdetMode 2
/SiPINLC/sipin/model 0
/SiPINLC/geometry/bottomGapMaterial 1
/SiPINLC/geometry/sideContactRatio 0.0
/SiPINLC/geometry/topContactRatio 0.0
/SiPINLC/geometry/topAirGap {gap_mm} mm
/SiPINLC/geometry/sideAirGap {gap_mm} mm
/SiPINLC/geometry/crystalSigmaAlpha 0.3 rad
/SiPINLC/material/absorptionScale {abs_scale}
/SiPINLC/material/ptfeReflectivity {ptfe_refl}
/SiPINLC/sanity/wallModel 0
/SiPINLC/geometry/rebuild
/SiPINLC/source/mode 1
/SiPINLC/source/height 30 mm
/run/beamOn {N_GAMMA}
"""
    mac_path = f"/tmp/verify_abs_{run_id}.mac"
    with open(mac_path, 'w') as f:
        f.write(macro)
    return mac_path

def run_simulation(args):
    """运行单次模拟"""
    ptfe_refl, abs_scale, gap_um, repeat_id = args
    run_id = f"{ptfe_refl}_{abs_scale}_{gap_um}_{repeat_id}"
    
    mac_path = create_macro(ptfe_refl, abs_scale, gap_um, run_id)
    
    try:
        if not EXECUTABLE.exists():
            raise FileNotFoundError(f"SiPINLC executable not found: {EXECUTABLE}")

        result = subprocess.run(
            [str(EXECUTABLE), "-m", mac_path],
            cwd=str(BUILD_DIR),
            capture_output=True,
            text=True,
            timeout=300
        )
        output = result.stdout + result.stderr
        
        # 解析结果
        lce = 0.0
        detected = 0
        ptfe_abs = 0
        crystal_abs = 0
        iqe_loss = 0
        escaped = 0
        generated = 0
        
        for line in output.split('\n'):
            if 'Light Collection Efficiency' in line:
                m = re.search(r'([\d.]+)\s*%', line)
                if m: lce = float(m.group(1))
            elif 'Total Generated:' in line:
                m = re.search(r'(\d+)', line)
                if m: generated = int(m.group(1))
            elif 'Detected:' in line and 'Total' not in line:
                m = re.search(r'(\d+)', line)
                if m: detected = int(m.group(1))
            elif 'PTFE Absorbed:' in line:
                m = re.search(r'(\d+)', line)
                if m: ptfe_abs = int(m.group(1))
            elif 'Crystal Absorbed:' in line:
                m = re.search(r'(\d+)', line)
                if m: crystal_abs = int(m.group(1))
            elif 'IQE Loss:' in line:
                m = re.search(r'(\d+)', line)
                if m: iqe_loss = int(m.group(1))
            elif 'Escaped Other:' in line:
                m = re.search(r'(\d+)', line)
                if m: escaped = int(m.group(1))
        
        return {
            'ptfe_refl': ptfe_refl,
            'abs_scale': abs_scale,
            'gap_um': gap_um,
            'repeat': repeat_id,
            'lce': lce,
            'generated': generated,
            'detected': detected,
            'ptfe_abs': ptfe_abs,
            'crystal_abs': crystal_abs,
            'iqe_loss': iqe_loss,
            'escaped': escaped
        }
    except Exception as e:
        print(f"Error in {run_id}: {e}")
        return None
    finally:
        if os.path.exists(mac_path):
            os.remove(mac_path)

def print_progress(done, total):
    """打印进度条"""
    pct = done * 100 // total
    bar = '█' * (pct // 2) + '░' * (50 - pct // 2)
    sys.stdout.write(f'\r[{bar}] {done}/{total} ({pct}%)')
    sys.stdout.flush()

def main():
    print(f"[verify_absorption] PROJECT_ROOT = {PROJECT_ROOT}")
    print(f"[verify_absorption] BUILD_DIR     = {BUILD_DIR}")
    print(f"[verify_absorption] EXECUTABLE    = {EXECUTABLE}")

    # 生成所有实验参数组合
    experiments = []
    for ptfe_refl in PTFE_REFLECTIVITIES:
        for abs_scale in ABSORPTION_SCALES:
            for gap_um in AIR_GAPS_UM:
                for rep in range(N_REPEATS):
                    experiments.append((ptfe_refl, abs_scale, gap_um, rep))
    
    total = len(experiments)
    print(f"=== 吸收因素验证实验 ===")
    print(f"总实验数: {total}")
    print(f"每组 gamma 数: {N_GAMMA}")
    print(f"并行线程: {N_THREADS}")
    print()
    
    # 并行执行
    results = []
    with Pool(N_THREADS) as pool:
        for i, result in enumerate(pool.imap_unordered(run_simulation, experiments)):
            if result:
                results.append(result)
            print_progress(i + 1, total)
    
    print("\n")
    
    # 保存结果
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_dir = Path(
        os.environ.get("SIPINLC_VERIFY_ABS_OUTPUT_DIR", str(PROJECT_ROOT / "results" / "analysis_mega"))
    ).expanduser().resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    csv_path = output_dir / f"verify_absorption_{timestamp}.csv"
    
    with open(csv_path, 'w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=[
            'ptfe_refl', 'abs_scale', 'gap_um', 'repeat',
            'lce', 'generated', 'detected', 'ptfe_abs', 'crystal_abs', 'iqe_loss', 'escaped'
        ])
        writer.writeheader()
        writer.writerows(results)
    
    print(f"结果保存到: {csv_path}")
    
    # 快速汇总
    print("\n=== 结果汇总 (LCE 均值) ===")
    print(f"{'PTFE':>8} {'Crystal':>10} {'1um':>8} {'100um':>8} {'500um':>8} {'1mm':>8} {'2mm':>8}")
    print("-" * 70)
    
    for ptfe_refl in PTFE_REFLECTIVITIES:
        for abs_scale in ABSORPTION_SCALES:
            ptfe_label = "97.5%" if ptfe_refl == 0.975 else "100%"
            abs_label = "标准" if abs_scale == 1.0 else "禁用"
            
            row = f"{ptfe_label:>8} {abs_label:>10}"
            for gap_um in AIR_GAPS_UM:
                lce_values = [r['lce'] for r in results 
                              if r['ptfe_refl'] == ptfe_refl 
                              and r['abs_scale'] == abs_scale 
                              and r['gap_um'] == gap_um]
                if lce_values:
                    avg_lce = sum(lce_values) / len(lce_values)
                    row += f" {avg_lce:>7.2f}"
                else:
                    row += f" {'N/A':>7}"
            print(row)

if __name__ == "__main__":
    main()


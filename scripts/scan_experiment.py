#!/usr/bin/env python3
"""
实验条件扫描脚本
用于与实际实验结果对照

实验条件：
- p = t = 0, q = 0 (完全不贴合，有 2mm air gap)
- grease / air 耦合
- S3590-08 / S3590-09
- sigma = 0.3 (普通抛光晶体)
- side / top air gap = 2mm
- 662keV gamma 入射
- 从晶体上方 3cm 处发射
- 按晶体投影角度均匀采样
- 1000 个 gamma
"""

import subprocess
import csv
import os
import re
import sys
from datetime import datetime
from concurrent.futures import ProcessPoolExecutor, as_completed
import tempfile
import threading

# ============================================================================
# 配置
# ============================================================================

N_EVENTS = 1000  # 每次运行的 gamma 数量

# CPU 配置
CPU_CORES = os.cpu_count() or 8
THREADS_PER_PROCESS = 2
N_PARALLEL = max(1, CPU_CORES // THREADS_PER_PROCESS)

# 实验条件
EXPERIMENT_CONDITIONS = [
    # (model_name, model_id, gap_name, gap_id)
    ("S3590-09", 0, "air", 0),
    ("S3590-09", 0, "grease", 1),
    ("S3590-08", 1, "air", 0),
    ("S3590-08", 1, "grease", 1),
]

# 固定参数
P_T = 0.0          # 侧面/顶面完全不贴合
Q = 0.0            # 底面完全不贴合
SIGMA = 0.3        # 普通抛光晶体
AIR_GAP = 2.0      # 2mm air gap
SOURCE_HEIGHT = 30  # 3cm

# ============================================================================
# 进度条
# ============================================================================

class ProgressBar:
    def __init__(self, total, prefix="Progress"):
        self.total = total
        self.current = 0
        self.prefix = prefix
        self.lock = threading.Lock()
        self.start_time = datetime.now()
    
    def update(self, suffix=""):
        with self.lock:
            self.current += 1
            pct = self.current / self.total * 100
            elapsed = (datetime.now() - self.start_time).total_seconds()
            eta = elapsed / self.current * (self.total - self.current) if self.current > 0 else 0
            bar_len = 30
            filled = int(bar_len * self.current / self.total)
            bar = "█" * filled + "░" * (bar_len - filled)
            line = f"\r{self.prefix}: |{bar}| {self.current}/{self.total} ({pct:.0f}%) ETA:{int(eta)}s | {suffix}"
            sys.stdout.write(line + " " * 20)
            sys.stdout.flush()
    
    def finish(self):
        elapsed = (datetime.now() - self.start_time).total_seconds()
        print(f"\n✅ Completed in {elapsed:.1f}s")

# ============================================================================
# Macro 模板
# ============================================================================

MACRO_TEMPLATE = """/run/numberOfThreads {nthreads}
/run/initialize

# SiPIN 配置
/SiPINLC/sipin/pdetMode 2
/SiPINLC/sipin/model {model_id}

# 几何配置
/SiPINLC/geometry/bottomGapMaterial {gap_id}
/SiPINLC/geometry/sideContactRatio {p}
/SiPINLC/geometry/topContactRatio {t}
/SiPINLC/sipin/bottomContactRatio {q}

# 2mm air gap (side and top)
/SiPINLC/geometry/topAirGap {airgap} mm
/SiPINLC/geometry/sideAirGap {airgap} mm

# 晶体表面粗糙度
/SiPINLC/geometry/crystalSigmaAlpha {sigma} rad

# 禁用强制壁模型
/SiPINLC/sanity/wallModel 0

# 开启晶体吸收（实验条件）
/SiPINLC/material/absorptionScale 1.0

# 重建几何
/SiPINLC/geometry/rebuild

# 粒子源：实验模式
# 662keV gamma，从上方 3cm 处发射
/SiPINLC/source/mode 1
/SiPINLC/source/height {source_height} mm

/run/beamOn {nevents}
"""

# ============================================================================
# 解析输出
# ============================================================================

def parse_output(output: str) -> dict:
    """解析 Geant4 输出"""
    result = {
        "scint_generated": 0,
        "cherenkov_generated": 0,
        "detected": 0,
        "iqe_loss": 0,
        "ptfe_absorbed": 0,
        "crystal_absorbed": 0,
        "grease_absorbed": 0,
        "escaped_other": 0,
        "total_generated": 0,
        "lce": 0.0,
        "mean_theta": 0.0,
    }
    
    patterns = {
        "scint_generated": r"Scintillation:\s+(\d+)",
        "cherenkov_generated": r"Cherenkov:\s+(\d+)",
        "detected": r"Detected:\s+(\d+)",
        "iqe_loss": r"IQE Loss:\s+(\d+)",
        "ptfe_absorbed": r"PTFE Absorbed:\s+(\d+)",
        "crystal_absorbed": r"Crystal Absorbed:\s+(\d+)",
        "grease_absorbed": r"Grease Absorbed:\s+(\d+)",
        "escaped_other": r"Escaped Other:\s+(\d+)",
        "total_generated": r"Total Generated:\s+(\d+)",
        "lce": r"Light Collection Efficiency:\s+([\d.]+)\s*%",
        "mean_theta": r"Mean Incidence Angle:\s+([\d.]+)\s*deg",
    }
    
    for key, pattern in patterns.items():
        match = re.search(pattern, output)
        if match:
            val = match.group(1)
            result[key] = float(val) if "." in val else int(val)
    
    return result

# ============================================================================
# 单次运行
# ============================================================================

def run_single(params: dict) -> dict:
    """运行单次模拟"""
    model_name = params["model_name"]
    model_id = params["model_id"]
    gap_name = params["gap_name"]
    gap_id = params["gap_id"]
    build_dir = params["build_dir"]
    
    macro = MACRO_TEMPLATE.format(
        nthreads=THREADS_PER_PROCESS,
        model_id=model_id,
        gap_id=gap_id,
        p=P_T,
        t=P_T,
        q=Q,
        sigma=SIGMA,
        airgap=AIR_GAP,
        source_height=SOURCE_HEIGHT,
        nevents=N_EVENTS,
    )
    
    with tempfile.NamedTemporaryFile(mode='w', suffix='.mac', delete=False) as f:
        f.write(macro)
        macro_path = f.name
    
    try:
        result = subprocess.run(
            ["./SiPINLC", "-m", macro_path],
            capture_output=True, text=True, timeout=600,
            cwd=build_dir
        )
        output = result.stdout + result.stderr
        parsed = parse_output(output)
        
        return {
            "model_name": model_name,
            "model_id": model_id,
            "gap_name": gap_name,
            "gap_id": gap_id,
            "p": P_T,
            "t": P_T,
            "q": Q,
            "sigma": SIGMA,
            "airgap_mm": AIR_GAP,
            "source_height_mm": SOURCE_HEIGHT,
            "n_gamma": N_EVENTS,
            "status": "ok",
            **parsed
        }
    except subprocess.TimeoutExpired:
        return {"model_name": model_name, "gap_name": gap_name, "status": "timeout"}
    except Exception as e:
        return {"model_name": model_name, "gap_name": gap_name, "status": f"error: {e}"}
    finally:
        try:
            os.unlink(macro_path)
        except:
            pass

# ============================================================================
# 主函数
# ============================================================================

def main():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    build_dir = os.path.abspath(os.path.join(script_dir, "..", "build"))
    
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_csv = os.path.join(build_dir, "results", f"experiment_scan_{timestamp}.csv")
    os.makedirs(os.path.dirname(output_csv), exist_ok=True)
    
    print("=" * 70)
    print("Experiment Condition Scan")
    print("=" * 70)
    print(f"  Conditions: p=t={P_T}, q={Q}, σ={SIGMA} rad")
    print(f"  Air gap: {AIR_GAP} mm (side & top)")
    print(f"  Source: 662keV gamma from {SOURCE_HEIGHT} mm height")
    print(f"  Events per run: {N_EVENTS}")
    print(f"  Parallel processes: {N_PARALLEL}")
    print(f"  Output: {output_csv}")
    print("=" * 70)
    
    params_list = [
        {
            "model_name": model_name,
            "model_id": model_id,
            "gap_name": gap_name,
            "gap_id": gap_id,
            "build_dir": build_dir,
        }
        for model_name, model_id, gap_name, gap_id in EXPERIMENT_CONDITIONS
    ]
    
    progress = ProgressBar(len(params_list), prefix="Scan")
    results = []
    
    # 并行运行（这里任务少，也可以串行）
    with ProcessPoolExecutor(max_workers=min(N_PARALLEL, len(params_list))) as executor:
        futures = {executor.submit(run_single, p): p for p in params_list}
        for future in as_completed(futures):
            result = future.result()
            results.append(result)
            suffix = f"{result['model_name']}+{result['gap_name']}"
            if result.get('status') == 'ok':
                suffix += f" LCE={result.get('lce', 0):.2f}%"
            progress.update(suffix=suffix)
    
    progress.finish()
    
    # 写入 CSV
    if results and results[0].get('status') == 'ok':
        fieldnames = list(results[0].keys())
        with open(output_csv, "w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=fieldnames)
            writer.writeheader()
            for row in results:
                writer.writerow(row)
        print(f"\nResults saved to: {output_csv}")
    
    # 打印结果表格
    print("\n" + "=" * 70)
    print("RESULTS SUMMARY")
    print("=" * 70)
    print(f"{'Config':<25} {'LCE':>10} {'Scint':>10} {'Detected':>10} {'Crystal Abs':>12}")
    print("-" * 70)
    for r in sorted(results, key=lambda x: (x['model_name'], x['gap_name'])):
        if r.get('status') == 'ok':
            config = f"{r['model_name']} + {r['gap_name']}"
            print(f"{config:<25} {r['lce']:>9.2f}% {r['scint_generated']:>10} {r['detected']:>10} {r['crystal_absorbed']:>12}")
    print("=" * 70)

if __name__ == "__main__":
    main()


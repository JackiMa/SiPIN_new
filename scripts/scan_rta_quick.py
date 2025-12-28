#!/usr/bin/env python3
"""
RTA 参数快速扫描脚本 (Phase 1)
1k 光子，用于验证代码正确性
使用多进程并行运行多个 Geant4 模拟
"""

import subprocess
import csv
import os
import re
import sys
import tempfile
from datetime import datetime
from itertools import product
from concurrent.futures import ProcessPoolExecutor, as_completed
import threading

# ============================================================================
# 配置
# ============================================================================

N_PHOTONS = 1000  # 快速预览

# CPU 配置
CPU_CORES = os.cpu_count() or 8
# 每个 Geant4 进程使用的线程数（2-4 较优）
THREADS_PER_PROCESS = 2
# 并行运行的进程数
N_PARALLEL = max(1, CPU_CORES // THREADS_PER_PROCESS)

# SiPIN 型号
MODELS = [
    {"name": "S3590-09", "id": 0, "has_gagg": True},
    {"name": "S3590-08", "id": 1, "has_gagg": False},
]

# 底部间隙材料
BOTTOM_GAPS = [
    {"name": "air", "id": 0},
    {"name": "grease", "id": 1},
]

# 参数网格（快速版）
PT_VALUES = [0.2, 0.5, 0.8, 1.0]
Q_VALUES = [0.0, 0.5, 1.0]
SIGMA_VALUES = [0.01, 0.1, 0.3]

# ============================================================================
# 进度条（线程安全）
# ============================================================================

class ThreadSafeProgressBar:
    """线程安全的进度条"""
    def __init__(self, total: int, width: int = 40, prefix: str = "Progress"):
        self.total = total
        self.width = width
        self.prefix = prefix
        self.current = 0
        self.start_time = datetime.now()
        self.lock = threading.Lock()
        self.last_suffix = ""
    
    def update(self, step: int = 1, suffix: str = ""):
        with self.lock:
            self.current += step
            if suffix:
                self.last_suffix = suffix
            self._print()
    
    def _print(self):
        percent = self.current / self.total if self.total > 0 else 0
        filled = int(self.width * percent)
        bar = "█" * filled + "░" * (self.width - filled)
        
        elapsed = (datetime.now() - self.start_time).total_seconds()
        if self.current > 0:
            eta = elapsed / self.current * (self.total - self.current)
            eta_str = f"ETA: {int(eta//60):02d}:{int(eta%60):02d}"
        else:
            eta_str = "ETA: --:--"
        
        line = f"\r{self.prefix}: |{bar}| {self.current}/{self.total} ({percent*100:.1f}%) {eta_str}"
        if self.last_suffix:
            # 截断过长的后缀
            max_suffix_len = 40
            suffix_display = self.last_suffix[:max_suffix_len]
            line += f" | {suffix_display}"
        sys.stdout.write(line + " " * 20)
        sys.stdout.flush()
    
    def finish(self):
        elapsed = (datetime.now() - self.start_time).total_seconds()
        print(f"\n✅ Completed in {int(elapsed//60):02d}:{int(elapsed%60):02d}")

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

# 晶体配置
/SiPINLC/material/absorptionScale 10000.0
/SiPINLC/geometry/crystalSigmaAlpha {sigma} rad
/SiPINLC/sanity/wallModel 0

# 重建几何
/SiPINLC/geometry/rebuild

# 粒子源
/SiPINLC/source/mode 0
/SiPINLC/source/particle opticalphoton
/SiPINLC/source/energy 2.34 eV
/SiPINLC/source/position 0 0 0 mm
/SiPINLC/source/isotropic true

/run/beamOn {nphotons}
"""

# ============================================================================
# 解析输出
# ============================================================================

def parse_output(output: str) -> dict:
    """解析 Geant4 输出，提取关键指标"""
    result = {
        "detected": 0,
        "iqe_loss": 0,
        "ptfe_absorbed": 0,
        "crystal_absorbed": 0,
        "grease_absorbed": 0,
        "escaped_other": 0,
        "escaped_world": 0,
        "total_generated": 0,
        "lce": 0.0,
        "mean_theta": 0.0,
    }
    
    patterns = {
        "detected": r"Detected:\s+(\d+)",
        "iqe_loss": r"IQE Loss:\s+(\d+)",
        "ptfe_absorbed": r"PTFE Absorbed:\s+(\d+)",
        "crystal_absorbed": r"Crystal Absorbed:\s+(\d+)",
        "grease_absorbed": r"Grease Absorbed:\s+(\d+)",
        "escaped_other": r"Escaped Other:\s+(\d+)",
        "escaped_world": r"\(to World:\s+(\d+)\)",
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
# 单次运行函数（在子进程中执行）
# ============================================================================

def run_single(params: dict) -> dict:
    """运行单个模拟，返回结果"""
    model = params["model"]
    gap = params["gap"]
    p = params["p"]
    t = params["t"]
    q = params["q"]
    sigma = params["sigma"]
    build_dir = params["build_dir"]
    
    # 生成 macro
    macro = MACRO_TEMPLATE.format(
        nthreads=THREADS_PER_PROCESS,
        model_id=model["id"],
        gap_id=gap["id"],
        p=p, t=t, q=q, sigma=sigma,
        nphotons=N_PHOTONS
    )
    
    # 使用唯一的临时文件
    with tempfile.NamedTemporaryFile(mode='w', suffix='.mac', delete=False) as mf:
        mf.write(macro)
        macro_path = mf.name
    
    try:
        result = subprocess.run(
            ["./SiPINLC", "-m", macro_path],
            capture_output=True, text=True, timeout=180,
            cwd=build_dir
        )
        output = result.stdout + result.stderr
        parsed = parse_output(output)
        
        return {
            "model_name": model["name"],
            "model_id": model["id"],
            "gap_name": gap["name"],
            "gap_id": gap["id"],
            "p": p, "t": t, "q": q, "sigma": sigma,
            "status": "ok",
            **parsed
        }
    except subprocess.TimeoutExpired:
        return {
            "model_name": model["name"], "model_id": model["id"],
            "gap_name": gap["name"], "gap_id": gap["id"],
            "p": p, "t": t, "q": q, "sigma": sigma,
            "status": "timeout",
            "detected": 0, "iqe_loss": 0, "ptfe_absorbed": 0,
            "crystal_absorbed": 0, "grease_absorbed": 0,
            "escaped_other": 0, "escaped_world": 0,
            "total_generated": 0, "lce": 0.0, "mean_theta": 0.0
        }
    except Exception as e:
        return {
            "model_name": model["name"], "model_id": model["id"],
            "gap_name": gap["name"], "gap_id": gap["id"],
            "p": p, "t": t, "q": q, "sigma": sigma,
            "status": f"error: {e}",
            "detected": 0, "iqe_loss": 0, "ptfe_absorbed": 0,
            "crystal_absorbed": 0, "grease_absorbed": 0,
            "escaped_other": 0, "escaped_world": 0,
            "total_generated": 0, "lce": 0.0, "mean_theta": 0.0
        }
    finally:
        try:
            os.unlink(macro_path)
        except:
            pass

# ============================================================================
# 主函数
# ============================================================================

def should_skip(p, t, q, sigma):
    """约束：p, t, q, sigma 不能同时为 0"""
    return p == 0 and t == 0 and q == 0 and sigma == 0

def generate_all_params(build_dir: str) -> list:
    """生成所有参数组合"""
    params_list = []
    for model in MODELS:
        for gap in BOTTOM_GAPS:
            for p, q, sigma in product(PT_VALUES, Q_VALUES, SIGMA_VALUES):
                t = p
                if not model["has_gagg"] and q > 0:
                    continue
                if should_skip(p, t, q, sigma):
                    continue
                params_list.append({
                    "model": model,
                    "gap": gap,
                    "p": p, "t": t, "q": q, "sigma": sigma,
                    "build_dir": build_dir
                })
    return params_list

def run_scan():
    # 确定 build 目录
    script_dir = os.path.dirname(os.path.abspath(__file__))
    build_dir = os.path.join(script_dir, "..", "build")
    build_dir = os.path.abspath(build_dir)
    
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_csv = os.path.join(build_dir, "results", f"scan_rta_quick_{timestamp}.csv")
    os.makedirs(os.path.dirname(output_csv), exist_ok=True)
    
    # 生成参数
    params_list = generate_all_params(build_dir)
    total_runs = len(params_list)
    
    # 打印配置信息
    print("=" * 70)
    print("RTA Parameter Scan (Phase 1 - Quick) [PARALLEL]")
    print("=" * 70)
    print(f"  Photons per run:     {N_PHOTONS}")
    print(f"  CPU cores:           {CPU_CORES}")
    print(f"  Threads per process: {THREADS_PER_PROCESS}")
    print(f"  Parallel processes:  {N_PARALLEL}")
    print(f"  Total runs:          {total_runs}")
    print(f"  Output:              {output_csv}")
    print("=" * 70)
    
    # CSV 头
    fieldnames = [
        "model_name", "model_id", "gap_name", "gap_id",
        "p", "t", "q", "sigma",
        "detected", "iqe_loss", "ptfe_absorbed", "crystal_absorbed",
        "grease_absorbed", "escaped_other", "escaped_world",
        "total_generated", "lce", "mean_theta", "status"
    ]
    
    # 进度条
    progress = ThreadSafeProgressBar(total_runs, width=30, prefix="Scan")
    
    results = []
    
    # 使用进程池并行运行
    with ProcessPoolExecutor(max_workers=N_PARALLEL) as executor:
        # 提交所有任务
        futures = {executor.submit(run_single, params): params for params in params_list}
        
        # 收集结果
        for future in as_completed(futures):
            result = future.result()
            results.append(result)
            
            # 更新进度条
            suffix = f"{result['model_name']}+{result['gap_name']} LCE={result['lce']:.1f}%"
            progress.update(suffix=suffix)
    
    progress.finish()
    
    # 写入 CSV（按原始顺序排序）
    results.sort(key=lambda x: (x['model_id'], x['gap_id'], x['p'], x['q'], x['sigma']))
    
    with open(output_csv, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in results:
            writer.writerow(row)
    
    print(f"Results saved to: {output_csv}")
    
    # 简要统计
    ok_count = sum(1 for r in results if r['status'] == 'ok')
    print(f"Successful runs: {ok_count}/{total_runs}")

if __name__ == "__main__":
    run_scan()

#!/usr/bin/env python3
"""
诊断光子去向：运行一个小批量实验，详细追踪每个光子的命运
"""

import os
import subprocess
import pandas as pd

BUILD_DIR = "/home/wsl2/myGeant4/SiPINLC/build"
MAC_DIR = "/home/wsl2/myGeant4/SiPINLC/macros"
N_PHOTONS = 100  # 使用小数量便于详细分析

def create_diagnostic_mac(scenario, wall_model, wall_R, grease):
    """生成诊断用宏文件"""
    content = f"""# 诊断宏：追踪光子去向 ({scenario})
/SiPINLC/geometry/greaseThickness {grease} mm
/SiPINLC/geometry/bottomAirGap 10 um
/SiPINLC/geometry/topAirGap 0.1 mm
/SiPINLC/geometry/sideGap 0.1 mm
/SiPINLC/geometry/crystalSigmaAlpha 0.0 rad
/SiPINLC/material/absorptionScale 100

# 关键设置
/SiPINLC/sipin/pdetMode 0
/SiPINLC/sipin/maxInterfaceHits 100000
/SiPINLC/geometry/sideContactRatio 0.0

# 壁面模型
/SiPINLC/sanity/wallModel {wall_model}
/SiPINLC/sanity/wallReflectivity {wall_R}
/SiPINLC/sanity/wallApplySide true
/SiPINLC/sanity/wallApplyTop true

/run/initialize

# 光子发射
/gun/particle opticalphoton
/gun/energy 2.254 eV
/gun/position 0 0 -10.19 mm

/run/beamOn {N_PHOTONS}
"""
    mac_path = os.path.join(MAC_DIR, f"diag_{scenario}.mac")
    with open(mac_path, 'w') as f:
        f.write(content)
    return mac_path

def run_and_analyze(scenario, wall_model, wall_R, grease):
    """运行并分析"""
    mac_path = create_diagnostic_mac(scenario, wall_model, wall_R, grease)
    csv_path = os.path.join(BUILD_DIR, "run_data.csv")
    
    if os.path.exists(csv_path):
        os.remove(csv_path)
    
    # 运行并捕获输出
    cmd = f"cd {BUILD_DIR} && ./SiPINLC -m {mac_path} 2>&1"
    result = subprocess.run(cmd, shell=True, capture_output=True, text=True)
    
    # 分析输出
    output = result.stdout + result.stderr
    
    # 查找诊断信息
    unclassified = output.count("[UNCLASSIFIED]")
    warnings = output.count("[WARN]")
    
    # 读取 CSV
    if os.path.exists(csv_path):
        df = pd.read_csv(csv_path)
        if len(df) > 0:
            row = df.iloc[0]
            return {
                "scenario": scenario,
                "detected": int(row.get("Photon Hit si", 0)),
                "crystal_abs": int(row.get("Escaped_CrystalAbsorbed", 0)),
                "top_air": int(row.get("Escaped_TopAir", 0)),
                "side_air": int(row.get("Escaped_SideAir", 0)),
                "ptfe": int(row.get("Escaped_PTFE", 0)),
                "other": int(row.get("Escaped_Other", 0)),
                "loss_iqe": int(row.get("Loss_IQE", 0)),
                "generated": int(row.get("Scintillation Photon Count", 0)),
                "unclassified": unclassified,
                "warnings": warnings,
            }
    return None

def main():
    print("=" * 80)
    print("光子去向诊断 (N=100)")
    print("=" * 80)
    
    scenarios = [
        ("A_air", 1, 1.0, 0.0),    # 镜面 R=1, 无grease
        ("B_air", 2, 1.0, 0.0),    # 朗伯 R=1, 无grease
    ]
    
    for scenario, wall_model, wall_R, grease in scenarios:
        print(f"\n--- 场景 {scenario} ---")
        res = run_and_analyze(scenario, wall_model, wall_R, grease)
        if res:
            total_out = res["detected"] + res["crystal_abs"] + res["top_air"] + res["side_air"] + res["ptfe"] + res["other"]
            print(f"  生成数: {res['generated']}")
            print(f"  探测到: {res['detected']}")
            print(f"  晶体吸收: {res['crystal_abs']}")
            print(f"  顶面逃逸: {res['top_air']}")
            print(f"  侧面逃逸: {res['side_air']}")
            print(f"  PTFE: {res['ptfe']}")
            print(f"  其他: {res['other']}")
            print(f"  总输出: {total_out}")
            print(f"  未分类警告: {res['unclassified']}")
            print(f"  其他警告: {res['warnings']}")
            print(f"  缺失: {N_PHOTONS - total_out}")

if __name__ == "__main__":
    main()






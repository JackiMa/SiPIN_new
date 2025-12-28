// ============================================================================
// config.hh
// 全局配置参数
// ============================================================================
//
// 本文件包含所有全局配置参数，按功能分段组织：
//   1. 物理过程开关
//   2. 粒子源配置
//   3. 世界体积
//   4. 晶体与包覆层
//   5. SiPIN 探测器
//   6. 空气层与贴合率
//   7. TMM 探测模型
//   8. 调试/验证模式
//   9. 直方图 ID
//
// ============================================================================

#ifndef CONFIG_HH
#define CONFIG_HH

#include <vector>
#include <numeric>
#include <utility>

#include "G4ThreeVector.hh"
#include "MyMaterials.hh"
#include "G4SystemOfUnits.hh"

// ============================================================================
// 1. 物理过程开关
// ============================================================================

inline G4bool g_has_opticalPhysics = true;   // 是否模拟光学过程
inline G4bool g_has_cherenkov = false;       // 是否考虑切伦科夫光

// ============================================================================
// 2. 粒子源配置
// ============================================================================
// 
// 模式说明:
//   0 = 调试模式：在晶体中心发射粒子，球面均匀抽样
//   1 = 实验模式：在 (0,0,z) 发射 gamma，根据晶体投影抽样角度
//
// 宏命令:
//   /SiPINLC/source/mode 0|1
//   /SiPINLC/source/particle gamma|e-|opticalphoton
//   /SiPINLC/source/energy 662 keV
//   /SiPINLC/source/position 0 0 0 mm  (仅调试模式)

enum SourceMode {
    SOURCE_DEBUG = 0,      // 调试模式：晶体中心，球面均匀
    SOURCE_EXPERIMENT = 1  // 实验模式：从上方照射，投影抽样
};

inline SourceMode g_source_mode = SOURCE_DEBUG;  // 默认调试模式
inline G4String g_source_particle = "opticalphoton"; // 粒子类型
inline G4double g_source_energy = 2.0 * eV;          // 能量（调试默认2eV光子）
inline G4ThreeVector g_source_position = G4ThreeVector(0, 0, 0);  // 调试模式位置
inline G4double g_source_height = 3 * cm;            // 实验模式：源高度（z坐标）

// 方向控制
inline G4bool g_source_isotropic = true;  // true=球面均匀抽样, false=固定方向
inline G4ThreeVector g_source_direction = G4ThreeVector(0, 0, -1);  // 固定方向（默认向下）

// ============================================================================
// 3. 世界体积
// ============================================================================
/*
        ↑ z
        |
        |                *       -- Source (实验模式)
        |            _________
        |            |   ■   |    -- Scintillator (wrapper + crystal)
        |———→ x   =============== -- SiPIN (si + ceramics)
     y↙              
*/

inline G4double g_worldX = 4 * cm;
inline G4double g_worldY = 4 * cm;
inline G4double g_worldZ = 3 * cm;
inline G4Material* g_world_material = MyMaterials::Air();

// ============================================================================
// 4. 晶体与包覆层
// ============================================================================

// --- 体积名称（必须与 DetectorConstruction 中创建的名称一致）---
inline G4String gN_scintillator = "Scintillator";  // 外层 PTFE 包覆
inline G4String gN_air_gap = "air_gap";            // 晶体周围空气层
inline G4String gN_sc_crystal = "crystal";         // 晶体
inline G4String gN_bottom_gap = "bottom_gap";      // 底部间隙层（air 或 grease）

// --- 晶体尺寸 ---
inline G4double g_crystalX = 5 * mm;
inline G4double g_crystalY = 5 * mm;
inline G4double g_crystalZ = 5 * mm;

// --- 晶体材料 ---
// 注意：材料在 DetectorConstruction 中根据 g_absorption_scale 动态创建
inline G4Material* g_crystal_material = nullptr;

// --- PTFE 包覆层 ---
inline G4double g_wrapper_thickness = 1 * mm;         // PTFE 壳体厚度
inline G4Material* g_wrapper_material = MyMaterials::PVC();

// PTFE 表面：97.5% 反射率（2.5% 透过率）
inline G4OpticalSurface* surf_Hreflex = MyMaterials::surf_Teflon(0.025);

// --- 晶体表面粗糙度 ---
// UNIFIED sigma_alpha (rad)：0 = 理想平整，>0 = 微表面法线展宽
inline G4double g_crystal_sigma_alpha = 0.0;

// --- 吸收长度缩放（用于验证实验）---
// 1.0 = 正常; 100.0 = 几乎无吸收
inline G4double g_absorption_scale = 1.0;

// ============================================================================
// 5. SiPIN 探测器
// ============================================================================

// --- 体积名称 ---
inline G4String gN_sipin_si = "sipin_si";
inline G4String gN_sipin_ceramics = "sipin_ceramics";

// --- 尺寸 ---
inline G4double g_sipin_X = 1 * cm;
inline G4double g_sipin_Y = 1 * cm;
inline G4double g_si_thickness = 0.3 * mm;
inline G4double g_ceramics_thickness = 1 * mm;
inline G4double g_sipin_thickness = g_si_thickness + g_ceramics_thickness;

// --- 材料 ---
inline G4Material* g_si_material = MyMaterials::Silicon();
inline G4Material* g_ceramics = MyMaterials::PVC();

// --- 位置（在 DetectorConstruction 中计算）---
inline G4ThreeVector g_sipin_pos = G4ThreeVector(0, 0, 0);

// ============================================================================
// 6. 空气层与贴合率配置
// ============================================================================

// --- 底部间隙层（晶体与 SiPIN 之间）---
enum BottomGapMaterial {
    BOTTOM_GAP_AIR = 0,
    BOTTOM_GAP_GREASE = 1
};
inline BottomGapMaterial g_bottom_gap_material = BOTTOM_GAP_GREASE;  // 默认硅脂
inline G4double g_bottom_gap_thickness = 10 * um;
inline G4Material* g_grease_material = MyMaterials::OpticalGrease();
inline G4Material* g_air_material = MyMaterials::Air();

// --- 空气层厚度 ---
inline G4double g_top_airgap_thickness = 10 * um;    // 顶面（晶体-PTFE间）
inline G4double g_side_airgap_thickness = 10 * um;   // 侧面（晶体-PTFE间）

// --- 贴合率（概率边界法）---
// p: 侧面贴合 PTFE 的概率（绕过侧面空气层）
// t: 顶面贴合 PTFE 的概率（绕过顶面空气层）
// q: 底面贴合 Si 的概率（无 grease 时绕过底部空气层）
inline G4double g_side_contact_ratio = 0.0;    // p ∈ [0,1]
inline G4double g_top_contact_ratio = 0.0;     // t ∈ [0,1]
inline G4double g_bottom_contact_ratio = 0.0;  // q ∈ [0,1]

// --- PTFE 反射率 ---
// 用于 air_gap → Scintillator 边界的 PTFE 反射
inline G4double g_ptfe_reflectivity = 0.975;   // 默认 97.5%

// ============================================================================
// 7. TMM 探测模型（Si 界面处理）
// ============================================================================
// 
// p_det = 1 - R(λ,θ)：光子进入 Si 的概率
// 
// 模式:
//   0: 关闭（hit Si 即计数+kill，仅验证用）
//   1: 常数 p_det
//   2: CSV 查表 p_det(λ_nm, θ_deg)

inline G4int g_sipin_pdet_mode = 2;  // 0=off, 1=const, 2=csv

// --- SiPIN 型号选择 ---
// 0 = S3590-09 (标准，无环氧窗)
// 1 = S3590-08 (有环氧窗，QE 略低)
inline G4int g_sipin_model = 0;

// --- 常数模式参数 ---
inline G4double g_sipin_pdet_const = 1.0;

// --- RTA 表文件路径（相对于 build/）---
// 新格式: wavelength_nm, theta_deg, R, T, A
// 三路判决: p_det = IQE*T, p_die = A + (1-IQE)*T, p_ref = R
// S3590-09 (无环氧窗，A=0)
inline G4String g_sipin_rta_csv_s3590_09_air = 
    "../help/data/sipin_RTA_s3590_09_air.csv";
inline G4String g_sipin_rta_csv_s3590_09_grease = 
    "../help/data/sipin_RTA_s3590_09_grease.csv";
inline G4String g_sipin_rta_csv_s3590_09_gagg = 
    "../help/data/sipin_RTA_s3590_09_gagg.csv";
// S3590-08 (有环氧窗，A>0 包含 epoxy 吸收)
inline G4String g_sipin_rta_csv_s3590_08_air = 
    "../help/data/sipin_RTA_s3590_08_air.csv";
inline G4String g_sipin_rta_csv_s3590_08_grease = 
    "../help/data/sipin_RTA_s3590_08_grease.csv";


// --- IQE（内量子效率）---
inline G4double g_sipin_iqe = 0.9739;

// --- Si 界面反射类型 ---
// 1.0 = 纯镜面反射, 0.0 = 纯漫反射
inline G4double g_si_specular_fraction = 1.0;

// --- 安全上限：最大 Si 界面撞击次数 ---
inline G4int g_sipin_max_interface_hits = 20000;

// ============================================================================
// 8. 调试/验证模式（Sanity Check）
// ============================================================================
//
// wallModel: 强制侧面/顶面反射（用于解析验证场景）
// 底面不受影响（保持真实的底部耦合物理）

enum SanityWallModel {
    SANITY_WALL_OFF = 0,       // 关闭（正常物理）
    SANITY_WALL_SPECULAR = 1,  // 镜面反射
    SANITY_WALL_LAMBERTIAN = 2 // 朗伯漫反射
};

inline G4int g_sanity_wall_model = SANITY_WALL_OFF;
inline G4double g_sanity_wall_reflectivity = 1.0;  // 壁面反射率 [0,1]
inline G4bool g_sanity_wall_apply_side = true;     // 应用到侧面
inline G4bool g_sanity_wall_apply_top = true;      // 应用到顶面

// ============================================================================
// 9. 直方图 ID（在 RunAction 中分配）
// ============================================================================

// --- 光谱 ---
inline G4int gID_H1_sc_wl;      // 闪烁光谱
inline G4int gID_H1_ch_wl;      // 切伦科夫光谱
inline G4int gID_H1_sipin_wl;   // 探测到的光子波长

// --- 能量沉积 ---
inline G4int gID_H1_sc_ed;      // 晶体能量沉积

// --- 光收集 ---
inline G4int gID_H1_sipin_LC;   // 每事件探测光子数

// --- 位置分布 ---
inline G4int gID_H1_photon_posY0;   // Y=0 切面上的 X 分布
inline G4int gID_H1_photon_posYX;   // Y=X 对角线上的分布
inline G4int gID_H2_source_pos;     // 源位置 2D
inline G4int gID_H2_photon_pos;     // 探测位置 2D

// --- 论文所需统计量 ---
inline G4int gID_H1_sipin_theta;       // 入射角分布 (deg)
inline G4int gID_H1_sipin_hitCount;    // 每光子撞击次数
inline G4int gID_H1_escape_channel;    // 逃逸/损失通道分类
inline G4int gID_H1_photon_generated;  // 每事件产生光子数
inline G4int gID_H1_photon_pathlength; // 晶体内路程 (mm)
inline G4int gID_H1_wall_hitCount;     // wallModel 撞墙次数

// ============================================================================
// 10. 其他
// ============================================================================

inline G4String gN_outfile = "";  // 输出文件名

#endif // CONFIG_HH

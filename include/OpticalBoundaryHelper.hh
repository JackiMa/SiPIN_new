// OpticalBoundaryHelper.hh
// 光学边界处理辅助函数
// 
// 设计原则：
// 1. 反射方向 vs 推送方向必须分开
// 2. push距离 ≤ 100nm（0.1×最薄层1μm）
// 3. 贴合反射直接回晶体内侧
// 4. 入射角θ用步前点动量计算
// 5. Si反射默认用镜面
// 6. **重要**：不直接修改 track，而是 kill + 发射新光子
//    （因为 Geant4 会在 UserSteppingAction 返回后覆盖 track 状态）

#ifndef OPTICAL_BOUNDARY_HELPER_HH
#define OPTICAL_BOUNDARY_HELPER_HH

#include "G4ThreeVector.hh"
#include "G4Track.hh"
#include "G4DynamicParticle.hh"
#include "G4SystemOfUnits.hh"
#include "globals.hh"

namespace OpticalBoundary {

// ============================================================================
// 常量
// ============================================================================
constexpr G4double kMinLayerThickness = 1.0 * um;      // 最薄层厚度
constexpr G4double kPushDistance = 0.1 * um;           // 100nm，远小于最薄层

// ============================================================================
// 晶体几何信息（运行时从 config.hh 计算）
// ============================================================================
struct CrystalGeometry {
    G4double centerZ;      // 晶体中心 Z 坐标（全局）
    G4double halfX;        // 半宽 X
    G4double halfY;        // 半宽 Y
    G4double halfZ;        // 半高 Z
    G4double bottomZ;      // 晶体底面 Z（全局）
    G4double topZ;         // 晶体顶面 Z（全局）
    
    // 从 config.hh 全局变量计算几何
    static CrystalGeometry FromConfig();
    
    // 判断位置是否在各个面上（带容差）
    G4bool IsOnSideX(const G4ThreeVector& pos, G4double tol = 0.01*mm) const;
    G4bool IsOnSideY(const G4ThreeVector& pos, G4double tol = 0.01*mm) const;
    G4bool IsOnTop(const G4ThreeVector& pos, G4double tol = 0.01*mm) const;
    G4bool IsOnBottom(const G4ThreeVector& pos, G4double tol = 0.01*mm) const;
};

// ============================================================================
// 晶体面枚举
// ============================================================================
enum class CrystalFace {
    SIDE_X_POS,   // +X 侧面
    SIDE_X_NEG,   // -X 侧面
    SIDE_Y_POS,   // +Y 侧面
    SIDE_Y_NEG,   // -Y 侧面
    TOP,          // +Z 顶面
    BOTTOM,       // -Z 底面
    NONE          // 无法识别
};

// 识别光子所在的晶体面
CrystalFace IdentifyFace(const G4ThreeVector& pos, const CrystalGeometry& geo, G4double tol = 0.01*mm);

// 获取面的外向法向量（从晶体指向外部）
G4ThreeVector GetOutwardNormal(CrystalFace face);

// 判断是否为侧面
inline G4bool IsSideFace(CrystalFace face) {
    return (face == CrystalFace::SIDE_X_POS || face == CrystalFace::SIDE_X_NEG ||
            face == CrystalFace::SIDE_Y_POS || face == CrystalFace::SIDE_Y_NEG);
}

// ============================================================================
// 反射方向采样
// ============================================================================

// 镜面反射：r = d - 2(d·n)n
// incidentDir: 入射方向（单位向量）
// outwardNormal: 外向法向量（从反射面指向入射介质）
G4ThreeVector SpecularReflect(const G4ThreeVector& incidentDir, 
                               const G4ThreeVector& outwardNormal);

// Lambertian 漫反射：余弦加权的半球采样
// inwardNormal: 指向反射后光子应该去的方向（单位向量）
G4ThreeVector LambertianReflect(const G4ThreeVector& inwardNormal);

// 混合反射：按 specularFrac 在镜面和漫反射之间选择
// specularFrac = 1.0: 纯镜面; = 0.0: 纯漫反射
G4ThreeVector MixedReflect(const G4ThreeVector& incidentDir,
                            const G4ThreeVector& outwardNormal,
                            G4double specularFrac);

// ============================================================================
// 边界处理结果枚举
// ============================================================================
enum class BoundaryResult {
    NOT_HANDLED,    // 未处理，让 Geant4 继续
    REFLECTED,      // 已反射，光子继续传播
    DETECTED,       // 已探测，光子被计数并 kill
    ABSORBED,       // 已吸收（PTFE/IQE损失等），光子被 kill
};

// ============================================================================
// TMM 三分支处理
// ============================================================================

// 处理 Si 界面的 TMM 三分支（反射/探测/IQE损失）
// 
// 参数：
//   track: 光子 track（会被修改位置/方向/状态）
//   pdet: 探测概率 = 1 - R（TMM 计算的透射率）
//   iqe: 内量子效率
//   specularFrac: 镜面反射比例
//   incidentDir: 入射方向（用 preStepPoint 的动量方向！）
//   surfaceNormal: 表面法向量（指向入射介质，即 +z）
//   reflectTargetPos: 反射后光子的目标位置
//
// 返回：
//   REFLECTED: 光子已被反射，track 已更新
//   DETECTED: 光子被探测，track 已 kill
//   ABSORBED: 光子被 IQE 损失，track 已 kill
//
// 注意：调用者需要更新相应的计数器！
BoundaryResult HandleTMMInterface(
    G4Track* track,
    G4double pdet,
    G4double iqe,
    G4double specularFrac,
    const G4ThreeVector& incidentDir,
    const G4ThreeVector& surfaceNormal,
    const G4ThreeVector& reflectTargetPos);

// ============================================================================
// RTA 三路判决 Si 界面处理（新版，支持 epoxy 吸收）
// ============================================================================
//
// 三路判决：
//   p_det = IQE × T
//   p_die = A + (1 - IQE) × T
//   p_ref = R
//
// 参数：
//   track: 光子 track
//   R, T, A: 反射率、透射率、吸收率（R+T+A=1）
//   iqe: 内量子效率
//   specularFrac: Si 镜面反射比例
//   incidentDir, surfaceNormal, reflectTargetPos: 同上
//
// 返回：
//   REFLECTED: 光子已被反射
//   DETECTED: 光子被探测
//   ABSORBED: 光子死亡（IQE 损失或 epoxy 吸收）
BoundaryResult HandleRTAInterface(
    G4Track* track,
    G4double R, G4double T, G4double A,
    G4double iqe,
    G4double specularFrac,
    const G4ThreeVector& incidentDir,
    const G4ThreeVector& surfaceNormal,
    const G4ThreeVector& reflectTargetPos);

// ============================================================================
// PTFE 反射处理
// ============================================================================

// 处理 PTFE 贴合反射（侧面贴合时）
//
// 参数：
//   track: 光子 track
//   reflectivity: PTFE 反射率（0~1）
//   inwardNormal: 指向晶体内侧的法向量
//   targetPos: 反射后目标位置
//
// 返回：
//   REFLECTED: 光子被 PTFE 反射
//   ABSORBED: 光子被 PTFE 吸收
BoundaryResult HandlePTFEContact(
    G4Track* track,
    G4double reflectivity,
    const G4ThreeVector& inwardNormal,
    const G4ThreeVector& targetPos);

// ============================================================================
// 工具函数
// ============================================================================

// 获取 PTFE 表面的反射率（从 surf_Hreflex 材料属性表读取）
G4double GetPTFEReflectivity(G4double photonEnergy);

// 计算波长（nm）从光子能量
inline G4double EnergyToWavelengthNm(G4double energy) {
    return (1239.841939 * eV * nm) / energy / nm;
}

// 计算入射角（度）从入射方向和表面法向量
inline G4double CalcIncidenceAngleDeg(const G4ThreeVector& incidentDir, 
                                       const G4ThreeVector& surfaceNormal) {
    G4double cosTheta = std::abs(incidentDir.dot(surfaceNormal));
    return std::acos(std::min(cosTheta, 1.0)) * 180.0 / CLHEP::pi;
}

// 通知 Navigator 光子位置已手动移动（避免 GeomNav1002 警告）
void NotifyNavigatorOfManualMove(const G4ThreeVector& newPos);

// ============================================================================
// Kill + Spawn 策略（解决 Geant4 覆盖 track 状态问题）
// ============================================================================

// 发射一个反射后的新光子
// 原理：Geant4 会在 UserSteppingAction 返回后用 postStepPoint 覆盖 track
// 因此我们不能直接 SetPosition/SetMomentumDirection
// 正确做法：kill 当前光子，发射一个新的
//
// 参数：
//   originalTrack: 原光子（将被 kill）
//   newPos: 新光子位置
//   newDir: 新光子方向（单位向量）
//
// 返回：新发射的光子 track（由 G4StackManager 管理）
void SpawnReflectedPhoton(G4Track* originalTrack,
                           const G4ThreeVector& newPos,
                           const G4ThreeVector& newDir);

} // namespace OpticalBoundary

#endif // OPTICAL_BOUNDARY_HELPER_HH


// OpticalBoundaryHelper.cc
// 光学边界处理辅助函数实现

#include "OpticalBoundaryHelper.hh"
#include "config.hh"

#include "G4RandomTools.hh"
#include "G4TransportationManager.hh"
#include "G4OpticalSurface.hh"

namespace OpticalBoundary {

// ============================================================================
// CrystalGeometry 实现
// ============================================================================

CrystalGeometry CrystalGeometry::FromConfig()
{
    CrystalGeometry geo;
    
    // 晶体居中于世界原点
    geo.halfX = 0.5 * g_crystalX;
    geo.halfY = 0.5 * g_crystalY;
    geo.halfZ = 0.5 * g_crystalZ;
    geo.centerZ = 0.0;  // 晶体中心在原点
    geo.bottomZ = -geo.halfZ;
    geo.topZ = geo.halfZ;
    
    return geo;
}

G4bool CrystalGeometry::IsOnSideX(const G4ThreeVector& pos, G4double tol) const
{
    return std::abs(std::abs(pos.x()) - halfX) < tol;
}

G4bool CrystalGeometry::IsOnSideY(const G4ThreeVector& pos, G4double tol) const
{
    return std::abs(std::abs(pos.y()) - halfY) < tol;
}

G4bool CrystalGeometry::IsOnTop(const G4ThreeVector& pos, G4double tol) const
{
    return std::abs(pos.z() - topZ) < tol;
}

G4bool CrystalGeometry::IsOnBottom(const G4ThreeVector& pos, G4double tol) const
{
    return std::abs(pos.z() - bottomZ) < tol;
}

// ============================================================================
// 面识别
// ============================================================================

CrystalFace IdentifyFace(const G4ThreeVector& pos, const CrystalGeometry& geo, G4double tol)
{
    // 优先级：先判断 Z 方向（顶/底），再判断 X/Y 方向
    if (geo.IsOnTop(pos, tol)) {
        return CrystalFace::TOP;
    }
    if (geo.IsOnBottom(pos, tol)) {
        return CrystalFace::BOTTOM;
    }
    if (geo.IsOnSideX(pos, tol)) {
        return (pos.x() > 0) ? CrystalFace::SIDE_X_POS : CrystalFace::SIDE_X_NEG;
    }
    if (geo.IsOnSideY(pos, tol)) {
        return (pos.y() > 0) ? CrystalFace::SIDE_Y_POS : CrystalFace::SIDE_Y_NEG;
    }
    return CrystalFace::NONE;
}

G4ThreeVector GetOutwardNormal(CrystalFace face)
{
    switch (face) {
        case CrystalFace::SIDE_X_POS: return G4ThreeVector(+1, 0, 0);
        case CrystalFace::SIDE_X_NEG: return G4ThreeVector(-1, 0, 0);
        case CrystalFace::SIDE_Y_POS: return G4ThreeVector(0, +1, 0);
        case CrystalFace::SIDE_Y_NEG: return G4ThreeVector(0, -1, 0);
        case CrystalFace::TOP:        return G4ThreeVector(0, 0, +1);
        case CrystalFace::BOTTOM:     return G4ThreeVector(0, 0, -1);
        default:                      return G4ThreeVector(0, 0, 0);
    }
}

// ============================================================================
// 反射方向采样
// ============================================================================

G4ThreeVector SpecularReflect(const G4ThreeVector& incidentDir, 
                               const G4ThreeVector& outwardNormal)
{
    // r = d - 2(d·n)n
    return (incidentDir - 2.0 * incidentDir.dot(outwardNormal) * outwardNormal).unit();
}

G4ThreeVector LambertianReflect(const G4ThreeVector& inwardNormal)
{
    // 余弦加权的半球采样
    const G4double r1 = G4UniformRand();
    const G4double r2 = G4UniformRand();
    const G4double cosTheta = std::sqrt(r1);
    const G4double sinTheta = std::sqrt(1.0 - r1);
    const G4double phi = 2.0 * CLHEP::pi * r2;
    
    // 构建局部坐标系
    G4ThreeVector w = inwardNormal.unit();
    G4ThreeVector u = w.orthogonal().unit();
    G4ThreeVector v = w.cross(u).unit();
    
    // 合成方向
    G4ThreeVector dir = (sinTheta * std::cos(phi)) * u 
                      + (sinTheta * std::sin(phi)) * v 
                      + (cosTheta) * w;
    return dir.unit();
}

G4ThreeVector MixedReflect(const G4ThreeVector& incidentDir,
                            const G4ThreeVector& outwardNormal,
                            G4double specularFrac)
{
    if (G4UniformRand() < specularFrac) {
        return SpecularReflect(incidentDir, outwardNormal);
    } else {
        // 漫反射：沿法向量反方向（指向入射介质）采样
        return LambertianReflect(-outwardNormal);
    }
}

// ============================================================================
// TMM 三分支处理
// ============================================================================

BoundaryResult HandleTMMInterface(
    G4Track* track,
    G4double pdet,
    G4double iqe,
    G4double specularFrac,
    const G4ThreeVector& incidentDir,
    const G4ThreeVector& surfaceNormal,
    const G4ThreeVector& reflectTargetPos)
{
    // 概率边界
    const G4double P_reflect = 1.0 - pdet;
    const G4double P_detect = pdet * iqe;
    // P_iqe_loss = pdet * (1 - iqe) = 1 - P_reflect - P_detect
    
    const G4double U = G4UniformRand();
    
    if (U < P_reflect) {
        // === 分支1: 反射 ===
        G4ThreeVector reflDir = MixedReflect(incidentDir, surfaceNormal, specularFrac);
        track->SetPosition(reflectTargetPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(reflectTargetPos);
        return BoundaryResult::REFLECTED;
    }
    else if (U < P_reflect + P_detect) {
        // === 分支2: 探测成功 ===
        track->SetTrackStatus(fStopAndKill);
        return BoundaryResult::DETECTED;
    }
    else {
        // === 分支3: IQE 损失 ===
        track->SetTrackStatus(fStopAndKill);
        return BoundaryResult::ABSORBED;
    }
}

// ============================================================================
// PTFE 反射处理
// ============================================================================

BoundaryResult HandlePTFEContact(
    G4Track* track,
    G4double reflectivity,
    const G4ThreeVector& inwardNormal,
    const G4ThreeVector& targetPos)
{
    if (G4UniformRand() < reflectivity) {
        // PTFE 是漫反射体
        G4ThreeVector reflDir = LambertianReflect(inwardNormal);
        track->SetPosition(targetPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(targetPos);
        return BoundaryResult::REFLECTED;
    }
    else {
        // PTFE 吸收
        track->SetTrackStatus(fStopAndKill);
        return BoundaryResult::ABSORBED;
    }
}

// ============================================================================
// 工具函数
// ============================================================================

G4double GetPTFEReflectivity(G4double photonEnergy)
{
    if (!surf_Hreflex) return 0.975;  // 默认值
    
    auto* mpt = surf_Hreflex->GetMaterialPropertiesTable();
    if (!mpt) return 0.975;
    
    auto* vec = mpt->GetProperty("REFLECTIVITY");
    if (!vec) return 0.975;
    
    return vec->Value(photonEnergy);
}

void NotifyNavigatorOfManualMove(const G4ThreeVector& newPos)
{
    if (auto* nav = G4TransportationManager::GetTransportationManager()
                        ->GetNavigatorForTracking()) {
        nav->LocateGlobalPointAndSetup(newPos, nullptr, false, true);
    }
}

} // namespace OpticalBoundary


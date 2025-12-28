// OpticalBoundaryHelper.cc
// 光学边界处理辅助函数实现

#include "OpticalBoundaryHelper.hh"
#include "config.hh"

#include "G4RandomTools.hh"
#include "G4TransportationManager.hh"
#include "G4OpticalSurface.hh"
#include "G4OpticalPhoton.hh"
#include "G4EventManager.hh"
#include "G4StackManager.hh"
#include "G4TrackingManager.hh"
#include "G4DynamicParticle.hh"
#include "G4ParticleMomentum.hh"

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
    // 计算到各个面的距离
    G4double distTop = std::abs(pos.z() - geo.topZ);
    G4double distBottom = std::abs(pos.z() - geo.bottomZ);
    G4double distSideXPos = std::abs(pos.x() - geo.halfX);
    G4double distSideXNeg = std::abs(pos.x() + geo.halfX);
    G4double distSideYPos = std::abs(pos.y() - geo.halfY);
    G4double distSideYNeg = std::abs(pos.y() + geo.halfY);
    
    // 找到最近的面
    G4double minDist = distTop;
    CrystalFace closestFace = CrystalFace::TOP;
    
    if (distBottom < minDist) {
        minDist = distBottom;
        closestFace = CrystalFace::BOTTOM;
    }
    if (distSideXPos < minDist) {
        minDist = distSideXPos;
        closestFace = CrystalFace::SIDE_X_POS;
    }
    if (distSideXNeg < minDist) {
        minDist = distSideXNeg;
        closestFace = CrystalFace::SIDE_X_NEG;
    }
    if (distSideYPos < minDist) {
        minDist = distSideYPos;
        closestFace = CrystalFace::SIDE_Y_POS;
    }
    if (distSideYNeg < minDist) {
        minDist = distSideYNeg;
        closestFace = CrystalFace::SIDE_Y_NEG;
    }
    
    // 如果最近距离在容差范围内，返回最近的面
    if (minDist < tol) {
        return closestFace;
    }
    
    // 否则返回 NONE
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
// RTA 三路判决 Si 界面处理
// ============================================================================

BoundaryResult HandleRTAInterface(
    G4Track* track,
    G4double R, G4double T, G4double A,
    G4double iqe,
    G4double specularFrac,
    const G4ThreeVector& incidentDir,
    const G4ThreeVector& surfaceNormal,
    const G4ThreeVector& reflectTargetPos)
{
    // 三路判决概率：
    //   p_det = IQE × T
    //   p_die = A + (1 - IQE) × T
    //   p_ref = R
    // 归一化：p_det + p_die + p_ref = IQE*T + A + (1-IQE)*T + R = T + A + R = 1
    
    const G4double P_ref = R;
    const G4double P_det = iqe * T;
    // P_die = A + (1 - iqe) * T = 1 - P_ref - P_det
    
    const G4double U = G4UniformRand();
    
    if (U < P_ref) {
        // === 分支1: 反射 ===
        G4ThreeVector reflDir = MixedReflect(incidentDir, surfaceNormal, specularFrac);
        track->SetPosition(reflectTargetPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(reflectTargetPos);
        return BoundaryResult::REFLECTED;
    }
    else if (U < P_ref + P_det) {
        // === 分支2: 探测成功 ===
        track->SetTrackStatus(fStopAndKill);
        return BoundaryResult::DETECTED;
    }
    else {
        // === 分支3: 死亡（IQE 损失 + epoxy 吸收）===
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
        // PTFE 是漫反射体（Lambertian 漫反射）
        G4ThreeVector reflDir = LambertianReflect(inwardNormal);
        
        // 方法：直接修改 track 并使用 fStopButAlive
        // 这会让 Geant4 在下一个 stepping loop 中使用修改后的值
        track->SetPosition(targetPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        
        // 通知 navigator 位置已变更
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

// ============================================================================
// Kill + Spawn 策略实现
// ============================================================================

void SpawnReflectedPhoton(G4Track* originalTrack,
                           const G4ThreeVector& newPos,
                           const G4ThreeVector& newDir)
{
    // 获取原光子属性
    const G4double energy = originalTrack->GetKineticEnergy();
    const G4double globalTime = originalTrack->GetGlobalTime();
    const G4ThreeVector polarization = originalTrack->GetPolarization();
    
    // 创建新的动态粒子
    G4DynamicParticle* newParticle = new G4DynamicParticle(
        G4OpticalPhoton::OpticalPhotonDefinition(),
        newDir.unit(),    // 动量方向
        energy            // 动能
    );
    newParticle->SetPolarization(polarization);
    
    // 创建新的 track
    G4Track* newTrack = new G4Track(
        newParticle,
        globalTime,       // 保持相同的全局时间
        newPos            // 新位置
    );
    
    // 设置新 track 的属性
    newTrack->SetParentID(originalTrack->GetTrackID());  // 记录父 track
    newTrack->SetTrackStatus(fAlive);
    newTrack->SetGoodForTrackingFlag(true);
    
    // 重新定位 navigator 到新位置
    NotifyNavigatorOfManualMove(newPos);
    
    // 添加到 stack，使其成为 secondary 粒子
    G4EventManager::GetEventManager()->GetStackManager()->PushOneTrack(newTrack);
    
    // Kill 原光子
    originalTrack->SetTrackStatus(fStopAndKill);
}

} // namespace OpticalBoundary


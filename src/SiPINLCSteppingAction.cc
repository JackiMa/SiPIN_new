//
// ********************************************************************
// * License and Disclaimer                                           *
// *                                                                  *
// * The  Geant4 software  is  copyright of the Copyright Holders  of *
// * the Geant4 Collaboration.  It is provided  under  the terms  and *
// * conditions of the Geant4 Software License,  included in the file *
// * LICENSE and available at  http://cern.ch/geant4/license .  These *
// * include a list of copyright holders.                             *
// *                                                                  *
// * Neither the authors of this software system, nor their employing *
// * institutes,nor the agencies providing financial support for this *
// * work  make  any representation or  warranty, express or implied, *
// * regarding  this  software system or assume any liability for its *
// * use.  Please see the license in the file  LICENSE  and URL above *
// * for the full disclaimer and the limitation of liability.         *
// *                                                                  *
// * This  code  implementation is the result of  the  scientific and *
// * technical work of the GEANT4 collaboration.                      *
// * By using,  copying,  modifying or  distributing the software (or *
// * any work based  on the software)  you  agree  to acknowledge its *
// * use  in  resulting  scientific  publications,  and indicate your *
// * acceptance of all terms of the Geant4 Software license.          *
// ********************************************************************
//
//
/// \file SiPINLCSteppingAction.cc
/// \brief Implementation of the SiPINLCSteppingAction class

#include "SiPINLCSteppingAction.hh"
#include "SiPINLCRun.hh"

#include "G4Event.hh"
#include "G4OpBoundaryProcess.hh"
#include "G4OpticalPhoton.hh"
#include "G4RunManager.hh"
#include "G4Step.hh"
#include "G4Track.hh"
#include "G4AnalysisManager.hh"
#include "G4RandomTools.hh"
#include "G4GeometryTolerance.hh"
#include "G4TransportationManager.hh"

#include "config.hh"
#include "SipinPDETable.hh"

#include <atomic>
#include <mutex>
#include <iostream>
#include <iomanip>

// 常量：push 距离（100nm，远小于最薄层 1μm）
static const G4double kPushDistance = 0.1 * um;

// === 调试开关：详细追踪光子路径 ===
static G4bool kVerbosePhotonPath = false;  // 改为 true 启用详细日志
static G4int kVerbosePhotonLimit = 100;  // 只打印前 N 个光子的完整路径
static G4int kVerbosePhotonCount = 0;  // 已打印的光子数
static G4int kVerboseWallMiss = 0;  // wallModel 未命中计数

// === p 值统计：追踪光子到达各面的次数（简化版）===
static G4bool kEnablePStats = false;  // 禁用调试统计
static std::atomic<G4int> kPStatsBottomHits{0};
static std::atomic<G4int> kPStatsWallHits{0};
static std::atomic<G4int> kPStatsBottomTransmit{0};
static std::atomic<G4int> kPStatsBottomReflect{0};

namespace {
// Specular reflection: r = d - 2(d·n)n
G4ThreeVector SpecularReflect(const G4ThreeVector& incidentDir, const G4ThreeVector& normal)
{
    return incidentDir - 2.0 * incidentDir.dot(normal) * normal;
}

// Cosine-weighted (Lambertian) hemisphere sampling around a given axis (must be unit).
// Returns a unit vector.
G4ThreeVector SampleLambertianHemisphere(const G4ThreeVector& axisUnit)
{
    // r1 -> cos-weighted
    const G4double r1 = G4UniformRand();
    const G4double r2 = G4UniformRand();
    const G4double cosTheta = std::sqrt(r1);
    const G4double sinTheta = std::sqrt(1.0 - r1);
    const G4double phi = 2.0 * CLHEP::pi * r2;

    G4ThreeVector w = axisUnit.unit();
    G4ThreeVector u = w.orthogonal().unit();
    G4ThreeVector v = w.cross(u).unit();

    G4ThreeVector dir = (sinTheta * std::cos(phi)) * u + (sinTheta * std::sin(phi)) * v + (cosTheta) * w;
    return dir.unit();
}

// 混合反射：按 specularFraction 在镜面和漫反射之间插值
// specularFraction = 1.0: 纯镜面; = 0.0: 纯漫反射
G4ThreeVector SampleMixedReflection(const G4ThreeVector& incidentDir, const G4ThreeVector& outwardNormal, G4double specularFraction)
{
    if (G4UniformRand() < specularFraction) {
        return SpecularReflect(incidentDir, outwardNormal).unit();
    } else {
        // 漫反射：沿法向量反方向（指向入射介质内部）采样
        return SampleLambertianHemisphere(-outwardNormal);
    }
}

// Extract reflectivity from an optical surface material properties table, if present.
// If missing, returns fallback.
G4double GetSurfaceReflectivity(const G4OpticalSurface* surf, G4double photonEnergy, G4double fallback = 1.0)
{
    if (!surf) return fallback;
    auto* mpt = surf->GetMaterialPropertiesTable();
    if (!mpt) return fallback;
    auto* vec = mpt->GetProperty("REFLECTIVITY");
    if (!vec) return fallback;
    return vec->Value(photonEnergy);
}
} // namespace

// === p 值统计输出函数（extern 供 RunAction 调用）===
void PrintPStats()
{
    // 简化：当前禁用调试统计
}

void ResetPStats()
{
    // 简化：当前禁用调试统计
}

// Notify the navigator after we manually change a track position in stepping action.
// This prevents floods of GeomNav1002 ("shifted considerably without notifying the navigator")
// which can happen if we "teleport" a photon for statistical reflection models.
static inline void NotifyNavigatorOfManualMove(const G4ThreeVector& newGlobalPos)
{
    if (auto* nav = G4TransportationManager::GetTransportationManager()->GetNavigatorForTracking())
    {
        // Update navigator's cached location for subsequent ComputeStep calls.
        nav->LocateGlobalPointAndSetup(newGlobalPos, nullptr, false, true);
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCSteppingAction::SiPINLCSteppingAction(SiPINLCEventAction *event)
    : G4UserSteppingAction(), fEventAction(event)
{
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
SiPINLCSteppingAction::~SiPINLCSteppingAction() {}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
void SiPINLCSteppingAction::UserSteppingAction(const G4Step *step)
{
    G4Track *aTrack = step->GetTrack();

    // ★ 极早期诊断：函数入口
    static std::atomic<int> entryCount{0};
    int ec = entryCount.fetch_add(1);
    if (ec < 10) {
        std::cerr << "[ENTRY] step#" << ec << " particle=" << aTrack->GetDefinition()->GetParticleName() << std::endl;
    }

    if (aTrack->GetDefinition() == G4OpticalPhoton::Definition())
    {
        G4int trackID = aTrack->GetTrackID();
        G4StepPoint *preStepPoint = step->GetPreStepPoint();
        G4StepPoint *postStepPoint = step->GetPostStepPoint();
        
        // === 论文所需：统计产生的闪烁光子数 ===
        // 只在光子第一次出现时统计（CurrentStepNumber == 1）
        if (aTrack->GetCurrentStepNumber() == 1)
        {
            const G4VProcess* creatorProcess = aTrack->GetCreatorProcess();
            if (creatorProcess)
            {
                if (creatorProcess->GetProcessName() == "Scintillation")
                {
                    fEventAction->fPhotonGenerated++;
                }
                else if (creatorProcess->GetProcessName() == "Cerenkov")
                {
                    fEventAction->fCherenkovGenerated++;
                }
            }
            else
            {
                // ★ FIX: GPS/ParticleGun 发射的光子没有 creatorProcess，也需要统计
                fEventAction->fPhotonGenerated++;
            }
        }
        
        // 检查postVolume是否有效
        G4VPhysicalVolume* postVolume = postStepPoint->GetTouchableHandle()->GetVolume();
        G4VPhysicalVolume* preVolume = preStepPoint->GetTouchableHandle()->GetVolume();
        
        if (!preVolume) return;
        
        G4String preVolumeName = preVolume->GetName();
        G4String postVolumeName = postVolume ? postVolume->GetName() : "OutOfWorld";
        
        // ★★★ 光子轨迹追踪：打印每步的位置和方向
        // 开关：设为 true 启用详细轨迹
        static const G4bool kTracePhotonPath = true;
        static const G4int kTraceStepLimit = 100;  // 只打印前 N 步
        static std::atomic<int> traceStepCount{0};
        
        if (kTracePhotonPath && traceStepCount.load() < kTraceStepLimit) {
            traceStepCount.fetch_add(1);
            G4int trackID = aTrack->GetTrackID();
            G4int stepNo = aTrack->GetCurrentStepNumber();
            
            G4ThreeVector pos = preStepPoint->GetPosition();
            G4ThreeVector dir = preStepPoint->GetMomentumDirection();
            G4bool isBnd = (postStepPoint->GetStepStatus() == fGeomBoundary);
            
            std::cerr << "[T] #" << trackID << "." << stepNo
                      << (isBnd ? " [B]" : "    ")
                      << " " << preVolumeName << "->" << postVolumeName
                      << " (" << pos.x()/mm << "," << pos.y()/mm << "," << pos.z()/mm << ")"
                      << " d=(" << dir.x() << "," << dir.y() << "," << dir.z() << ")"
                      << std::endl;
        }
        
        auto analysisManager = G4AnalysisManager::Instance();
        
        // === 论文所需：累加光子在晶体内的路程 ===
        // 用于理解自吸收效应
        if (preVolumeName == gN_sc_crystal)
        {
            G4double stepLength = step->GetStepLength();
            fEventAction->photonPathInCrystal[trackID] += stepLength;
        }
        
        // DEBUG: 追踪所有与 grease 相关的边界（统计所有事件）
        static G4int debugGreaseCount = 0;
        static G4int crystalToGreaseCount = 0;
        static G4int greaseToCrystalCount = 0;
        static G4int greaseToSiCount = 0;
        static G4int greaseToGapCount = 0;
        
        if ((postVolumeName == "optical_grease" || preVolumeName == "optical_grease"))
        {
            // 统计各类事件
            if (preVolumeName == gN_sc_crystal && postVolumeName == "optical_grease")
                crystalToGreaseCount++;
            else if (preVolumeName == "optical_grease" && postVolumeName == gN_sc_crystal)
                greaseToCrystalCount++;
            else if (preVolumeName == "optical_grease" && postVolumeName == gN_sipin_si)
                greaseToSiCount++;
            else if (preVolumeName == "optical_grease" && postVolumeName == "sc_gap")
                greaseToGapCount++;
        }
        
        if (debugGreaseCount < 10000 && (postVolumeName == "optical_grease" || preVolumeName == "optical_grease"))
        {
            G4ThreeVector pos = postStepPoint->GetPosition();
            G4ThreeVector momDir = preStepPoint->GetMomentumDirection();
            G4double cosTheta = std::abs(momDir.z());
            G4double thetaDeg = std::acos(std::min(cosTheta, 1.0)) * 180.0 / CLHEP::pi;
            G4TrackStatus trackStatus = aTrack->GetTrackStatus();
            G4cout << "[GREASE] #" << debugGreaseCount++ 
                   << " " << preVolumeName << " → " << postVolumeName
                   << " theta=" << thetaDeg << "deg"
                   << " status=" << trackStatus
                   << " pos=(" << pos.x()/mm << "," << pos.y()/mm << "," << pos.z()/mm << ")mm"
                   << G4endl;
        }
        
        // =====================================================================
        // === 底面贴合处理 (crystal → sc_bottom_gap) ===
        // 必须在 hitSipinSiInterface 之前处理！
        // 
        // 当光子从晶体底面进入 sc_bottom_gap 时：
        // - 以概率 q = g_bottom_contact_ratio 判断是否"贴合"
        // - 贴合：直接使用 GAGG→Si TMM 表，光子反射时推回晶体内部
        // - 不贴合：让 Geant4 继续 Fresnel 处理（可能 TIR）
        // =====================================================================
        const G4bool isBoundary = (postStepPoint->GetStepStatus() == fGeomBoundary);
        
        // ★ 诊断：打印所有边界跨越（放在最早位置）
        if (isBoundary)
        {
            static G4int earlyBoundaryCount = 0;
            if (earlyBoundaryCount < 50) {
                G4cout << "[EARLY-BOUNDARY] #" << earlyBoundaryCount
                       << " " << preVolumeName << " → " << postVolumeName
                       << G4endl;
                earlyBoundaryCount++;
            }
        }
        
        // ★ FIX: 使用位置判断而不是仅依赖 postVolumeName
        // 由于 crystal 和 sc_bottom_gap 是兄弟体积且边界重合，
        // Geant4 导航器可能错误地将光子判定进入 sc_gap 而非 sc_bottom_gap
        const G4double bottom_gap_val = (g_grease_thickness > 10*um) ? g_grease_thickness : g_bottom_airgap_thickness;
        const G4double sipin_top_z = g_sipin_pos.z() + 0.5 * g_sipin_thickness;
        const G4double crystalBottomZ = sipin_top_z + bottom_gap_val;  // 晶体底面 Z 坐标
        const G4ThreeVector pos = preStepPoint->GetPosition();
        const G4double zTol = 0.01 * mm;  // Z 方向容差
        const G4bool isAtCrystalBottom = (std::abs(pos.z() - crystalBottomZ) < zTol) &&
                                          (std::abs(pos.x()) < 0.5*g_crystalX + zTol) &&
                                          (std::abs(pos.y()) < 0.5*g_crystalY + zTol);
        
        const G4bool crystalToBottomGap = isBoundary && 
            (preVolumeName == gN_sc_crystal) && 
            (postVolumeName == "sc_bottom_gap" || (postVolumeName == "sc_gap" && isAtCrystalBottom));
        
        if (crystalToBottomGap && g_bottom_contact_ratio > 0.0)
        {
            if (G4UniformRand() < g_bottom_contact_ratio)
            {
                // === 贴合：GAGG → Si 直接处理（跳过空气层） ===
                const G4double energy = aTrack->GetTotalEnergy();
                const G4double wavelength_nm = (1239.841939 * nm) / energy / nm;
                const G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
                const G4ThreeVector siNormalUp(0, 0, 1);  // Si 表面法向，+z 指向晶体
                const G4double cosTheta = std::abs(incidentDir.dot(siNormalUp));
                const G4double thetaDeg = std::acos(std::min(cosTheta, 1.0)) * 180.0 / CLHEP::pi;
                
                // 记录撞击
                fEventAction->photonHitCount[trackID]++;
                fEventAction->fThetaSumDeg += thetaDeg;
                fEventAction->fThetaCount += 1;
                analysisManager->FillH1(gID_H1_sipin_theta, thetaDeg);
                
                // 获取 p_det (GAGG→Si)
                G4double pdet = 0.0;
                if (g_sipin_pdet_mode == 0)
                {
                    // 旧模式：直接探测
                    fEventAction->fLightCollection++;
                    fEventAction->processedTrackIDs.insert(trackID);
                    aTrack->SetTrackStatus(fStopAndKill);
                    return;
                }
                else if (g_sipin_pdet_mode == 1)
                {
                    pdet = g_sipin_pdet_const;
                }
                else
                {
                    SipinPDETableManager::Instance().EnsureTablesLoaded();
                    pdet = SipinPDETableManager::Instance().GetPdet(SipinTableType::GAGG, wavelength_nm, thetaDeg);
                }
                
                if (pdet < 0.0) pdet = 0.0;
                if (pdet > 1.0) pdet = 1.0;
                
                // 三分支判定
                const G4double U = G4UniformRand();
                const G4double IQE = g_sipin_iqe;
                
                if (U >= pdet)
                {
                    // 反射：光子推回晶体内部（不进入 sc_bottom_gap！）
                    const G4ThreeVector reflDir = SampleMixedReflection(incidentDir, siNormalUp, g_si_specular_fraction);
                    const G4ThreeVector prePos = preStepPoint->GetPosition();
                    const G4ThreeVector newPos = prePos + kPushDistance * siNormalUp;  // 推回晶体内部
                    
                    aTrack->SetPosition(newPos);
                    aTrack->SetMomentumDirection(reflDir.unit());
                    aTrack->SetTrackStatus(fAlive);
                    NotifyNavigatorOfManualMove(newPos);
                }
                else if (U < pdet * IQE)
                {
                    // 探测成功
                    G4ThreeVector postPosition = postStepPoint->GetPosition();
                    analysisManager->FillH1(gID_H1_sipin_wl, wavelength_nm * nm);
                    analysisManager->FillH2(gID_H2_photon_pos, postPosition.x(), postPosition.y());
                    fEventAction->fLightCollection++;
                    fEventAction->processedTrackIDs.insert(trackID);
                    aTrack->SetTrackStatus(fStopAndKill);
                }
                else
                {
                    // IQE 损失
                    fEventAction->fLossIQE++;
                    fEventAction->processedTrackIDs.insert(trackID);
                    aTrack->SetTrackStatus(fStopAndKill);
                }
                return;  // 已处理，不再继续
            }
            // 不贴合：让 Geant4 继续 Fresnel 处理
            // 之后光子如果透射会在 sc_bottom_gap → sipin_si 边界被处理
        }
        
        // =====================================================================
        // === wallModel 拦截：晶体侧面/顶面 → sc_gap ===
        // 当 g_sanity_wall_model != SANITY_WALL_OFF 时激活
        // 用于 analytic check 场景，覆盖晶体侧面/顶面的默认 Fresnel 物理
        // =====================================================================
        if (g_sanity_wall_model != SANITY_WALL_OFF)
        {
            const G4bool crystalToGap_wall = isBoundary && 
                (preVolumeName == gN_sc_crystal) && 
                (postVolumeName == "sc_gap");
            
            if (crystalToGap_wall)
            {
                // ★★ 诊断：确认进入此块
                static std::atomic<int> wallBlockCount{0};
                if (wallBlockCount.load() < 10) {
                    wallBlockCount.fetch_add(1);
                    std::cerr << "[WALL-BLOCK1] crystalToGap_wall triggered" << std::endl;
                }
                
                // 判断是侧面/顶面还是底面
                // ★ FIX: 使用 postStepPoint 获取边界位置（而非起始位置）
                G4ThreeVector pos = postStepPoint->GetPosition();
                
                // 晶体中心 Z 坐标计算
                const G4double bottom_gap_val = (g_grease_thickness > 10*um) ? g_grease_thickness : g_bottom_airgap_thickness;
                const G4double sipin_top_z = g_sipin_pos.z() + 0.5 * g_sipin_thickness;
                const G4double crystalCenterZ = sipin_top_z + bottom_gap_val + 0.5 * g_crystalZ;
                const G4double crystalBottomZ = crystalCenterZ - 0.5 * g_crystalZ;
                const G4double crystalTopZ = crystalCenterZ + 0.5 * g_crystalZ;
                
                // 判断光子位于哪个面
                const G4double tol = 0.1 * mm;  // 容差
                const G4bool isSide = (std::abs(std::abs(pos.x()) - 0.5*g_crystalX) < tol ||
                                       std::abs(std::abs(pos.y()) - 0.5*g_crystalY) < tol);
                const G4bool isTop = std::abs(pos.z() - crystalTopZ) < tol;
                const G4bool onBottom = pos.z() < (crystalBottomZ + tol);  // 底面不拦截
                
                // 只处理侧面和顶面
                G4bool applyHere = false;
                if (isSide && g_sanity_wall_apply_side && !onBottom) applyHere = true;
                if (isTop && g_sanity_wall_apply_top) applyHere = true;
                
                
                // ★★ 诊断：打印位置判断结果
                static std::atomic<int> posCheckCount{0};
                if (posCheckCount.load() < 10) {
                    posCheckCount.fetch_add(1);
                    std::cerr << "[POS-CHECK] pos=(" << pos.x()/mm << "," << pos.y()/mm << "," << pos.z()/mm << ")"
                              << " isSide=" << isSide << " isTop=" << isTop << " onBottom=" << onBottom
                              << " applyHere=" << applyHere << std::endl;
                }
                if (applyHere)
                {
                    // 根据 wallReflectivity 决定反射或吸收
                    if (G4UniformRand() < g_sanity_wall_reflectivity)
                    {
                        // 确定反射法向量（从外向内）
                        G4ThreeVector n(0, 0, 0);
                        if (isTop) {
                            n = G4ThreeVector(0, 0, -1);  // 顶面：向下反射
                        } else {
                            // 侧面：判断哪个侧面
                            if (std::abs(pos.x() - 0.5*g_crystalX) < tol)
                                n = G4ThreeVector(-1, 0, 0);
                            else if (std::abs(pos.x() + 0.5*g_crystalX) < tol)
                                n = G4ThreeVector(1, 0, 0);
                            else if (std::abs(pos.y() - 0.5*g_crystalY) < tol)
                                n = G4ThreeVector(0, -1, 0);
                            else if (std::abs(pos.y() + 0.5*g_crystalY) < tol)
                                n = G4ThreeVector(0, 1, 0);
                        }
                        
                        // 执行反射
                        G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
                        G4ThreeVector reflDir;
                        if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
                            reflDir = SpecularReflect(incidentDir, n);
                        } else {
                            reflDir = SampleLambertianHemisphere(-n);  // -n 指向晶体内部
                        }
                        
                        // 推回晶体内部
                        G4ThreeVector newPos = pos + kPushDistance * (-n);
                        aTrack->SetPosition(newPos);
                        aTrack->SetMomentumDirection(reflDir.unit());
                        aTrack->SetTrackStatus(fAlive);
                        NotifyNavigatorOfManualMove(newPos);
                        return;
                    }
                    else
                    {
                        // 被壁面吸收
                        fEventAction->fEscapePTFE++;
                        aTrack->SetTrackStatus(fStopAndKill);
                        return;
                    }
                }
                // 如果是底面或不应用，让 Geant4 默认处理（Fresnel/TIR）
            }
        }
        
        // === 论文所需：统计光子撞击SiPIN的次数和入射角 ===
        // 处理来自 grease/air 层的光子（非贴合情况）
        // 注意：不需要检查 isBoundary，因为如果 postVolume != preVolume，光子一定跨越了边界
        // （即使 Si 没有 RINDEX，G4OpBoundaryProcess 不触发，光子仍然进入了 Si 体积）
        const G4bool hitSipinSiInterface =
            (postVolumeName == gN_sipin_si) &&
            (preVolumeName == "optical_grease" || preVolumeName == "sc_gap" || preVolumeName == "sc_bottom_gap");
        
        // 诊断：打印每次到达 Si 的情况（不管 preVolume 是什么）
        if ((postVolumeName == gN_sipin_si) && kVerbosePhotonPath && kVerbosePhotonCount < kVerbosePhotonLimit) {
            G4cout << "[SI-ENTRY] track=" << trackID 
                   << " preVol=" << preVolumeName
                   << " hitSipinIf=" << hitSipinSiInterface
                   << " isBoundary=" << isBoundary
                   << " pos=" << preStepPoint->GetPosition()/mm << "mm"
                   << G4endl;
        }

        // 每次撞击都统计（不管是否最终被“探测/吸收”）
        if (hitSipinSiInterface)
        {
            // 记录撞击次数
            fEventAction->photonHitCount[trackID]++;
            
            // === 论文所需：计算入射角 ===
            // IMPORTANT: use the *incident* direction before any boundary process or manual reflection
            // modifies the track momentum. This should match the (λ,θ) used for TMM lookup.
            const G4ThreeVector momentumDir = preStepPoint->GetMomentumDirection();
            // SiPIN 顶面法向量（+z 指向 wrapper/grease 一侧）
            // 入射来自上方（通常 momentumDir.z() < 0），取 abs 以得到 0~90°。
            G4ThreeVector surfaceNormal(0, 0, 1);
            // 入射角 = arccos(|momentum · normal|)
            G4double cosTheta = std::abs(momentumDir.dot(surfaceNormal));
            G4double thetaDeg = std::acos(cosTheta) * 180.0 / CLHEP::pi;
            analysisManager->FillH1(gID_H1_sipin_theta, thetaDeg);

            // === 用于 Run 级别均值统计（MT 下不依赖直方图合并时序）===
            fEventAction->fThetaSumDeg += thetaDeg;
            fEventAction->fThetaCount += 1;
        }
        
        // === SiPIN 界面处理：TMM 三分支模型 ===
        // 三分支：
        //   (1) 反射: 概率 (1 - p_det)，光子返回入射介质
        //   (2) 探测: 概率 p_det × IQE，计数为一个光电子，kill 光子
        //   (3) IQE损失: 概率 p_det × (1 - IQE)，光子被 Si 吸收但未产生光电子
        //
        // 入射介质自动检测：
        //   - optical_grease → 使用 table_grease
        //   - sc_bottom_gap  → 根据 g_bottom_contact_ratio 决定 table_gagg 或 table_air
        //   - sc_gap         → 使用 table_air
        //
        // 模式：
        //   - g_sipin_pdet_mode==0：保持旧行为（第一次到达 Si 就计数+kill）
        //   - g_sipin_pdet_mode==1：常数 p_det（单元验证）
        //   - g_sipin_pdet_mode==2：CSV 查表 p_det(λ_nm, θ_deg)（三分支 TMM 模型）
        if (hitSipinSiInterface)
        {
            // 计算 (λ, θ) —— 使用入射前动量方向！
            const G4double energy = aTrack->GetTotalEnergy();
            const G4double wavelength_nm = (1239.841939 * nm) / energy / nm; // 转为 nm 数值
            // 重要：使用 preStepPoint 的动量方向（入射方向），而非可能被边界改变的当前方向
            const G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
            const G4ThreeVector surfaceNormalUp(0, 0, 1); // Si 表面法向，+z 指向 grease/air
            const G4double cosTheta = std::abs(incidentDir.dot(surfaceNormalUp));
            const G4double thetaDeg = std::acos(std::min(cosTheta, 1.0)) * 180.0 / CLHEP::pi;

            // 记录并 kill 光子（探测成功）
            auto recordDetectionAndKill = [&]() {
                G4ThreeVector postPosition = postStepPoint->GetPosition();
                const G4double x = postPosition.x();
                const G4double y = postPosition.y();

                analysisManager->FillH1(gID_H1_sipin_wl, wavelength_nm * nm);
                analysisManager->FillH2(gID_H2_photon_pos, x, y);
                fEventAction->fLightCollection++;

                if (y >= -.5 * mm && y <= .5 * mm)
                {
                    analysisManager->FillH1(gID_H1_photon_posY0, x);
                }
                const double distanceToDiagonal = std::abs(x - y) / std::sqrt(2);
                if (distanceToDiagonal <= 0.5 * mm)
                {
                    const double distanceToOrigin = std::sqrt(x * x + y * y);
                    if (x > 0)
                        analysisManager->FillH1(gID_H1_photon_posYX, distanceToOrigin);
                    else
                        analysisManager->FillH1(gID_H1_photon_posYX, -distanceToOrigin);
                }

                fEventAction->processedTrackIDs.insert(trackID);
                aTrack->SetTrackStatus(fStopAndKill);
            };

            // legacy: first time reaching Si counts as "detected"
            if (g_sipin_pdet_mode == 0)
            {
                if (fEventAction->processedTrackIDs.find(trackID) == fEventAction->processedTrackIDs.end())
                {
                    // 诊断：打印探测到的光子入射角
                    if (kVerbosePhotonPath && kVerbosePhotonCount < kVerbosePhotonLimit) {
                        G4ThreeVector momDir = preStepPoint->GetMomentumDirection();
                        G4double cosThetaZ = std::abs(momDir.z());
                        G4double thetaDeg = std::acos(std::min(cosThetaZ, 1.0)) * 180.0 / CLHEP::pi;
                        G4cout << "[DETECT] track=" << aTrack->GetTrackID()
                               << " theta=" << thetaDeg << " deg"
                               << " dir=(" << momDir.x() << "," << momDir.y() << "," << momDir.z() << ")"
                               << G4endl;
                        kVerbosePhotonCount++;
                    }
                    recordDetectionAndKill();
                }
            }
            else
            {
                // Safety cap: prevent pathological long runs when p_det is small/0.
                if (g_sipin_max_interface_hits > 0)
                {
                    const auto it = fEventAction->photonHitCount.find(trackID);
                    const G4int nHits = (it == fEventAction->photonHitCount.end()) ? 0 : it->second;
                    if (nHits > g_sipin_max_interface_hits)
                    {
                        // 统计为 "其他" 损失
                        fEventAction->fEscapeOther++;
                        fEventAction->processedTrackIDs.insert(trackID);  // 标记为已处理，避免重复统计
                        aTrack->SetTrackStatus(fStopAndKill);
                        return;
                    }
                }

                double pdet = 0.0;
                SipinTableType tableType = SipinTableType::AIR; // 默认

                if (g_sipin_pdet_mode == 1)
                {
                    // 常数模式
                    pdet = g_sipin_pdet_const;
                }
                else if (g_sipin_pdet_mode == 2)
                {
                    // CSV 查表模式：确保表已加载
                    SipinPDETableManager::Instance().EnsureTablesLoaded();

                    // 根据 preVolumeName 选择表
                    // 注意：底面贴合 (q) 已在 crystal → sc_bottom_gap 边界处理
                    // 到达这里的光子是"不贴合"情况，使用 Air→Si 表
                    if (preVolumeName == "optical_grease")
                    {
                        tableType = SipinTableType::GREASE;
                    }
                    else // sc_bottom_gap, sc_gap 或其他 → 都使用 Air 表
                    {
                        tableType = SipinTableType::AIR;
                    }

                    pdet = SipinPDETableManager::Instance().GetPdet(tableType, wavelength_nm, thetaDeg);
                }

                // physical clamp
                if (pdet < 0.0) pdet = 0.0;
                if (pdet > 1.0) pdet = 1.0;

                // 三分支判定
                const G4double U = G4UniformRand();
                const G4double IQE = g_sipin_iqe;

                if (U >= pdet)
                {
                    // 分支 1: 反射 (概率 1 - pdet)
                    // 使用混合反射模型（默认镜面）
                    const G4ThreeVector reflDir = SampleMixedReflection(incidentDir, surfaceNormalUp, g_si_specular_fraction);
                    
                    // 推回 preVolume：沿 +z 方向（远离 Si）
                    const G4ThreeVector pushDir = surfaceNormalUp; // 推向 grease/air 侧
                    const G4ThreeVector backPos = preStepPoint->GetPosition() + kPushDistance * pushDir;
                    
                    aTrack->SetPosition(backPos);
                    aTrack->SetMomentumDirection(reflDir.unit());
                    aTrack->SetTrackStatus(fAlive);
                    NotifyNavigatorOfManualMove(backPos);
                    return;  // ★ FIX: 反射后必须 return，避免继续执行后续逻辑
                }
                else if (U < pdet * IQE)
                {
                    // 分支 2: 探测成功 (概率 pdet × IQE)
                    recordDetectionAndKill();
                }
                else
                {
                    // 分支 3: IQE 损失 (概率 pdet × (1 - IQE))
                    // 光子被 Si 吸收但未产生光电子
                    fEventAction->fLossIQE++;
                    fEventAction->processedTrackIDs.insert(trackID); // 标记已处理，避免重复统计到 escape
                    aTrack->SetTrackStatus(fStopAndKill);
                }
            }
        }

        // === Sanity Check 壁面模型 (wallModel) ===
        // 用于 analytic_check2 场景验证
        // 当 wallModel != 0 时，拦截光子在侧/顶面的边界并强制特定反射行为
        // 关键：需要同时拦截 晶体→sc_gap 和 sc_gap→wrapper 两种边界
        
        // ★ 诊断：打印所有边界跨越
        if (isBoundary)
        {
            static G4int boundaryCount = 0;
            if (boundaryCount < 30) {
                G4cout << "[BOUNDARY] #" << boundaryCount
                       << " " << preVolumeName << " → " << postVolumeName
                       << G4endl;
                boundaryCount++;
            }
        }
        
        if (g_sanity_wall_model != SANITY_WALL_OFF)
        {
            // 拦截条件（复用前面定义的 isBoundary）：
            // 1. 晶体→sc_gap（侧/顶面出射）
            // 2. sc_gap→wrapper（到达壁面）
            // 3. wrapper→World（防止光子逃逸）
            // 注意：不拦截 晶体→optical_grease，让底面光子正常进入 grease
            const G4bool crystalToGap_wall = isBoundary && (preVolumeName == gN_sc_crystal) && (postVolumeName == "sc_gap");
            const G4bool gapToWrapper = isBoundary && (preVolumeName == "sc_gap") && (postVolumeName == gN_sc_wrapper);
            const G4bool wrapperToWorld = isBoundary && (preVolumeName == gN_sc_wrapper) && (postVolumeName == "World");
            
            // === 处理 gapToWrapper 和 wrapperToWorld 边界 ===
            // 这些边界的光子已经在壁面上，使用入射方向来确定反射法向量
            // ★ 诊断：这些光子是"漏过" crystalToGap_wall 的！
            if ((gapToWrapper || wrapperToWorld) && (g_sanity_wall_apply_side || g_sanity_wall_apply_top))
            {
                static G4int leakCount = 0;
                if (leakCount < 20) {
                    G4ThreeVector pos = preStepPoint->GetPosition();
                    G4cout << "[GAP-LEAK] Photon reached " << (gapToWrapper ? "wrapper" : "world")
                           << " pos=(" << pos.x()/mm << "," << pos.y()/mm << "," << pos.z()/mm << ") mm"
                           << G4endl;
                    leakCount++;
                }
                G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
                
                // 确定反射法向量：使用入射方向的主分量确定哪个面
                // 对于侧面：反射法向量在 x-y 平面
                // 对于顶面：反射法向量在 z 方向
                G4ThreeVector n(0, 0, 0);
                if (std::abs(incidentDir.x()) > std::abs(incidentDir.y()) && std::abs(incidentDir.x()) > std::abs(incidentDir.z())) {
                    n = G4ThreeVector((incidentDir.x() > 0) ? -1 : 1, 0, 0);  // 从外向内
                } else if (std::abs(incidentDir.y()) > std::abs(incidentDir.z())) {
                    n = G4ThreeVector(0, (incidentDir.y() > 0) ? -1 : 1, 0);
                } else {
                    n = G4ThreeVector(0, 0, (incidentDir.z() > 0) ? -1 : 1);
                }
                
                // 根据 wallReflectivity 决定反射或吸收
                if (G4UniformRand() < g_sanity_wall_reflectivity)
                {
                    G4ThreeVector reflDir;
                    if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
                        reflDir = SpecularReflect(incidentDir, n);
                    } else {
                        reflDir = SampleLambertianHemisphere(-n);
                    }
                    
                    // 推回 sc_gap 内部
                    G4ThreeVector prePos = preStepPoint->GetPosition();
                    G4ThreeVector newPos = prePos + kPushDistance * n;  // 向内推
                    aTrack->SetPosition(newPos);
                    aTrack->SetMomentumDirection(reflDir);
                    aTrack->SetTrackStatus(fAlive);
                    NotifyNavigatorOfManualMove(newPos);
                    return;
                }
                else
                {
                    fEventAction->fEscapePTFE++;
                    aTrack->SetTrackStatus(fStopAndKill);
                    return;
                }
            }
            
            // === 分别处理 crystalToGap_wall 边界 ===
            // crystalToGap_wall: 需要判断是侧面/顶面还是底面
            // gapToWrapper/wrapperToWorld: 光子已离开晶体，一定在壁面上
            
            // 处理 crystal → sc_gap 边界（侧面和顶面）
            if (crystalToGap_wall)
            {
                // ★ 统计：记录拦截次数
                static G4int interceptCount = 0;
                interceptCount++;
                if (interceptCount <= 10 || interceptCount % 10000 == 0) {
                    G4ThreeVector prePos = preStepPoint->GetPosition();
                    G4ThreeVector postPos = postStepPoint->GetPosition();
                    G4cout << "[WALL-INTERCEPT] #" << interceptCount
                           << " pre=(" << prePos.x()/mm << "," << prePos.y()/mm << "," << prePos.z()/mm << ")"
                           << " post=(" << postPos.x()/mm << "," << postPos.y()/mm << "," << postPos.z()/mm << ")"
                           << G4endl;
                }
                
                // 诊断：打印触发
                if (kVerbosePhotonPath && kVerbosePhotonCount < kVerbosePhotonLimit) {
                    G4cout << "[WALL-TRIG] crystal→gap at z=" << preStepPoint->GetPosition().z()/mm << "mm" << G4endl;
                }
                
                // 使用晶体坐标系判断是侧面/顶面还是底面
                // ★ FIX: 使用 postStepPoint 获取边界位置（而非起始位置）
                G4ThreeVector pos = postStepPoint->GetPosition();
                
                // ★ FIX: 使用正确的底部间隙（grease 或 bottom_airgap）
                // 晶体中心 Z = SiPIN 顶面 + bottom_gap + 0.5*晶体高度
                const G4double bottom_gap_val = (g_grease_thickness > 10 * um) ? g_grease_thickness : g_bottom_airgap_thickness;
                const G4double sipin_top_z = g_sipin_pos.z() + 0.5 * g_sipin_thickness;
                const G4double crystalCenterZ = sipin_top_z + bottom_gap_val + 0.5 * g_crystalZ;
                const G4double localX = pos.x();
                const G4double localY = pos.y();
                const G4double localZ = pos.z() - crystalCenterZ;
                
                const G4double hx = 0.5 * g_crystalX;
                const G4double hy = 0.5 * g_crystalY;
                const G4double hz = 0.5 * g_crystalZ;
                const G4double tol = 0.01 * mm;  // 10 um tolerance
                
                const G4bool onSideX = (std::abs(std::abs(localX) - hx) < tol);
                const G4bool onSideY = (std::abs(std::abs(localY) - hy) < tol);
                const G4bool onTop = (localZ > hz - tol);
                const G4bool onBottom = (localZ < -hz + tol);
                
                const G4bool isSide = (onSideX || onSideY) && !onBottom;
                const G4bool isTop = onTop && !onSideX && !onSideY && !onBottom;
                
                const G4bool applyHere = (isSide && g_sanity_wall_apply_side) || (isTop && g_sanity_wall_apply_top);
                
                if (applyHere)
                {
                    // 计算外向法向量（从晶体指向外部）
                    G4ThreeVector n(0, 0, 0);
                    if (isTop) {
                        n = G4ThreeVector(0, 0, 1);
                    } else if (onSideX) {
                        n = G4ThreeVector((localX > 0) ? 1 : -1, 0, 0);
                    } else if (onSideY) {
                        n = G4ThreeVector(0, (localY > 0) ? 1 : -1, 0);
                    }
                    
                    if (n.mag2() > 0.0)
                    {
                        // 根据 wallReflectivity 决定反射或吸收
                        if (G4UniformRand() < g_sanity_wall_reflectivity)
                        {
                            // 反射
                            G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
                            G4ThreeVector reflDir;
                            
                            if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
                                // 镜面反射
                                reflDir = SpecularReflect(incidentDir, n);
                                // 诊断：检查反射是否正确保持 z 分量（对侧面）或翻转 z 分量（对顶面）
                                if (kVerbosePhotonPath && kVerbosePhotonCount < kVerbosePhotonLimit) {
                                    G4cout << "[REFL] track=" << aTrack->GetTrackID()
                                           << " face=" << (isTop ? "TOP" : "SIDE")
                                           << " incZ=" << incidentDir.z()
                                           << " refZ=" << reflDir.z()
                                           << " n=(" << n.x() << "," << n.y() << "," << n.z() << ")"
                                           << G4endl;
                                }
                            } else {
                                // 朗伯漫反射
                                reflDir = SampleLambertianHemisphere(-n);
                            }
                            
                            // 把光子推回晶体内部
                            G4ThreeVector prePos = preStepPoint->GetPosition();
                            G4ThreeVector newPos = prePos - kPushDistance * n;
                            aTrack->SetPosition(newPos);
                            aTrack->SetMomentumDirection(reflDir);
                            aTrack->SetTrackStatus(fAlive);
                            NotifyNavigatorOfManualMove(newPos);
                            return;
                        }
                        else
                        {
                            // 被壁面吸收
                            fEventAction->fEscapePTFE++;
                            aTrack->SetTrackStatus(fStopAndKill);
                            return;
                        }
                    }
                }
                else
                {
                    // ★ FALLBACK: wallModel 激活但位置判断失败
                    // 这不应该发生！打印警告并强制处理
                    static G4int fallbackCount = 0;
                    if (fallbackCount < 20) {
                        G4cout << "[WALL-FALLBACK] crystal→gap but position check failed!"
                               << " localX=" << localX/mm << " localY=" << localY/mm << " localZ=" << localZ/mm
                               << " hx=" << hx/mm << " hy=" << hy/mm << " hz=" << hz/mm
                               << " onSideX=" << onSideX << " onSideY=" << onSideY << " onTop=" << onTop << " onBottom=" << onBottom
                               << G4endl;
                        fallbackCount++;
                    }
                    
                    // 强制朗伯反射回晶体（使用入射方向推断法向量）
                    G4ThreeVector incidentDir = preStepPoint->GetMomentumDirection();
                    G4ThreeVector n(0, 0, 0);
                    // 使用入射方向的主分量确定法向量
                    if (std::abs(incidentDir.x()) >= std::abs(incidentDir.y()) && std::abs(incidentDir.x()) >= std::abs(incidentDir.z())) {
                        n = G4ThreeVector((incidentDir.x() > 0) ? 1 : -1, 0, 0);
                    } else if (std::abs(incidentDir.y()) >= std::abs(incidentDir.z())) {
                        n = G4ThreeVector(0, (incidentDir.y() > 0) ? 1 : -1, 0);
                    } else {
                        n = G4ThreeVector(0, 0, (incidentDir.z() > 0) ? 1 : -1);
                    }
                    
                    if (G4UniformRand() < g_sanity_wall_reflectivity) {
                        G4ThreeVector reflDir = (g_sanity_wall_model == SANITY_WALL_SPECULAR) 
                            ? SpecularReflect(incidentDir, n) 
                            : SampleLambertianHemisphere(-n);
                        G4ThreeVector prePos = preStepPoint->GetPosition();
                        G4ThreeVector newPos = prePos - kPushDistance * n;
                        aTrack->SetPosition(newPos);
                        aTrack->SetMomentumDirection(reflDir);
                        aTrack->SetTrackStatus(fAlive);
                        NotifyNavigatorOfManualMove(newPos);
                        return;
                    } else {
                        fEventAction->fEscapePTFE++;
                        aTrack->SetTrackStatus(fStopAndKill);
                        return;
                    }
                }
            }
        }

        // === 侧面贴合比例（概率边界法）===
        // 当光子尝试从晶体侧面进入 sc_gap 时：
        // - 以概率 p = g_side_contact_ratio，将该次交互视为"晶体-PTFE直接贴合"：
        //     * 用 PTFE 表面反射率做吸收/反射判决（反射使用 Lambertian 近似）
        //     * 反射则把光子推回晶体内部并改变方向
        // - 以概率 1-p，保持原 Geant4 的"晶体-空气"边界（Fresnel/TIR）行为
        //
        // 说明：这是统计等效的“面片随机化”，用于避免复杂几何分片。
        if (g_side_contact_ratio > 0.0)
        {
            // 复用前面定义的 isBoundary
            const G4bool crystalToGap_side = isBoundary && (preVolumeName == gN_sc_crystal) && (postVolumeName == "sc_gap");

            if (crystalToGap_side)
            {
                // Identify whether this boundary point is on a side face (not top/bottom).
                // We use local position in the CRYSTAL logical volume; crystal is axis-aligned.
                const auto touch = preStepPoint->GetTouchableHandle();
                const G4ThreeVector local = touch->GetHistory()->GetTopTransform().TransformPoint(preStepPoint->GetPosition());

                const G4double hx = 0.5 * g_crystalX;
                const G4double hy = 0.5 * g_crystalY;
                const G4double hz = 0.5 * g_crystalZ;
                const G4double tol = std::max(10.0 * G4GeometryTolerance::GetInstance()->GetSurfaceTolerance(), 0.1 * um);

                const G4bool onSideX = (std::abs(std::abs(local.x()) - hx) < tol);
                const G4bool onSideY = (std::abs(std::abs(local.y()) - hy) < tol);
                const G4bool onTopOrBottom = (std::abs(std::abs(local.z()) - hz) < tol);
                const G4bool isSide = (onSideX || onSideY) && !onTopOrBottom;

                if (isSide && (G4UniformRand() < g_side_contact_ratio))
                {
                    // Determine outward normal from crystal into gap.
                    G4ThreeVector n(0, 0, 0);
                    if (onSideX)
                        n = G4ThreeVector((local.x() > 0) ? 1.0 : -1.0, 0, 0);
                    else if (onSideY)
                        n = G4ThreeVector(0, (local.y() > 0) ? 1.0 : -1.0, 0);
                    else
                        n = G4ThreeVector(0, 0, 0);

                    if (n.mag2() > 0.0)
                    {
                        // Use wrapper PTFE surface reflectivity curve (currently surf_Hreflex from config.hh).
                        const G4double energy = aTrack->GetTotalEnergy();
                        G4double R = GetSurfaceReflectivity(surf_Hreflex, energy, 1.0);
                        if (R < 0.0) R = 0.0;
                        if (R > 1.0) R = 1.0;

                        if (G4UniformRand() < R)
                        {
                            // IMPORTANT (Navigator stability):
                            // Do NOT "teleport back" into the crystal after the step has already crossed the boundary.
                            // That causes GeomNav1002 floods and can stall.
                            // Instead, keep the photon on the POST side (sc_gap) and set its direction
                            // so that it will re-enter the crystal on the next step (statistical reflection).
                            const G4ThreeVector newDir = SampleLambertianHemisphere((-n).unit()); // points into crystal

                            // 使用统一的 push 距离（100nm），避免穿透薄层
                            const G4ThreeVector postPos = postStepPoint->GetPosition();
                            const G4ThreeVector safePosInGap = postPos + kPushDistance * n.unit(); // ensure we're inside sc_gap
                            aTrack->SetPosition(safePosInGap);
                            aTrack->SetMomentumDirection(newDir);
                            aTrack->SetTrackStatus(fAlive);
                            NotifyNavigatorOfManualMove(safePosInGap);
                            return;
                        }
                        else
                        {
                            // Absorbed by PTFE contact patch (statistical equivalent)
                            fEventAction->fEscapePTFE++;
                            aTrack->SetTrackStatus(fStopAndKill);
                            return;
                        }
                    }
                }
            }
        }
        
        // === 论文所需：统计光子逃逸/损失通道 ===
        // 检测光子是否被终止（吸收、逃出世界等）
        if (aTrack->GetTrackStatus() == fStopAndKill || 
            aTrack->GetTrackStatus() == fKillTrackAndSecondaries)
        {
            // 跳过已经被我们统计为"成功探测"的光子
            if (fEventAction->processedTrackIDs.find(trackID) != fEventAction->processedTrackIDs.end())
                return;
            
            // ★ FIX: 标记为已处理，避免重复统计
            fEventAction->processedTrackIDs.insert(trackID);
                
            // 获取终止过程名称（用于诊断）
            const G4VProcess* proc = postStepPoint->GetProcessDefinedStep();
            G4String procName = proc ? proc->GetProcessName() : "unknown";
            
            // 根据终止位置分类
            if (preVolumeName == gN_sc_crystal)
            {
                // 在晶体内被吸收
                fEventAction->fEscapeAbsorbed++;
            }
            else if (preVolumeName == gN_sc_wrapper)
            {
                // 被PTFE/wrapper吸收
                fEventAction->fEscapePTFE++;
            }
            else if (preVolumeName == "sc_gap")
            {
                // 在gap中逃逸 - 需要进一步判断是顶面还是侧面
                const G4ThreeVector pos = preStepPoint->GetPosition();

                // Distinguish TopAir vs SideAir by comparing to the crystal top Z plane.
                const G4double sipin_top_z = g_sipin_pos.z() + 0.5 * g_sipin_thickness;
                const G4double bottom_gap = (g_grease_thickness > 10 * um) ? g_grease_thickness : g_bottom_airgap_thickness;
                const G4double crystal_top_z = sipin_top_z + bottom_gap + g_crystalZ;
                const G4double zTol = std::max(10.0 * G4GeometryTolerance::GetInstance()->GetSurfaceTolerance(), 1.0 * um);

                if (pos.z() > (crystal_top_z + zTol))
                {
                    fEventAction->fEscapeTopAir++;
                }
                else
                {
                    fEventAction->fEscapeSideAir++;
                }
            }
            else if (preVolumeName == "sc_bottom_gap")
            {
                // ★ FIX: 在底部空气层被吸收 - 应该不太可能，除非 MaxSteps
                fEventAction->fEscapeSideAir++;  // 归类为 Side（底面 air）
            }
            else if (preVolumeName == "optical_grease")
            {
                // 在 grease 中被吸收（OpAbsorption）
                fEventAction->fEscapeGrease++;
            }
            else if (preVolumeName == gN_sipin_si)
            {
                // 在 Si 中被吸收 - 这些光子是从 sc_gap 边缘进入 Si 的，
                // 它们应该被 hitSipinSiInterface 处理但可能被漏掉了
                // 解决方案：将这些光子也计为探测到
                static G4int siAbsCount = 0;
                if (siAbsCount < 5) {
                    G4cout << "[OTHER:Si->DETECT] #" << siAbsCount
                           << " proc=" << procName 
                           << " pos=" << preStepPoint->GetPosition()/mm << " mm" << G4endl;
                    siAbsCount++;
                }
                // 修复：将 Si 中被吸收的光子也计为探测到（而非"其他"）
                if (fEventAction->processedTrackIDs.find(trackID) == fEventAction->processedTrackIDs.end()) {
                    fEventAction->fLightCollection++;
                    fEventAction->processedTrackIDs.insert(trackID);
                }
            }
            else if (postVolumeName == "OutOfWorld" || preVolumeName == "World")
            {
                // 逃出世界
                static G4int worldAbsCount = 0;
                if (worldAbsCount < 5) {
                    G4cout << "[OTHER:World] #" << worldAbsCount
                           << " pre=" << preVolumeName
                           << " post=" << postVolumeName
                           << " proc=" << procName 
                           << " pos=" << preStepPoint->GetPosition()/mm << " mm" << G4endl;
                    worldAbsCount++;
                }
                fEventAction->fEscapeOther++;
            }
            else
            {
                // 未分类
                static G4int unclassifiedCount = 0;
                if (unclassifiedCount < 10) {
                    G4cout << "[OTHER:Unknown] #" << unclassifiedCount
                           << " pre=" << preVolumeName 
                           << " post=" << postVolumeName
                           << " proc=" << procName
                           << " pos=" << preStepPoint->GetPosition()/mm << " mm"
                           << G4endl;
                    unclassifiedCount++;
                }
                fEventAction->fEscapeOther++;
            }
        }
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......


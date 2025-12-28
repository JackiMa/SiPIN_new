// SiPINLCSteppingAction.cc
// 
// 光学边界处理核心逻辑
// 
// 处理流程（按优先级）：
// 1. 光子产生统计（第一步）
// 2. 底面贴合处理：crystal → bottom_gap（概率 q）
// 3. Si 界面处理：bottom_gap → sipin_si（TMM 三分支）
// 4. wallModel 调试拦截（仅验证实验）
// 5. 侧面贴合处理：crystal → air_gap（概率 p）
// 6. 光子终止归类
//
// 光子去向分类（守恒）：
// - Detected: 被 Si 探测
// - LossIQE: 进入 Si 但 IQE 损失
// - AbsorbedCrystal: 被晶体自吸收
// - AbsorbedPTFE: 被 PTFE 吸收
// - AbsorbedGrease: 被 grease 吸收
// - EscapedTop: 从顶面逃逸
// - EscapedSide: 从侧面逃逸
// - EscapedOther: 其他（MaxHits等）

#include "SiPINLCSteppingAction.hh"
#include "SiPINLCEventAction.hh"
#include "OpticalBoundaryHelper.hh"
#include "GeometryRegistry.hh"
#include "SipinPDETable.hh"
#include "config.hh"

#include "G4Step.hh"
#include "G4Track.hh"
#include "G4OpticalPhoton.hh"
#include "G4AnalysisManager.hh"
#include "G4RandomTools.hh"
#include "G4VProcess.hh"

using namespace OpticalBoundary;

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCSteppingAction::SiPINLCSteppingAction(SiPINLCEventAction* event)
    : G4UserSteppingAction(), fEventAction(event)
{
}

SiPINLCSteppingAction::~SiPINLCSteppingAction()
{
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCSteppingAction::UserSteppingAction(const G4Step* step)
{
    G4Track* track = step->GetTrack();
    
    // 只处理光学光子
    if (track->GetDefinition() != G4OpticalPhoton::Definition()) {
        return;
    }
    
    G4StepPoint* prePoint = step->GetPreStepPoint();
    G4StepPoint* postPoint = step->GetPostStepPoint();
    
    G4VPhysicalVolume* preVol = prePoint->GetTouchableHandle()->GetVolume();
    G4VPhysicalVolume* postVol = postPoint->GetTouchableHandle()->GetVolume();
    
    if (!preVol) return;
    
    const G4String preVolName = preVol->GetName();
    const G4String postVolName = postVol ? postVol->GetName() : "OutOfWorld";
    const G4int trackID = track->GetTrackID();
    const G4bool isBoundary = (postPoint->GetStepStatus() == fGeomBoundary);
    
    // ====================================================================
    // 1. 光子产生统计（仅第一步）
    // ====================================================================
    if (track->GetCurrentStepNumber() == 1) {
        CountPhotonGeneration(track);
    }
    
    // ====================================================================
    // 2. 累加光子在晶体内的路程
    // ====================================================================
    if (preVolName == gN_sc_crystal) {
        fEventAction->photonPathInCrystal[trackID] += step->GetStepLength();
    }
    
    // ====================================================================
    // 3. 底面贴合处理：crystal → bottom_gap
    // ====================================================================
    if (isBoundary && preVolName == gN_sc_crystal && 
        (postVolName == gN_bottom_gap || IsAtCrystalBottom(prePoint->GetPosition()))) {
        
        if (g_bottom_contact_ratio > 0.0 && G4UniformRand() < g_bottom_contact_ratio) {
            if (HandleBottomContact(track, step)) {
                return;  // 已处理
            }
        }
        // 不贴合：让 Geant4 Fresnel 处理
    }
    
    // ====================================================================
    // 4. Si 界面处理：bottom_gap → sipin_si
    // ====================================================================
    if (isBoundary && postVolName == gN_sipin_si && preVolName == gN_bottom_gap) {
        
        if (HandleSiInterface(track, step, preVolName)) {
            return;  // 已处理
        }
    }
    
    // ====================================================================
    // 5. wallModel 调试拦截（仅验证实验）
    // ====================================================================
    if (g_sanity_wall_model != SANITY_WALL_OFF) {
        // 5a. 晶体出射到 air_gap（主要拦截点）
        if (isBoundary && preVolName == gN_sc_crystal && postVolName == gN_air_gap) {
            if (HandleWallModel(track, step)) {
                return;
            }
        }
        // 5b. 漏过的光子到达 Scintillator 或 World（fallback）
        if (isBoundary && (postVolName == gN_scintillator || postVolName == "World" || postVolName == "OutOfWorld")) {
            if (HandleWallModelFallback(track, step)) {
                return;
            }
        }
    }
    
    // ====================================================================
    // 6. 侧面贴合处理：crystal → air_gap（概率 p）
    // ====================================================================
    if (g_side_contact_ratio > 0.0) {
        if (isBoundary && preVolName == gN_sc_crystal && postVolName == gN_air_gap) {
            if (HandleSideContact(track, step)) {
                return;  // 已处理
            }
        }
    }
    
    // ====================================================================
    // 6b. 顶面贴合处理：crystal → air_gap 顶面（概率 t）
    // ====================================================================
    if (g_top_contact_ratio > 0.0) {
        if (isBoundary && preVolName == gN_sc_crystal && postVolName == gN_air_gap) {
            if (HandleTopContact(track, step)) {
                return;  // 已处理
            }
        }
    }
    
    // ====================================================================
    // 7. 光子终止归类
    // ====================================================================
    if (track->GetTrackStatus() == fStopAndKill || 
        track->GetTrackStatus() == fKillTrackAndSecondaries) {
        
        ClassifyPhotonFate(track, preVolName, postVolName);
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
// 辅助方法实现
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCSteppingAction::CountPhotonGeneration(G4Track* track)
{
    const G4int trackID = track->GetTrackID();
    
    // 记录到生成列表
    fEventAction->generatedTrackIDs.insert(trackID);
    
    const G4VProcess* creator = track->GetCreatorProcess();
    if (creator) {
        const G4String& procName = creator->GetProcessName();
        if (procName == "Scintillation") {
            fEventAction->fPhotonGenerated++;
        } else if (procName == "Cerenkov") {
            fEventAction->fCherenkovGenerated++;
        }
    } else {
        // GPS/ParticleGun 发射的光子
        fEventAction->fPhotonGenerated++;
    }
    
    // 记录历史
    G4ThreeVector pos = track->GetPosition();
    fEventAction->RecordPhotonStep(trackID, 0, "GENERATED", "", false, 
                                    pos.x()/mm, pos.y()/mm, pos.z()/mm, 
                                    creator ? creator->GetProcessName() : "GPS");
}

G4bool SiPINLCSteppingAction::IsAtCrystalBottom(const G4ThreeVector& pos)
{
    static CrystalGeometry geo = CrystalGeometry::FromConfig();
    return geo.IsOnBottom(pos, 0.01*mm);
}

G4bool SiPINLCSteppingAction::HandleBottomContact(G4Track* track, const G4Step* step)
{
    // 贴合：直接 GAGG → Si TMM
    G4StepPoint* prePoint = step->GetPreStepPoint();
    const G4int trackID = track->GetTrackID();
    
    const G4double energy = track->GetTotalEnergy();
    const G4double wavelength_nm = EnergyToWavelengthNm(energy);
    const G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    const G4ThreeVector siNormal(0, 0, 1);  // Si 表面法向，+z 指向晶体
    const G4double thetaDeg = CalcIncidenceAngleDeg(incidentDir, siNormal);
    
    // 统计撞击
    fEventAction->photonHitCount[trackID]++;
    fEventAction->fThetaSumDeg += thetaDeg;
    fEventAction->fThetaCount++;
    G4AnalysisManager::Instance()->FillH1(gID_H1_sipin_theta, thetaDeg);
    
    // 获取 p_det
    G4double pdet = 0.0;
    if (g_sipin_pdet_mode == 0) {
        // 旧模式：直接探测
        RecordDetection(track, step);
        return true;
    } else if (g_sipin_pdet_mode == 1) {
        pdet = g_sipin_pdet_const;
    } else {
        SipinPDETableManager::Instance().EnsureTablesLoaded();
        pdet = SipinPDETableManager::Instance().GetPdet(SipinTableType::GAGG, wavelength_nm, thetaDeg);
    }
    pdet = std::clamp(pdet, 0.0, 1.0);
    
    // 反射目标位置：晶体内侧
    const G4ThreeVector targetPos = prePoint->GetPosition() + kPushDistance * siNormal;
    
    BoundaryResult result = HandleTMMInterface(
        track, pdet, g_sipin_iqe, g_si_specular_fraction,
        incidentDir, siNormal, targetPos);
    
    G4ThreeVector pos = prePoint->GetPosition();
    switch (result) {
        case BoundaryResult::DETECTED:
            RecordDetection(track, step);
            break;
        case BoundaryResult::ABSORBED:
            fEventAction->fLossIQE++;
            fEventAction->processedTrackIDs.insert(trackID);
            fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::LOSS_IQE);
            fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                            gN_sc_crystal, gN_bottom_gap, true,
                                            pos.x()/mm, pos.y()/mm, pos.z()/mm, "LOSS_IQE(bottom_contact)");
            break;
        case BoundaryResult::REFLECTED:
            fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                            gN_sc_crystal, gN_bottom_gap, true,
                                            pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(bottom_contact)");
            break;
        default:
            break;
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleSiInterface(G4Track* track, const G4Step* step, 
                                                  const G4String& preVolName)
{
    G4StepPoint* prePoint = step->GetPreStepPoint();
    const G4int trackID = track->GetTrackID();
    
    const G4double energy = track->GetTotalEnergy();
    const G4double wavelength_nm = EnergyToWavelengthNm(energy);
    const G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    const G4ThreeVector siNormal(0, 0, 1);
    const G4double thetaDeg = CalcIncidenceAngleDeg(incidentDir, siNormal);
    
    // 统计撞击
    fEventAction->photonHitCount[trackID]++;
    fEventAction->fThetaSumDeg += thetaDeg;
    fEventAction->fThetaCount++;
    G4AnalysisManager::Instance()->FillH1(gID_H1_sipin_theta, thetaDeg);
    
    // 旧模式
    if (g_sipin_pdet_mode == 0) {
        if (fEventAction->processedTrackIDs.find(trackID) == fEventAction->processedTrackIDs.end()) {
            RecordDetection(track, step);
        }
        return true;
    }
    
    // 检查最大撞击次数
    if (g_sipin_max_interface_hits > 0) {
        auto it = fEventAction->photonHitCount.find(trackID);
        if (it != fEventAction->photonHitCount.end() && it->second > g_sipin_max_interface_hits) {
            fEventAction->fEscapeOther++;
            fEventAction->processedTrackIDs.insert(trackID);
            fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ESCAPED_OTHER);
            G4ThreeVector pos = prePoint->GetPosition();
            fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                            preVolName, gN_sipin_si, true,
                                            pos.x()/mm, pos.y()/mm, pos.z()/mm, "ESCAPED_OTHER(MaxHits)");
            track->SetTrackStatus(fStopAndKill);
            return true;
        }
    }
    
    // 选择 TMM 表（根据 bottom_gap 材料选择）
    G4double pdet = 0.0;
    if (g_sipin_pdet_mode == 1) {
        pdet = g_sipin_pdet_const;
    } else {
        SipinPDETableManager::Instance().EnsureTablesLoaded();
        // 根据全局配置确定是 grease 还是 air
        SipinTableType tableType = (g_bottom_gap_material == BOTTOM_GAP_GREASE) 
            ? SipinTableType::GREASE 
            : SipinTableType::AIR;
        pdet = SipinPDETableManager::Instance().GetPdet(tableType, wavelength_nm, thetaDeg);
    }
    pdet = std::clamp(pdet, 0.0, 1.0);
    
    // 反射目标位置：入射介质内侧
    const G4ThreeVector targetPos = prePoint->GetPosition() + kPushDistance * siNormal;
    
    BoundaryResult result = HandleTMMInterface(
        track, pdet, g_sipin_iqe, g_si_specular_fraction,
        incidentDir, siNormal, targetPos);
    
    G4ThreeVector pos = prePoint->GetPosition();
    switch (result) {
        case BoundaryResult::DETECTED:
            RecordDetection(track, step);
            break;
        case BoundaryResult::ABSORBED:
            fEventAction->fLossIQE++;
            fEventAction->processedTrackIDs.insert(trackID);
            fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::LOSS_IQE);
            fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                            preVolName, gN_sipin_si, true,
                                            pos.x()/mm, pos.y()/mm, pos.z()/mm, "LOSS_IQE(Si_interface)");
            break;
        case BoundaryResult::REFLECTED:
            fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                            preVolName, gN_sipin_si, true,
                                            pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(Si_interface)");
            break;
        default:
            break;
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleWallModel(G4Track* track, const G4Step* step)
{
    // wallModel: 强制侧面/顶面反射（仅用于验证实验）
    G4StepPoint* prePoint = step->GetPreStepPoint();
    G4StepPoint* postPoint = step->GetPostStepPoint();
    
    static CrystalGeometry geo = CrystalGeometry::FromConfig();
    const G4ThreeVector pos = postPoint->GetPosition();
    
    CrystalFace face = IdentifyFace(pos, geo, 0.1*mm);
    
    // 确定是否应用 wallModel
    G4bool applyHere = false;
    if (IsSideFace(face) && g_sanity_wall_apply_side) applyHere = true;
    if (face == CrystalFace::TOP && g_sanity_wall_apply_top) applyHere = true;
    
    // 如果面识别失败，使用入射方向推断（fallback）
    G4ThreeVector outwardN(0, 0, 0);
    if (face != CrystalFace::NONE && face != CrystalFace::BOTTOM) {
        outwardN = GetOutwardNormal(face);
    } else {
        // Fallback：用入射方向的主分量推断法向量
        G4ThreeVector incDir = prePoint->GetMomentumDirection();
        G4double ax = std::abs(incDir.x());
        G4double ay = std::abs(incDir.y());
        G4double az = std::abs(incDir.z());
        
        if (ax >= ay && ax >= az) {
            outwardN = G4ThreeVector((incDir.x() > 0) ? 1 : -1, 0, 0);
            if (g_sanity_wall_apply_side) applyHere = true;
        } else if (ay >= az) {
            outwardN = G4ThreeVector(0, (incDir.y() > 0) ? 1 : -1, 0);
            if (g_sanity_wall_apply_side) applyHere = true;
        } else {
            // Z 方向：判断是顶面还是底面
            if (incDir.z() > 0 && g_sanity_wall_apply_top) {
                outwardN = G4ThreeVector(0, 0, 1);
                applyHere = true;
            } else {
                // 底面：不处理
                return false;
            }
        }
    }
    
    if (!applyHere) {
        return false;
    }
    
    G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    
    const G4int trackID = track->GetTrackID();
    
    if (G4UniformRand() < g_sanity_wall_reflectivity) {
        // 反射
        G4ThreeVector reflDir;
        if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
            reflDir = SpecularReflect(incidentDir, outwardN);
        } else {
            reflDir = LambertianReflect(-outwardN);
        }
        
        G4ThreeVector newPos = prePoint->GetPosition() - kPushDistance * outwardN;
        track->SetPosition(newPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(newPos);
        
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(wallModel)");
    } else {
        // 被壁面吸收
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(wallModel)");
        track->SetTrackStatus(fStopAndKill);
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleWallModelFallback(G4Track* track, const G4Step* step)
{
    // Fallback：处理漏过 crystal→air_gap 拦截的光子
    G4StepPoint* prePoint = step->GetPreStepPoint();
    G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    G4ThreeVector pos = prePoint->GetPosition();
    const G4int trackID = track->GetTrackID();
    const G4String preVolName = prePoint->GetTouchableHandle()->GetVolume()->GetName();
    const G4String postVolName = step->GetPostStepPoint()->GetTouchableHandle()->GetVolume() 
                                  ? step->GetPostStepPoint()->GetTouchableHandle()->GetVolume()->GetName() 
                                  : "OutOfWorld";
    
    // 用入射方向推断反射法向量
    G4ThreeVector outwardN(0, 0, 0);
    G4double ax = std::abs(incidentDir.x());
    G4double ay = std::abs(incidentDir.y());
    G4double az = std::abs(incidentDir.z());
    
    if (ax >= ay && ax >= az) {
        outwardN = G4ThreeVector((incidentDir.x() > 0) ? 1 : -1, 0, 0);
    } else if (ay >= az) {
        outwardN = G4ThreeVector(0, (incidentDir.y() > 0) ? 1 : -1, 0);
    } else {
        outwardN = G4ThreeVector(0, 0, (incidentDir.z() > 0) ? 1 : -1);
    }
    
    if (G4UniformRand() < g_sanity_wall_reflectivity) {
        // 反射
        G4ThreeVector reflDir;
        if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
            reflDir = SpecularReflect(incidentDir, outwardN);
        } else {
            reflDir = LambertianReflect(-outwardN);
        }
        
        G4ThreeVector newPos = pos - kPushDistance * outwardN;
        track->SetPosition(newPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(newPos);
        
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        preVolName, postVolName, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(wallModel_fallback)");
    } else {
        // 壁面吸收
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        preVolName, postVolName, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(wallModel_fallback)");
        track->SetTrackStatus(fStopAndKill);
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleSideContact(G4Track* track, const G4Step* step)
{
    // 侧面贴合：概率 p
    G4StepPoint* postPoint = step->GetPostStepPoint();
    
    static CrystalGeometry geo = CrystalGeometry::FromConfig();
    // 使用 postPoint 位置来识别边界面（光子到达的位置）
    const G4ThreeVector pos = postPoint->GetPosition();
    
    CrystalFace face = IdentifyFace(pos, geo, 0.1*mm);
    
    // 只处理侧面
    if (!IsSideFace(face)) {
        return false;
    }
    
    if (G4UniformRand() >= g_side_contact_ratio) {
        return false;  // 不贴合
    }
    
    // 贴合：PTFE 反射
    G4ThreeVector outwardN = GetOutwardNormal(face);
    G4ThreeVector inwardN = -outwardN;
    
    const G4double energy = track->GetTotalEnergy();
    G4double reflectivity = GetPTFEReflectivity(energy);
    
    // 光子保持在 air_gap 侧，方向指向晶体（下一步自然重新进入）
    G4ThreeVector targetPos = postPoint->GetPosition() + kPushDistance * outwardN;
    
    BoundaryResult result = HandlePTFEContact(track, reflectivity, inwardN, targetPos);
    const G4int trackID = track->GetTrackID();
    
    if (result == BoundaryResult::ABSORBED) {
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(side_contact)");
    } else if (result == BoundaryResult::REFLECTED) {
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(side_contact)");
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleTopContact(G4Track* track, const G4Step* step)
{
    // 顶面贴合：概率 t
    G4StepPoint* postPoint = step->GetPostStepPoint();
    
    static CrystalGeometry geo = CrystalGeometry::FromConfig();
    // 使用 postPoint 位置来识别边界面（光子到达的位置）
    const G4ThreeVector pos = postPoint->GetPosition();
    
    CrystalFace face = IdentifyFace(pos, geo, 0.1*mm);
    
    // 只处理顶面
    if (face != CrystalFace::TOP) {
        return false;
    }
    
    if (G4UniformRand() >= g_top_contact_ratio) {
        return false;  // 不贴合
    }
    
    // 贴合：PTFE 反射（与侧面相同，使用 Lambertian 漫反射）
    G4ThreeVector outwardN = GetOutwardNormal(face);  // (0, 0, +1)
    G4ThreeVector inwardN = -outwardN;                // (0, 0, -1) 指向晶体
    
    const G4double energy = track->GetTotalEnergy();
    G4double reflectivity = GetPTFEReflectivity(energy);
    
    // 光子保持在 air_gap 侧，方向指向晶体
    G4ThreeVector targetPos = postPoint->GetPosition() + kPushDistance * outwardN;
    
    BoundaryResult result = HandlePTFEContact(track, reflectivity, inwardN, targetPos);
    const G4int trackID = track->GetTrackID();
    
    if (result == BoundaryResult::ABSORBED) {
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(top_contact)");
    } else if (result == BoundaryResult::REFLECTED) {
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(top_contact)");
    }
    
    return true;
}

void SiPINLCSteppingAction::RecordDetection(G4Track* track, const G4Step* step)
{
    G4StepPoint* postPoint = step->GetPostStepPoint();
    const G4int trackID = track->GetTrackID();
    const G4double energy = track->GetTotalEnergy();
    const G4double wavelength_nm = EnergyToWavelengthNm(energy);
    const G4ThreeVector pos = postPoint->GetPosition();
    
    auto analysisManager = G4AnalysisManager::Instance();
    analysisManager->FillH1(gID_H1_sipin_wl, wavelength_nm * nm);
    analysisManager->FillH2(gID_H2_photon_pos, pos.x(), pos.y());
    
    // 特殊位置统计
    if (pos.y() >= -0.5*mm && pos.y() <= 0.5*mm) {
        analysisManager->FillH1(gID_H1_photon_posY0, pos.x());
    }
    const G4double distToDiag = std::abs(pos.x() - pos.y()) / std::sqrt(2.0);
    if (distToDiag <= 0.5*mm) {
        G4double distToOrigin = std::sqrt(pos.x()*pos.x() + pos.y()*pos.y());
        analysisManager->FillH1(gID_H1_photon_posYX, (pos.x() > 0) ? distToOrigin : -distToOrigin);
    }
    
    fEventAction->fLightCollection++;
    fEventAction->processedTrackIDs.insert(trackID);
    fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::DETECTED);
    
    // 记录历史
    fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                    step->GetPreStepPoint()->GetTouchableHandle()->GetVolume()->GetName(),
                                    gN_sipin_si, true,
                                    pos.x()/mm, pos.y()/mm, pos.z()/mm, "DETECTED");
    
    track->SetTrackStatus(fStopAndKill);
}

void SiPINLCSteppingAction::ClassifyPhotonFate(G4Track* track, 
                                                 const G4String& preVolName,
                                                 const G4String& postVolName)
{
    const G4int trackID = track->GetTrackID();
    const G4ThreeVector pos = track->GetPosition();
    
    // 已处理的光子（探测/IQE损失/PTFE吸收）跳过
    if (fEventAction->processedTrackIDs.find(trackID) != fEventAction->processedTrackIDs.end()) {
        return;
    }
    
    // 标记为已处理
    fEventAction->processedTrackIDs.insert(trackID);
    
    SiPINLCEventAction::PhotonFate fate = SiPINLCEventAction::PhotonFate::UNKNOWN;
    std::string fateStr = "UNKNOWN";
    
    // 按位置分类
    if (preVolName == gN_sc_crystal) {
        fEventAction->fEscapeAbsorbed++;
        fate = SiPINLCEventAction::PhotonFate::ABSORBED_CRYSTAL;
        fateStr = "ABSORBED_CRYSTAL";
    }
    else if (preVolName == gN_scintillator) {
        // 在 Scintillator (PTFE wrapper) 中被吸收
        fEventAction->fEscapePTFE++;
        fate = SiPINLCEventAction::PhotonFate::ABSORBED_PTFE;
        fateStr = "ABSORBED_PTFE";
    }
    else if (preVolName == gN_air_gap) {
        // 在 air_gap 中终止，判断是顶面还是侧面
        static CrystalGeometry geo = CrystalGeometry::FromConfig();
        if (pos.z() > geo.topZ + 0.01*mm) {
            fEventAction->fEscapeTopAir++;
            fate = SiPINLCEventAction::PhotonFate::ESCAPED_TOP;
            fateStr = "ESCAPED_TOP";
        } else {
            fEventAction->fEscapeSideAir++;
            fate = SiPINLCEventAction::PhotonFate::ESCAPED_SIDE;
            fateStr = "ESCAPED_SIDE";
        }
    }
    else if (preVolName == gN_bottom_gap) {
        // 在 bottom_gap 中终止
        if (g_bottom_gap_material == BOTTOM_GAP_GREASE) {
            fEventAction->fEscapeGrease++;
            fate = SiPINLCEventAction::PhotonFate::ABSORBED_GREASE;
            fateStr = "ABSORBED_GREASE";
        } else {
            fEventAction->fEscapeSideAir++;
            fate = SiPINLCEventAction::PhotonFate::ESCAPED_SIDE;
            fateStr = "ESCAPED_SIDE(bottom_air)";
        }
    }
    else if (preVolName == gN_sipin_si) {
        // 在 Si 中被吸收但未被 TMM 处理 - 也计为探测
        fEventAction->fLightCollection++;
        fate = SiPINLCEventAction::PhotonFate::DETECTED;
        fateStr = "DETECTED(Si_OpAbs)";
    }
    else if (preVolName == gN_sipin_ceramics || preVolName == "SiPIN") {
        fEventAction->fEscapeOther++;
        fate = SiPINLCEventAction::PhotonFate::ESCAPED_OTHER;
        fateStr = "ESCAPED_OTHER(ceramics)";
    }
    else if (postVolName == "OutOfWorld" || preVolName == "World") {
        fEventAction->fEscapeOther++;
        fate = SiPINLCEventAction::PhotonFate::ESCAPED_OTHER;
        fateStr = "ESCAPED_OTHER(world)";
    }
    else {
        fEventAction->fEscapeOther++;
        fate = SiPINLCEventAction::PhotonFate::ESCAPED_OTHER;
        fateStr = "ESCAPED_OTHER(" + preVolName + ")";
    }
    
    fEventAction->SetPhotonFate(trackID, fate);
    fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                    preVolName, postVolName, false,
                                    pos.x()/mm, pos.y()/mm, pos.z()/mm, fateStr);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

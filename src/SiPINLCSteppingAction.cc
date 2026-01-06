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
#include "G4SteppingManager.hh"
#include "G4DynamicParticle.hh"
#include "G4TrackVector.hh"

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
    // 4. Si 界面处理：任何介质 → sipin_si
    // ====================================================================
    // 光子可能从多种途径到达 Si 表面：
    // - bottom_gap → sipin_si（正常路径）
    // - air_gap → sipin_si（侧面绕过 bottom_gap）
    // - World → sipin_si（从 wrapper 外绕入）
    // - crystal → sipin_si（GAGG 直接接触，q=1 场景）
    // 根据来源介质选择正确的 RTA 表
    if (isBoundary && postVolName == gN_sipin_si) {
        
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
    // 7. air_gap → Scintillator/World (PTFE) 边界处理
    // ====================================================================
    // 当 p/t < 1 时，进入 air_gap 的光子到达 PTFE 边界
    // 进行 PTFE 反射（g_ptfe_reflectivity）或吸收
    // 注意：由于数值精度，光子可能从 air_gap 直接进入 World（绕过 wrapper）
    if (isBoundary && preVolName == gN_air_gap && 
        (postVolName == gN_scintillator || postVolName == "World")) {
        if (HandleAirGapToPTFE(track, step)) {
            return;  // 已处理
        }
    }
    
    // ====================================================================
    // 7b. [已知问题] Scintillator → World 角落导航问题
    // ====================================================================
    // 由于 G4SubtractionSolid 在角落区域的导航精度问题，
    // 少量光子（约 0.3%）可能从 Scintillator 内部"跳"到 World。
    // 这是 Geant4 的已知问题，暂不处理，记录为 EscapedWorld 用于调试。
    // 如果需要修复，可以考虑：
    // 1. 使用更简单的几何结构（避免 SubtractionSolid）
    // 2. 减小 air_gap 尺寸以避免角落重合
    // 3. 在此处添加反射/吸收处理（但可能导致光子循环）
    
    // ====================================================================
    // 8. 光子终止归类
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
    const G4int parentID = track->GetParentID();
    const G4VProcess* creator = track->GetCreatorProcess();
    
    // 跳过反射产生的继续传播光子（parentID > 0 但没有 creatorProcess）
    // 这些是我们通过 SpawnReflectedPhoton 创建的
    if (parentID > 0 && !creator) {
        // 这是反射产生的继续光子，不计入 generated
        return;
    }
    
    // 记录到生成列表
    fEventAction->generatedTrackIDs.insert(trackID);
    
    if (creator) {
        const G4String& procName = creator->GetProcessName();
        if (procName == "Scintillation") {
            fEventAction->fPhotonGenerated++;
        } else if (procName == "Cerenkov") {
            fEventAction->fCherenkovGenerated++;
        }
    } else {
        // GPS/ParticleGun 发射的光子（parentID == 0）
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
    // 贴合：直接 GAGG → Si TMM (使用 RTA 三路判决)
    // 注意：只有 S3590-09 有 GAGG 表，S3590-08 不支持 q > 0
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
    
    BoundaryResult result;
    if (g_sipin_pdet_mode == 0) {
        // 旧模式：直接探测
        RecordDetection(track, step);
        return true;
    } else if (g_sipin_pdet_mode == 1) {
        // 常数模式：使用旧的 TMM 接口
        const G4double pdet = g_sipin_pdet_const;
        const G4ThreeVector targetPos = prePoint->GetPosition() + kPushDistance * siNormal;
        result = HandleTMMInterface(track, pdet, g_sipin_iqe, g_si_specular_fraction,
                                    incidentDir, siNormal, targetPos);
    } else {
        // RTA 表模式：使用新的三路判决
        SipinRTATableManager::Instance().EnsureTablesLoaded();
        RTAResult rta = SipinRTATableManager::Instance().GetRTA(SipinTableType::GAGG, wavelength_nm, thetaDeg);
        const G4ThreeVector targetPos = prePoint->GetPosition() + kPushDistance * siNormal;
        result = HandleRTAInterface(track, rta.R, rta.T, rta.A, g_sipin_iqe, 
                                    g_si_specular_fraction, incidentDir, siNormal, targetPos);
    }
    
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
    
    // 选择 RTA 表（根据光子来源介质选择）
    // - bottom_gap：根据 bottom_gap_material 选择 AIR 或 GREASE 表
    // - air_gap / World：使用 AIR 表（空气界面）
    // - crystal (GAGG)：使用 GAGG 表（直接耦合）
    BoundaryResult result;
    const G4ThreeVector targetPos = prePoint->GetPosition() + kPushDistance * siNormal;
    
    if (g_sipin_pdet_mode == 1) {
        // 常数模式：使用旧的 TMM 接口
        const G4double pdet = std::clamp(g_sipin_pdet_const, 0.0, 1.0);
        result = HandleTMMInterface(track, pdet, g_sipin_iqe, g_si_specular_fraction,
                                    incidentDir, siNormal, targetPos);
    } else {
        // RTA 表模式：使用新的三路判决
        SipinRTATableManager::Instance().EnsureTablesLoaded();
        
        // 根据来源介质确定 RTA 表类型
        SipinTableType tableType;
        if (preVolName == gN_sc_crystal) {
            // GAGG 直接耦合 Si（q=1 或晶体直接接触）
            tableType = SipinTableType::GAGG;
        } else if (preVolName == gN_bottom_gap) {
            // 从 bottom_gap 进入：根据配置选择 air 或 grease
            tableType = (g_bottom_gap_material == BOTTOM_GAP_GREASE) 
                ? SipinTableType::GREASE 
                : SipinTableType::AIR;
        } else {
            // air_gap, World 或其他：使用 AIR 表
            tableType = SipinTableType::AIR;
        }
        
        RTAResult rta = SipinRTATableManager::Instance().GetRTA(tableType, wavelength_nm, thetaDeg);
        result = HandleRTAInterface(track, rta.R, rta.T, rta.A, g_sipin_iqe,
                                    g_si_specular_fraction, incidentDir, siNormal, targetPos);
    }
    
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
        
        // 使用更大的 margin 确保光子在晶体内部
        const G4double margin = 0.01 * mm;  // 10um margin
        G4ThreeVector newPos = prePoint->GetPosition();
        
        // 将位置限制在晶体边界内
        newPos.setX(std::clamp(newPos.x(), -geo.halfX + margin, geo.halfX - margin));
        newPos.setY(std::clamp(newPos.y(), -geo.halfY + margin, geo.halfY - margin));
        newPos.setZ(std::clamp(newPos.z(), geo.bottomZ + margin, geo.topZ - margin));
        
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
    // 当光子从 air_gap → Scintillator 或 World 时触发
    G4StepPoint* prePoint = step->GetPreStepPoint();
    G4StepPoint* postPoint = step->GetPostStepPoint();
    G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    G4ThreeVector pos = postPoint->GetPosition();  // 使用 postPoint 边界位置
    const G4int trackID = track->GetTrackID();
    const G4String preVolName = prePoint->GetTouchableHandle()->GetVolume()->GetName();
    const G4String postVolName = postPoint->GetTouchableHandle()->GetVolume() 
                                  ? postPoint->GetTouchableHandle()->GetVolume()->GetName() 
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
        // 反射：把光子推回到 crystal 内部
        G4ThreeVector reflDir;
        if (g_sanity_wall_model == SANITY_WALL_SPECULAR) {
            reflDir = SpecularReflect(incidentDir, outwardN);
        } else {
            reflDir = LambertianReflect(-outwardN);
        }
        
        // 计算晶体内部位置：使用更大的 margin 确保在晶体内部
        static CrystalGeometry geo = CrystalGeometry::FromConfig();
        const G4double margin = 0.01 * mm;  // 10um margin，足够避免边界问题
        G4ThreeVector crystalPos = pos;
        
        // 将位置限制在晶体边界内（使用更大的 margin）
        crystalPos.setX(std::clamp(crystalPos.x(), -geo.halfX + margin, geo.halfX - margin));
        crystalPos.setY(std::clamp(crystalPos.y(), -geo.halfY + margin, geo.halfY - margin));
        crystalPos.setZ(std::clamp(crystalPos.z(), geo.bottomZ + margin, geo.topZ - margin));
        
        track->SetPosition(crystalPos);
        track->SetMomentumDirection(reflDir);
        track->SetTrackStatus(fAlive);
        NotifyNavigatorOfManualMove(crystalPos);
        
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
    
    // 贴合：PTFE 反射，使用 Kill + Spawn 策略
    G4ThreeVector outwardN = GetOutwardNormal(face);
    G4ThreeVector inwardN = -outwardN;
    
    const G4double energy = track->GetKineticEnergy();
    G4double reflectivity = GetPTFEReflectivity(energy);
    const G4int trackID = track->GetTrackID();
    
    // 反射后光子推回晶体内部（inwardN 指向晶体中心）
    G4ThreeVector targetPos = pos + kPushDistance * inwardN;
    
    if (G4UniformRand() < reflectivity) {
        // PTFE 反射（Lambertian 漫反射）
        G4ThreeVector reflDir = LambertianReflect(inwardN);
        SpawnReflectedPhoton(track, targetPos, reflDir);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(side_contact)");
    } else {
        // PTFE 吸收
        track->SetTrackStatus(fStopAndKill);
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(side_contact)");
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
    
    // 贴合：PTFE 反射，使用 Kill + Spawn 策略
    G4ThreeVector outwardN = GetOutwardNormal(face);  // (0, 0, +1)
    G4ThreeVector inwardN = -outwardN;                // (0, 0, -1) 指向晶体
    
    const G4double energy = track->GetKineticEnergy();
    G4double reflectivity = GetPTFEReflectivity(energy);
    const G4int trackID = track->GetTrackID();
    
    // 反射后光子推回晶体内部（inwardN 指向晶体中心）
    G4ThreeVector targetPos = pos + kPushDistance * inwardN;
    
    if (G4UniformRand() < reflectivity) {
        // PTFE 反射（Lambertian 漫反射）
        G4ThreeVector reflDir = LambertianReflect(inwardN);
        SpawnReflectedPhoton(track, targetPos, reflDir);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(top_contact)");
    } else {
        // PTFE 吸收
        track->SetTrackStatus(fStopAndKill);
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_sc_crystal, gN_air_gap, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(top_contact)");
    }
    
    return true;
}

G4bool SiPINLCSteppingAction::HandleAirGapToPTFE(G4Track* track, const G4Step* step)
{
    // 处理 air_gap → Scintillator/World (PTFE) 边界
    // 当 p/t < 1 时，进入 air_gap 的光子到达 PTFE 边界
    // 进行 PTFE 反射（g_ptfe_reflectivity）或吸收
    // 
    // 注意：底面方向（-z）的光子不处理，让它继续传播到 Si 表面！
    
    G4StepPoint* prePoint = step->GetPreStepPoint();
    G4StepPoint* postPoint = step->GetPostStepPoint();
    
    const G4ThreeVector pos = postPoint->GetPosition();
    const G4ThreeVector incidentDir = prePoint->GetMomentumDirection();
    const G4int trackID = track->GetTrackID();
    
    // 根据光子入射方向确定法向量
    // 使用入射方向来确定法向量（类似 wallModel fallback 的方法）
    G4ThreeVector outwardN(0, 0, 0);  // 从 air_gap 指向 PTFE（外向）
    G4double ax = std::abs(incidentDir.x());
    G4double ay = std::abs(incidentDir.y());
    G4double az = std::abs(incidentDir.z());
    
    if (ax >= ay && ax >= az) {
        outwardN = G4ThreeVector((incidentDir.x() > 0) ? 1 : -1, 0, 0);
    } else if (ay >= az) {
        outwardN = G4ThreeVector(0, (incidentDir.y() > 0) ? 1 : -1, 0);
    } else {
        // Z 方向
        if (incidentDir.z() > 0) {
            outwardN = G4ThreeVector(0, 0, 1);  // 顶面：PTFE 处理
        } else {
            // 底面：光子向 Si 表面运动，不在此处处理！
            // 让 Geant4 继续追踪，光子将到达 sipin_si 并由 Si 界面处理
            return false;
        }
    }
    
    G4ThreeVector inwardN = -outwardN;  // 指向 air_gap 内部
    
    // 使用 g_ptfe_reflectivity 进行 PTFE 反射处理
    G4double reflectivity = g_ptfe_reflectivity;
    
    // 反射位置：推回 air_gap 内部
    G4ThreeVector targetPos = pos - kPushDistance * outwardN;
    
    BoundaryResult result = HandlePTFEContact(track, reflectivity, inwardN, targetPos);
    
    if (result == BoundaryResult::ABSORBED) {
        fEventAction->fEscapePTFE++;
        fEventAction->processedTrackIDs.insert(trackID);
        fEventAction->SetPhotonFate(trackID, SiPINLCEventAction::PhotonFate::ABSORBED_PTFE);
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_air_gap, gN_scintillator, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "ABSORBED_PTFE(airgap_to_ptfe)");
    } else if (result == BoundaryResult::REFLECTED) {
        fEventAction->RecordPhotonStep(trackID, track->GetCurrentStepNumber(),
                                        gN_air_gap, gN_scintillator, true,
                                        pos.x()/mm, pos.y()/mm, pos.z()/mm, "REFLECTED(airgap_to_ptfe)");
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
        fEventAction->fEscapeWorld++;  // 单独统计逃到 World 的光子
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
// Kill + Spawn 策略实现
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCSteppingAction::SpawnReflectedPhoton(G4Track* originalTrack,
                                                  const G4ThreeVector& newPos,
                                                  const G4ThreeVector& newDir)
{
    // 获取原光子属性
    const G4double energy = originalTrack->GetKineticEnergy();
    const G4double globalTime = originalTrack->GetGlobalTime();
    const G4double localTime = originalTrack->GetLocalTime();
    const G4double properTime = originalTrack->GetProperTime();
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
    
    // 设置新 track 的属性（必须完整初始化）
    newTrack->SetParentID(originalTrack->GetTrackID());
    newTrack->SetTrackStatus(fAlive);
    newTrack->SetGoodForTrackingFlag(true);
    newTrack->SetLocalTime(localTime);
    newTrack->SetProperTime(properTime);
    newTrack->SetWeight(originalTrack->GetWeight());
    
    // 复制 creator process（防止 null pointer）
    // 注意：不能直接 SetCreatorProcess，因为这是只读的
    // 但我们需要确保 track 有一个有效的 creator process 名称
    // G4Track 的 GetCreatorProcess() 如果返回 null，后续处理可能会崩溃
    
    // 使用 fpSteppingManager 添加到 secondary 列表
    // 这样新光子会在当前 step 结束后立即被处理
    if (fpSteppingManager) {
        G4TrackVector* secondaries = fpSteppingManager->GetfSecondary();
        if (secondaries) {
            secondaries->push_back(newTrack);
        }
    }
    
    // Kill 原光子
    originalTrack->SetTrackStatus(fStopAndKill);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

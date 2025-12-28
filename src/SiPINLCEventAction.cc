// SiPINLCEventAction.cc
// 事件级统计和光子追踪

#include "SiPINLCEventAction.hh"
#include "SiPINLCRun.hh"
#include "SiPINLCRunStats.hh"
#include "SiPINLCStackingAction.hh"
#include "G4Event.hh"
#include "G4RunManager.hh"
#include "G4SDManager.hh"
#include "G4HCofThisEvent.hh"
#include "G4Threading.hh"
#include "G4AnalysisManager.hh"

#include "CustomScorer.hh"
#include "config.hh"

#include <iostream>
#include <iomanip>

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCEventAction::SiPINLCEventAction()
    : G4UserEventAction()
{
}

SiPINLCEventAction::~SiPINLCEventAction()
{
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

G4THitsMap<G4double>* SiPINLCEventAction::GetHitsCollection(G4int hcID,
                                                             const G4Event* event) const
{
    auto hitsCollection = static_cast<G4THitsMap<G4double>*>(
        event->GetHCofThisEvent()->GetHC(hcID));

    if (!hitsCollection) {
        G4ExceptionDescription msg;
        msg << "Cannot access hitsCollection ID " << hcID;
        G4Exception("EventAction::GetHitsCollection()",
                    "MyCode0003", FatalException, msg);
    }

    return hitsCollection;
}

G4double SiPINLCEventAction::GetSum(G4THitsMap<G4double>* hitsMap) const
{
    G4double sumValue = 0.;
    for (auto it : *hitsMap->GetMap()) {
        sumValue += *(it.second);
    }
    return sumValue;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCEventAction::BeginOfEventAction(const G4Event*)
{
    // 重置计数器
    fLightCollection = 0;
    fPhotonGenerated = 0;
    fCherenkovGenerated = 0;
    fEscapeAbsorbed = 0;
    fEscapeTopAir = 0;
    fEscapeSideAir = 0;
    fEscapePTFE = 0;
    fEscapeGrease = 0;
    fEscapeOther = 0;
    fEscapeWorld = 0;
    fLossIQE = 0;
    fThetaSumDeg = 0.0;
    fThetaCount = 0;
    
    // 清空追踪数据
    photonHitCount.clear();
    photonPathInCrystal.clear();
    processedTrackIDs.clear();
    
    // 清空光子追踪系统
    generatedTrackIDs.clear();
    photonFate.clear();
    photonHistory.clear();
    fTrackedPhotonCount = 0;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCEventAction::EndOfEventAction(const G4Event* event)
{
    auto analysisManager = G4AnalysisManager::Instance();

    fEdepInCrystal = G4SDManager::GetSDMpointer()->GetCollectionID(gN_sc_crystal + "/Edep");
    auto EdepInCrystal = GetSum(GetHitsCollection(fEdepInCrystal, event));
    analysisManager->FillH1(gID_H1_sc_ed, EdepInCrystal);
    analysisManager->FillH1(gID_H1_sipin_LC, fLightCollection);

    // 填充撞击次数分布直方图
    for (const auto& pair : photonHitCount) {
        analysisManager->FillH1(gID_H1_sipin_hitCount, pair.second);
    }

    // 填充光子在晶体内路程分布直方图
    for (const auto& pair : photonPathInCrystal) {
        analysisManager->FillH1(gID_H1_photon_pathlength, pair.second / mm);
    }

    // 填充逃逸通道统计直方图
    if (fEscapeAbsorbed > 0) analysisManager->FillH1(gID_H1_escape_channel, 0, fEscapeAbsorbed);
    if (fEscapeTopAir > 0) analysisManager->FillH1(gID_H1_escape_channel, 1, fEscapeTopAir);
    if (fEscapeSideAir > 0) analysisManager->FillH1(gID_H1_escape_channel, 2, fEscapeSideAir);
    if (fEscapePTFE > 0) analysisManager->FillH1(gID_H1_escape_channel, 3, fEscapePTFE);
    if (fEscapeOther > 0) analysisManager->FillH1(gID_H1_escape_channel, 4, fEscapeOther);

    analysisManager->FillH1(gID_H1_photon_generated, fPhotonGenerated);

    // 撞击次数统计
    G4double hitCountSum = 0.0;
    G4int hitCountN = 0;
    for (const auto& kv : photonHitCount) {
        hitCountSum += kv.second;
        hitCountN += 1;
    }

    // === 检查并报告未归类光子 ===
    CheckAndReportMissingPhotons();

    // 累积到 Run 统计
    SiPINLCRunStats::Instance().AccumulateEventStats(
        fLightCollection,
        fPhotonGenerated,
        fCherenkovGenerated,
        fEscapeAbsorbed,
        fEscapeTopAir,
        fEscapeSideAir,
        fEscapePTFE,
        fEscapeGrease,
        fEscapeOther,
        fEscapeWorld,
        fLossIQE,
        fThetaSumDeg,
        fThetaCount,
        hitCountSum,
        hitCountN);

    // 清空
    processedTrackIDs.clear();
    photonHitCount.clear();
    photonPathInCrystal.clear();

    // 进度输出
    if (G4Threading::IsMasterThread()) {
        auto eventID = event->GetEventID();
        auto totalEvents = G4RunManager::GetRunManager()->GetCurrentRun()->GetNumberOfEventToBeProcessed();
        auto printModulo = (totalEvents >= 1000) ? (totalEvents / 10) : 0;
        if ((printModulo > 0) && (eventID % printModulo == 0)) {
            const G4double pct = (totalEvents > 0) ? (100.0 * (G4double)eventID / (G4double)totalEvents) : 0.0;
            G4cout << "---> End of event: " << eventID << ", " << pct << "% completed" << std::endl;
        }
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
// 光子追踪方法实现
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCEventAction::RecordPhotonStep(G4int trackID, G4int stepNo,
                                           const std::string& preVol, const std::string& postVol,
                                           G4bool isBoundary, G4double x, G4double y, G4double z,
                                           const std::string& action)
{
    // 只追踪前 N 个光子
    if (photonHistory.find(trackID) == photonHistory.end()) {
        if (fTrackedPhotonCount >= kMaxTrackedPhotons) {
            return;  // 已达上限
        }
        fTrackedPhotonCount++;
    }
    
    PhotonStep step;
    step.stepNo = stepNo;
    step.preVol = preVol;
    step.postVol = postVol;
    step.isBoundary = isBoundary;
    step.x = x;
    step.y = y;
    step.z = z;
    step.action = action;
    
    photonHistory[trackID].push_back(step);
}

void SiPINLCEventAction::SetPhotonFate(G4int trackID, PhotonFate fate)
{
    photonFate[trackID] = fate;
}

void SiPINLCEventAction::CheckAndReportMissingPhotons()
{
    // 计算各分类的光子数（从 photonFate）
    G4int countDetected = 0, countLossIQE = 0, countCrystal = 0;
    G4int countPTFE = 0, countGrease = 0, countTop = 0, countSide = 0, countOther = 0;
    G4int countUnknown = 0;
    
    for (const auto& kv : photonFate) {
        switch (kv.second) {
            case PhotonFate::DETECTED:         countDetected++; break;
            case PhotonFate::LOSS_IQE:         countLossIQE++; break;
            case PhotonFate::ABSORBED_CRYSTAL: countCrystal++; break;
            case PhotonFate::ABSORBED_PTFE:    countPTFE++; break;
            case PhotonFate::ABSORBED_GREASE:  countGrease++; break;
            case PhotonFate::ESCAPED_TOP:      countTop++; break;
            case PhotonFate::ESCAPED_SIDE:     countSide++; break;
            case PhotonFate::ESCAPED_OTHER:    countOther++; break;
            case PhotonFate::UNKNOWN:          countUnknown++; break;
        }
    }
    
    G4int totalGenerated = generatedTrackIDs.size();
    G4int totalInFateMap = photonFate.size();
    G4int totalClassified = countDetected + countLossIQE + countCrystal + countPTFE 
                          + countGrease + countTop + countSide + countOther;
    G4int missing = totalGenerated - totalClassified;
    
    // 检查计数器是否一致
    G4int counterSum = fLightCollection + fLossIQE + fEscapeAbsorbed + fEscapePTFE 
                     + fEscapeGrease + fEscapeTopAir + fEscapeSideAir + fEscapeOther;
    G4int counterGenerated = fPhotonGenerated + fCherenkovGenerated;
    G4int counterDelta = counterGenerated - counterSum;
    
    // 只在有问题时打印详细信息
    if (missing > 0 || counterDelta != 0 || countUnknown > 0) {
        static G4int eventReportCount = 0;
        if (eventReportCount < 10) {
            G4cout << "\n[CONSERVATION ISSUE] Event problem detected!" << G4endl;
            G4cout << "  generatedTrackIDs.size() = " << totalGenerated << G4endl;
            G4cout << "  photonFate.size() = " << totalInFateMap << G4endl;
            G4cout << "  totalClassified (from fate) = " << totalClassified << G4endl;
            G4cout << "  countUnknown (UNKNOWN fate) = " << countUnknown << G4endl;
            G4cout << "  missing (gen - classified) = " << missing << G4endl;
            G4cout << "  counterGenerated - counterSum = " << counterDelta << G4endl;
            eventReportCount++;
        }
    }
    
    // 如果有丢失的光子，报告详情
    if (missing > 0) {
        // 找出未归类的光子
        std::vector<G4int> missingIDs;
        for (G4int trackID : generatedTrackIDs) {
            if (photonFate.find(trackID) == photonFate.end() || 
                photonFate[trackID] == PhotonFate::UNKNOWN) {
                missingIDs.push_back(trackID);
            }
        }
        
        // 打印丢失光子的详细信息（限制数量）
        static G4int totalReported = 0;
        const G4int maxReport = 50;  // 最多报告 50 个丢失光子
        
        for (G4int trackID : missingIDs) {
            if (totalReported >= maxReport) {
                if (totalReported == maxReport) {
                    G4cout << "[MISSING] ... (more missing photons not shown)" << G4endl;
                    totalReported++;
                }
                continue;
            }
            
            G4cout << "\n[MISSING PHOTON] trackID=" << trackID << G4endl;
            
            // 如果有历史记录，打印完整历史
            auto histIt = photonHistory.find(trackID);
            if (histIt != photonHistory.end()) {
                G4cout << "  History (" << histIt->second.size() << " steps):" << G4endl;
                for (const auto& step : histIt->second) {
                    G4cout << "    Step " << step.stepNo 
                           << (step.isBoundary ? " [B]" : "    ")
                           << " " << step.preVol << " -> " << step.postVol
                           << " (" << std::fixed << std::setprecision(3) 
                           << step.x << ", " << step.y << ", " << step.z << ") mm"
                           << " | " << step.action
                           << G4endl;
                }
            } else {
                G4cout << "  (no history recorded - not in first " << kMaxTrackedPhotons << " photons)" << G4endl;
            }
            
            // 检查是否在 processedTrackIDs 中
            if (processedTrackIDs.find(trackID) != processedTrackIDs.end()) {
                G4cout << "  WARNING: trackID is in processedTrackIDs but not in photonFate!" << G4endl;
            }
            
            totalReported++;
        }
        
        if (!missingIDs.empty()) {
            G4cout << "\n[SUMMARY] Event has " << missing << " missing photons out of " 
                   << totalGenerated << " generated" << G4endl;
        }
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

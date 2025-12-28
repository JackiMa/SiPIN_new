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
/// \file optical/SiPINLC/include/SiPINLCEventAction.hh
/// \brief Definition of the SiPINLCEventAction class
//
//
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

#ifndef SiPINLCEventAction_h
#define SiPINLCEventAction_h 1

#include "G4UserEventAction.hh"
#include "G4THitsMap.hh"
#include "globals.hh"

#include <set>
#include <map>
#include <vector>
#include <string>

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

class SiPINLCEventAction : public G4UserEventAction
{
 public:
  SiPINLCEventAction();
  ~SiPINLCEventAction();

  void BeginOfEventAction(const G4Event*) override;
  void EndOfEventAction(const G4Event*) override;
  
  // methods
  G4THitsMap<G4double>* GetHitsCollection(G4int hcID,
                                          const G4Event* event) const;
  G4double GetSum(G4THitsMap<G4double>* hitsMap) const;
  void PrintEventStatistics(G4double absoEdep) const;

  // 用于考虑光子是否穿过数值孔径，记录trackID，避免重复统计
  std::set<G4int> processedTrackIDs;
  
  // === 论文所需：追踪每个光子撞击SiPIN的次数 ===
  std::map<G4int, G4int> photonHitCount;  // trackID -> 撞击次数
  
  // === 论文所需：追踪每个光子在晶体内的路程 ===
  std::map<G4int, G4double> photonPathInCrystal;  // trackID -> 晶体内累计路程 (mm)

  // data members
  G4int fAbsoEdepHCID = -1;
  G4int fTotalEnergyHCID = -1;
  G4int fHEPhotonHCID = -1;
  G4int fNeutEdepHCID = -1;

  G4int fEdepInCrystal = -1;
  G4int fEngPassingSD1 = -1;

  G4int fLightCollection = 0;
  
  // === 论文所需的统计量 ===
  G4int fPhotonGenerated = 0;     // 本事件产生的闪烁光子数
  G4int fCherenkovGenerated = 0;  // 本事件产生的切伦科夫光子数
  G4int fEscapeAbsorbed = 0;      // 被晶体自吸收的光子数
  G4int fEscapeTopAir = 0;        // 从顶面空气层逃逸的光子数
  G4int fEscapeSideAir = 0;       // 从侧面空气层逃逸的光子数
  G4int fEscapePTFE = 0;          // 被PTFE吸收的光子数
  G4int fEscapeGrease = 0;        // 被 grease 吸收的光子数
  G4int fEscapeOther = 0;         // 其他损失通道
  G4int fEscapeWorld = 0;         // 逃到 World 的光子数（调试用）
  G4int fLossIQE = 0;             // 因 IQE 损失的光子数（吸收但未产生光电子）

  // === 论文所需：用于 run 级别均值统计（避免 MT 下读取直方图未合并）===
  G4double fThetaSumDeg = 0.0;    // 本事件所有"撞击SiPIN界面"的入射角求和（deg）
  G4int fThetaCount = 0;          // 本事件入射角样本数（=撞击次数）

  // === 光子追踪系统（用于调试守恒问题）===
  std::set<G4int> generatedTrackIDs;  // 所有产生的光子 trackID
  
  // 光子去向分类标记
  enum class PhotonFate {
      UNKNOWN = 0,
      DETECTED,           // 探测成功
      LOSS_IQE,           // IQE 损失
      ABSORBED_CRYSTAL,   // 晶体自吸收
      ABSORBED_PTFE,      // PTFE 吸收
      ABSORBED_GREASE,    // Grease 吸收
      ESCAPED_TOP,        // 顶面逃逸
      ESCAPED_SIDE,       // 侧面逃逸
      ESCAPED_OTHER       // 其他
  };
  std::map<G4int, PhotonFate> photonFate;  // trackID -> 最终去向
  
  // 光子历史追踪（仅调试前 N 个光子）
  struct PhotonStep {
      G4int stepNo;
      std::string preVol;
      std::string postVol;
      G4bool isBoundary;
      G4double x, y, z;
      std::string action;  // 描述发生了什么
  };
  std::map<G4int, std::vector<PhotonStep>> photonHistory;  // trackID -> step历史
  static const G4int kMaxTrackedPhotons = 100;  // 追踪前 N 个光子
  G4int fTrackedPhotonCount = 0;

  // 记录光子的一步
  void RecordPhotonStep(G4int trackID, G4int stepNo,
                        const std::string& preVol, const std::string& postVol,
                        G4bool isBoundary, G4double x, G4double y, G4double z,
                        const std::string& action);
  
  // 设置光子最终去向
  void SetPhotonFate(G4int trackID, PhotonFate fate);
  
  // 检查并报告未归类光子
  void CheckAndReportMissingPhotons();

};
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
#endif

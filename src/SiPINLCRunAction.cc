// SiPINLCRunAction.cc
// Run 管理：直方图定义、文件输出、统计汇总

#include "SiPINLCRunAction.hh"
#include "SiPINLCPrimaryGeneratorAction.hh"
#include "SiPINLCRun.hh"
#include "SiPINLCRunStats.hh"
#include "config.hh"

#include "G4Run.hh"
#include "G4RunManager.hh"
#include "G4AnalysisManager.hh"
#include "G4ParticleDefinition.hh"
#include "G4ParticleTable.hh"
#include "G4SystemOfUnits.hh"

#include <fstream>
#include <sstream>
#include <iomanip>
#include <mutex>

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCRunAction::SiPINLCRunAction(SiPINLCPrimaryGeneratorAction* prim)
    : G4UserRunAction(), fRun(nullptr), fPrimary(prim)
{
    // 配置 Analysis Manager
    auto analysisManager = G4AnalysisManager::Instance();
    analysisManager->SetVerboseLevel(1);
    analysisManager->SetNtupleMerging(true);
    
    // === 创建直方图 ===
    CreateHistograms();
}

SiPINLCRunAction::~SiPINLCRunAction()
{
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCRunAction::CreateHistograms()
{
    auto analysisManager = G4AnalysisManager::Instance();
    
    // H1[0]: 闪烁光谱
    gID_H1_sc_wl = 0;
    analysisManager->CreateH1("ScintillationWavelength", 
        "Scintillation Wavelength in Crystal (nm)", 600, 200.0, 800.0);
    
    // H1[1]: 切伦科夫光谱
    gID_H1_ch_wl = 1;
    analysisManager->CreateH1("CherenkovLightWavelength", 
        "Cherenkov Light Wavelength in Crystal (nm)", 600, 200.0, 800.0);
    
    // H1[2]: 探测到的光子波长
    gID_H1_sipin_wl = 2;
    analysisManager->CreateH1("DetectedPhotonWavelength", 
        "Wavelength of Detected Photons (nm)", 600, 200.0, 800.0);
    
    // H1[3]: 晶体能量沉积
    gID_H1_sc_ed = 3;
    analysisManager->CreateH1("EnergyDepositionInCrystal", 
        "Energy Deposition in Crystal (MeV)", 1000, 0.0, 1.0);
    
    // H1[4]: 每事件探测光子数
    gID_H1_sipin_LC = 4;
    analysisManager->CreateH1("DetectedPhotonsPerEvent", 
        "Detected Photons per Event", 500, 0.0, 1000.0);
    
    // H1[5]: 探测位置 Y=0 剖面
    gID_H1_photon_posY0 = 5;
    analysisManager->CreateH1("DetectedPosition_Y0", 
        "Detected Photon X Position at Y=0", 100, -0.5*g_worldX, 0.5*g_worldX);
    
    // H1[6]: 探测位置 对角线剖面
    gID_H1_photon_posYX = 6;
    analysisManager->CreateH1("DetectedPosition_Diagonal", 
        "Detected Photon Position along Y=X", 100, -std::sqrt(2.0)*0.5*g_worldX, std::sqrt(2.0)*0.5*g_worldX);
    
    // H1[7]: 入射角分布
    gID_H1_sipin_theta = 7;
    analysisManager->CreateH1("IncidenceAngle", 
        "Photon Incidence Angle at Si (deg)", 90, 0.0, 90.0);
    
    // H1[8]: 每光子撞击次数
    gID_H1_sipin_hitCount = 8;
    analysisManager->CreateH1("HitCountPerPhoton", 
        "Number of Si Interface Hits per Photon", 50, 0.5, 50.5);
    
    // H1[9]: 光子去向通道
    // 0=Detected, 1=LossIQE, 2=AbsorbedCrystal, 3=AbsorbedPTFE, 
    // 4=AbsorbedGrease, 5=EscapedTop, 6=EscapedSide, 7=EscapedOther
    gID_H1_escape_channel = 9;
    analysisManager->CreateH1("PhotonFateChannel", 
        "Photon Fate Classification", 8, -0.5, 7.5);
    
    // H1[10]: 每事件产生光子数
    gID_H1_photon_generated = 10;
    analysisManager->CreateH1("GeneratedPhotonsPerEvent", 
        "Scintillation Photons Generated per Event", 500, 0.0, 5000.0);
    
    // H1[11]: 光子在晶体内路程
    gID_H1_photon_pathlength = 11;
    analysisManager->CreateH1("PhotonPathInCrystal", 
        "Photon Path Length in Crystal (mm)", 200, 0.0, 100.0);
    
    // H2[0]: 源位置
    gID_H2_source_pos = 0;
    analysisManager->CreateH2("SourcePosition", "Source Position (mm)", 
        100, -0.5*g_worldX, 0.5*g_worldX, 
        100, -0.5*g_worldY, 0.5*g_worldY);
    
    // H2[1]: 探测位置
    gID_H2_photon_pos = 1;
    analysisManager->CreateH2("DetectedPhotonPosition", "Detected Photon Position (mm)", 
        100, -0.5*g_worldX, 0.5*g_worldX, 
        100, -0.5*g_worldY, 0.5*g_worldY);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

G4Run* SiPINLCRunAction::GenerateRun()
{
    fRun = new SiPINLCRun();
    return fRun;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCRunAction::BeginOfRunAction(const G4Run*)
{
    // 只在 Master 线程重置统计（避免工作线程清除其他线程的统计）
    if (isMaster) {
        SiPINLCRunStats::Instance().Reset();
    }
    
    // 设置粒子信息（从 config.hh 全局变量读取）
    if (fPrimary) {
        G4ParticleDefinition* particle = 
            G4ParticleTable::GetParticleTable()->FindParticle(g_source_particle);
        G4double energy = g_source_energy;
        fRun->SetPrimary(particle, energy);
    }
    
    // 打开输出文件
    auto analysisManager = G4AnalysisManager::Instance();
    G4String fileName = getNewfileName("SiPINLC_run");
    if (!analysisManager->OpenFile(fileName)) {
        G4cerr << "Error: could not open file " << fileName << G4endl;
    } else {
        G4cout << "Opened output file: " << fileName << G4endl;
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCRunAction::EndOfRunAction(const G4Run* run)
{
    G4int runID = run->GetRunID();
    auto analysisManager = G4AnalysisManager::Instance();
    
    // Master 线程输出统计
    if (isMaster) {
        WriteRunSummaryCSV(runID);
        PrintRunSummary(runID);
    }
    
    // 写入并关闭 ROOT 文件
    analysisManager->Write();
    analysisManager->CloseFile();
    
    G4cout << "Run " << runID << " completed. Output files written." << G4endl;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCRunAction::WriteRunSummaryCSV(G4int runID)
{
    static std::mutex fileMutex;
    std::lock_guard<std::mutex> lock(fileMutex);
    
    const auto& stats = SiPINLCRunStats::Instance();
    
    std::ofstream outFile("run_summary.csv", std::ios::app);
    
    // 写入表头（文件为空时）
    if (outFile.tellp() == 0) {
        outFile << "RunID,"
                << "NEvents,"
                << "ScintGenerated,"
                << "CherenkovGenerated,"
                << "TotalGenerated,"
                << "Detected,"
                << "LossIQE,"
                << "AbsorbedCrystal,"
                << "AbsorbedPTFE,"
                << "AbsorbedGrease,"
                << "EscapedTop,"
                << "EscapedSide,"
                << "EscapedOther,"
                << "TotalAccounted,"
                << "ConservationDelta,"
                << "LightCollectionEfficiency,"
                << "MeanIncidenceAngle_deg,"
                << "MeanHitCount,"
                << "pdetMode,"
                << "iqe,"
                << "sideContactRatio,"
                << "topContactRatio,"
                << "bottomContactRatio,"
                << "bottomGapThickness_um,"
                << "bottomGapMaterial,"
                << "topAirGap_um,"
                << "sideAirGap_um,"
                << "absorptionScale,"
                << "wallModel,"
                << "wallReflectivity"
                << "\n";
    }
    
    // 写入数据
    outFile << runID << ","
            << stats.NEvents() << ","
            << stats.ScintGenerated() << ","
            << stats.CherenkovGenerated() << ","
            << stats.TotalGenerated() << ","
            << stats.Detected() << ","
            << stats.LossIQE() << ","
            << stats.AbsorbedCrystal() << ","
            << stats.AbsorbedPTFE() << ","
            << stats.AbsorbedGrease() << ","
            << stats.EscapedTop() << ","
            << stats.EscapedSide() << ","
            << stats.EscapedOther() << ","
            << stats.TotalAccounted() << ","
            << stats.ConservationDelta() << ","
            << std::fixed << std::setprecision(6) << stats.LightCollectionEfficiency() << ","
            << std::fixed << std::setprecision(2) << stats.MeanThetaDeg() << ","
            << std::fixed << std::setprecision(2) << stats.MeanHitCount() << ","
            << g_sipin_pdet_mode << ","
            << g_sipin_iqe << ","
            << g_side_contact_ratio << ","
            << g_top_contact_ratio << ","
            << g_bottom_contact_ratio << ","
            << g_bottom_gap_thickness/um << ","
            << (g_bottom_gap_material == BOTTOM_GAP_GREASE ? "grease" : "air") << ","
            << g_top_airgap_thickness/um << ","
            << g_side_airgap_thickness/um << ","
            << g_absorption_scale << ","
            << g_sanity_wall_model << ","
            << g_sanity_wall_reflectivity
            << "\n";
    
    outFile.close();
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCRunAction::PrintRunSummary(G4int runID)
{
    const auto& stats = SiPINLCRunStats::Instance();
    
    G4cout << "\n"
           << "============================================================\n"
           << "                    RUN " << runID << " SUMMARY\n"
           << "============================================================\n"
           << "\n"
           << "--- Photon Generation ---\n"
           << "  Scintillation:    " << stats.ScintGenerated() << "\n"
           << "  Cherenkov:        " << stats.CherenkovGenerated() << "\n"
           << "  Total Generated:  " << stats.TotalGenerated() << "\n"
           << "\n"
           << "--- Photon Fate (must sum to TotalGenerated) ---\n"
           << "  Detected:         " << stats.Detected() << "\n"
           << "  IQE Loss:         " << stats.LossIQE() << "\n"
           << "  Crystal Absorbed: " << stats.AbsorbedCrystal() << "\n"
           << "  PTFE Absorbed:    " << stats.AbsorbedPTFE() << "\n"
           << "  Grease Absorbed:  " << stats.AbsorbedGrease() << "\n"
           << "  Escaped Top:      " << stats.EscapedTop() << "\n"
           << "  Escaped Side:     " << stats.EscapedSide() << "\n"
           << "  Escaped Other:    " << stats.EscapedOther() << "\n"
           << "    (to World:      " << stats.EscapedWorld() << ")\n"
           << "  --------------------------\n"
           << "  Total Accounted:  " << stats.TotalAccounted() << "\n"
           << "\n"
           << "--- Conservation Check ---\n";
    
    if (stats.CheckConservation()) {
        G4cout << "  Status: PASSED (Delta = 0)\n";
    } else {
        G4cout << "  Status: FAILED! Delta = " << stats.ConservationDelta() << "\n";
    }
    
    G4cout << "\n"
           << "--- Derived Quantities ---\n"
           << "  Light Collection Efficiency: " 
           << std::fixed << std::setprecision(4) << (stats.LightCollectionEfficiency() * 100.0) << " %\n"
           << "  Mean Incidence Angle: " 
           << std::fixed << std::setprecision(2) << stats.MeanThetaDeg() << " deg\n"
           << "  Mean Hit Count: " 
           << std::fixed << std::setprecision(2) << stats.MeanHitCount() << "\n"
           << "\n"
           << "============================================================\n"
           << G4endl;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

bool SiPINLCRunAction::fileExists(const G4String& fileName)
{
    std::ifstream file(fileName.c_str());
    return file.good();
}

G4String SiPINLCRunAction::getNewfileName(G4String baseFileName)
{
    G4String fileExtension = ".root";
    G4String fileName;
    int fileIndex = 0;
    
    do {
        std::stringstream ss;
        ss << baseFileName;
        if (fileIndex > 0) {
            ss << "(" << fileIndex << ")";
        }
        ss << fileExtension;
        fileName = ss.str();
        fileIndex++;
    } while (fileExists(fileName));
    
    return fileName;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

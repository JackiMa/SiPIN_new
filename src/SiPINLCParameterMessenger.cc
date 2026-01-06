//
// SiPINLCParameterMessenger.cc
// 参数控制宏命令实现
//

#include "SiPINLCParameterMessenger.hh"
#include "config.hh"

#include "G4UIdirectory.hh"
#include "G4UIcmdWithADouble.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWithABool.hh"
#include "G4UIcmdWithAnInteger.hh"
#include "G4UIcmdWithAString.hh"
#include "G4UIcmdWithoutParameter.hh"
#include "G4RunManager.hh"
#include "G4StateManager.hh"
#include "G4SystemOfUnits.hh"
#include "G4UImanager.hh"
#include <sstream>

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCParameterMessenger::SiPINLCParameterMessenger()
{
    // Main directory
    fSiPINLCDir = new G4UIdirectory("/SiPINLC/");
    fSiPINLCDir->SetGuidance("SiPINLC simulation control commands.");

    // Geometry subdirectory
    fGeometryDir = new G4UIdirectory("/SiPINLC/geometry/");
    fGeometryDir->SetGuidance("Geometry parameter control.");

    // Material subdirectory
    fMaterialDir = new G4UIdirectory("/SiPINLC/material/");
    fMaterialDir->SetGuidance("Material parameter control.");

    // SiPIN subdirectory
    fSipinDir = new G4UIdirectory("/SiPINLC/sipin/");
    fSipinDir->SetGuidance("SiPIN boundary (P_det) model control.");

    // Sanity subdirectory
    fSanityDir = new G4UIdirectory("/SiPINLC/sanity/");
    fSanityDir->SetGuidance("Sanity-check controls for analytic scenarios.");

    // === Geometry Commands ===
    
    // Crystal dimensions (one command for all three)
    fCrystalXYZCmd = new G4UIcmdWithAString("/SiPINLC/geometry/crystalXYZ", this);
    fCrystalXYZCmd->SetGuidance("Set crystal dimensions: X Y Z (in mm).");
    fCrystalXYZCmd->SetGuidance("Example: /SiPINLC/geometry/crystalXYZ 5 5 10");
    fCrystalXYZCmd->SetParameterName("XYZ", false);
    fCrystalXYZCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Air gaps
    fTopAirGapCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/geometry/topAirGap", this);
    fTopAirGapCmd->SetGuidance("Set top air gap thickness between crystal top and PTFE.");
    fTopAirGapCmd->SetParameterName("thickness", false);
    fTopAirGapCmd->SetUnitCategory("Length");
    fTopAirGapCmd->SetDefaultUnit("um");
    fTopAirGapCmd->SetRange("thickness>=0.");
    fTopAirGapCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSideAirGapCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/geometry/sideAirGap", this);
    fSideAirGapCmd->SetGuidance("Set side air gap thickness between crystal sides and PTFE.");
    fSideAirGapCmd->SetParameterName("thickness", false);
    fSideAirGapCmd->SetUnitCategory("Length");
    fSideAirGapCmd->SetDefaultUnit("um");
    fSideAirGapCmd->SetRange("thickness>=0.");
    fSideAirGapCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fBottomGapCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/geometry/bottomGap", this);
    fBottomGapCmd->SetGuidance("Set bottom gap thickness between crystal and SiPIN.");
    fBottomGapCmd->SetParameterName("thickness", false);
    fBottomGapCmd->SetUnitCategory("Length");
    fBottomGapCmd->SetDefaultUnit("um");
    fBottomGapCmd->SetRange("thickness>=0.");
    fBottomGapCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Bottom gap material
    fBottomGapMaterialCmd = new G4UIcmdWithAnInteger("/SiPINLC/geometry/bottomGapMaterial", this);
    fBottomGapMaterialCmd->SetGuidance("Set bottom gap material: 0=Air, 1=Grease.");
    fBottomGapMaterialCmd->SetParameterName("material", false);
    fBottomGapMaterialCmd->SetRange("material>=0 && material<=1");
    fBottomGapMaterialCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Crystal surface micro-roughness
    fCrystalSigmaAlphaCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/geometry/crystalSigmaAlpha", this);
    fCrystalSigmaAlphaCmd->SetGuidance("Set crystal surface micro-roughness sigma_alpha (UNIFIED model).");
    fCrystalSigmaAlphaCmd->SetParameterName("sigma", false);
    fCrystalSigmaAlphaCmd->SetUnitCategory("Angle");
    fCrystalSigmaAlphaCmd->SetDefaultUnit("rad");
    fCrystalSigmaAlphaCmd->SetRange("sigma>=0.");
    fCrystalSigmaAlphaCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Side contact ratio
    fSideContactRatioCmd = new G4UIcmdWithADouble("/SiPINLC/geometry/sideContactRatio", this);
    fSideContactRatioCmd->SetGuidance("Set side contact ratio p (0~1) for probabilistic boundary.");
    fSideContactRatioCmd->SetParameterName("p", false);
    fSideContactRatioCmd->SetRange("p>=0. && p<=1.");
    fSideContactRatioCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Top contact ratio
    fTopContactRatioCmd = new G4UIcmdWithADouble("/SiPINLC/geometry/topContactRatio", this);
    fTopContactRatioCmd->SetGuidance("Set top contact ratio t (0~1) for probabilistic boundary with PTFE.");
    fTopContactRatioCmd->SetParameterName("t", false);
    fTopContactRatioCmd->SetRange("t>=0. && t<=1.");
    fTopContactRatioCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // Geometry rebuild (one-click refresh)
    fRebuildGeometryCmd = new G4UIcmdWithoutParameter("/SiPINLC/geometry/rebuild", this);
    fRebuildGeometryCmd->SetGuidance("Rebuild geometry and refresh visualization (one-click).");
    fRebuildGeometryCmd->AvailableForStates(G4State_Idle);

    // === Material Commands ===
    fAbsorptionScaleCmd = new G4UIcmdWithADouble("/SiPINLC/material/absorptionScale", this);
    fAbsorptionScaleCmd->SetGuidance("Scale factor for crystal absorption length (1.0=normal).");
    fAbsorptionScaleCmd->SetParameterName("scale", false);
    fAbsorptionScaleCmd->SetRange("scale>0.");
    fAbsorptionScaleCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fPtfeReflectivityCmd = new G4UIcmdWithADouble("/SiPINLC/material/ptfeReflectivity", this);
    fPtfeReflectivityCmd->SetGuidance("Set PTFE reflectivity (0~1). Default 0.975 = 97.5%.");
    fPtfeReflectivityCmd->SetParameterName("reflectivity", false);
    fPtfeReflectivityCmd->SetRange("reflectivity>=0. && reflectivity<=1.");
    fPtfeReflectivityCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // === SiPIN P_det model ===
    fSipinPdetModeCmd = new G4UIcmdWithAnInteger("/SiPINLC/sipin/pdetMode", this);
    fSipinPdetModeCmd->SetGuidance("Set P_det mode: 0=off, 1=const, 2=csv-table.");
    fSipinPdetModeCmd->SetParameterName("mode", false);
    fSipinPdetModeCmd->SetRange("mode>=0 && mode<=2");
    fSipinPdetModeCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSipinModelCmd = new G4UIcmdWithAnInteger("/SiPINLC/sipin/model", this);
    fSipinModelCmd->SetGuidance("Set SiPIN model: 0=S3590-09 (no window), 1=S3590-08 (epoxy window).");
    fSipinModelCmd->SetParameterName("model", false);
    fSipinModelCmd->SetRange("model>=0 && model<=1");
    fSipinModelCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSipinPdetConstCmd = new G4UIcmdWithADouble("/SiPINLC/sipin/pdetConst", this);
    fSipinPdetConstCmd->SetGuidance("Set constant P_det (when pdetMode=1).");
    fSipinPdetConstCmd->SetParameterName("pdet", false);
    fSipinPdetConstCmd->SetRange("pdet>=0. && pdet<=1.");
    fSipinPdetConstCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSipinIqeCmd = new G4UIcmdWithADouble("/SiPINLC/sipin/iqe", this);
    fSipinIqeCmd->SetGuidance("Set Internal Quantum Efficiency (0~1).");
    fSipinIqeCmd->SetParameterName("iqe", false);
    fSipinIqeCmd->SetRange("iqe>=0. && iqe<=1.");
    fSipinIqeCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fBottomContactRatioCmd = new G4UIcmdWithADouble("/SiPINLC/sipin/bottomContactRatio", this);
    fBottomContactRatioCmd->SetGuidance("Set bottom contact probability q (0~1).");
    fBottomContactRatioCmd->SetParameterName("q", false);
    fBottomContactRatioCmd->SetRange("q>=0. && q<=1.");
    fBottomContactRatioCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSiSpecularFractionCmd = new G4UIcmdWithADouble("/SiPINLC/sipin/specularFraction", this);
    fSiSpecularFractionCmd->SetGuidance("Set Si reflection type: 1.0=specular, 0.0=diffuse.");
    fSiSpecularFractionCmd->SetParameterName("f", false);
    fSiSpecularFractionCmd->SetRange("f>=0. && f<=1.");
    fSiSpecularFractionCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSipinMaxInterfaceHitsCmd = new G4UIcmdWithAnInteger("/SiPINLC/sipin/maxInterfaceHits", this);
    fSipinMaxInterfaceHitsCmd->SetGuidance("Max Si interface hits per photon (safety cap).");
    fSipinMaxInterfaceHitsCmd->SetParameterName("n", false);
    fSipinMaxInterfaceHitsCmd->SetRange("n>=0");
    fSipinMaxInterfaceHitsCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    // === Sanity wall override ===
    fSanityWallModelCmd = new G4UIcmdWithAnInteger("/SiPINLC/sanity/wallModel", this);
    fSanityWallModelCmd->SetGuidance("Wall override: 0=OFF, 1=SPECULAR, 2=LAMBERTIAN.");
    fSanityWallModelCmd->SetParameterName("mode", false);
    fSanityWallModelCmd->SetRange("mode>=0 && mode<=2");
    fSanityWallModelCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSanityWallReflectivityCmd = new G4UIcmdWithADouble("/SiPINLC/sanity/wallReflectivity", this);
    fSanityWallReflectivityCmd->SetGuidance("Wall reflectivity R (0~1).");
    fSanityWallReflectivityCmd->SetParameterName("R", false);
    fSanityWallReflectivityCmd->SetRange("R>=0. && R<=1.");
    fSanityWallReflectivityCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSanityWallApplySideCmd = new G4UIcmdWithABool("/SiPINLC/sanity/wallApplySide", this);
    fSanityWallApplySideCmd->SetGuidance("Apply wall override to side faces.");
    fSanityWallApplySideCmd->SetParameterName("flag", false);
    fSanityWallApplySideCmd->AvailableForStates(G4State_PreInit, G4State_Idle);

    fSanityWallApplyTopCmd = new G4UIcmdWithABool("/SiPINLC/sanity/wallApplyTop", this);
    fSanityWallApplyTopCmd->SetGuidance("Apply wall override to top face.");
    fSanityWallApplyTopCmd->SetParameterName("flag", false);
    fSanityWallApplyTopCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCParameterMessenger::~SiPINLCParameterMessenger()
{
    // Geometry
    delete fCrystalXYZCmd;
    delete fTopAirGapCmd;
    delete fSideAirGapCmd;
    delete fBottomGapCmd;
    delete fBottomGapMaterialCmd;
    delete fCrystalSigmaAlphaCmd;
    delete fSideContactRatioCmd;
    delete fTopContactRatioCmd;
    delete fRebuildGeometryCmd;
    
    // Material
    delete fAbsorptionScaleCmd;
    delete fPtfeReflectivityCmd;
    
    // SiPIN
    delete fSipinPdetModeCmd;
    delete fSipinModelCmd;
    delete fSipinPdetConstCmd;
    delete fSipinIqeCmd;
    delete fBottomContactRatioCmd;
    delete fSiSpecularFractionCmd;
    delete fSipinMaxInterfaceHitsCmd;
    
    // Sanity
    delete fSanityWallModelCmd;
    delete fSanityWallReflectivityCmd;
    delete fSanityWallApplySideCmd;
    delete fSanityWallApplyTopCmd;
    
    // Directories
    delete fSanityDir;
    delete fGeometryDir;
    delete fMaterialDir;
    delete fSipinDir;
    delete fSiPINLCDir;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCParameterMessenger::SetNewValue(G4UIcommand* command, G4String newValue)
{
    // Lambda: 标记几何已修改
    const auto notifyGeometryChange = []() {
        auto* stateMgr = G4StateManager::GetStateManager();
        if (stateMgr && stateMgr->GetCurrentState() == G4State_Idle) {
            G4cout << "NOTE: Use /SiPINLC/geometry/rebuild before /run/beamOn" << G4endl;
        }
    };

    // === Geometry Commands ===
    if (command == fCrystalXYZCmd) {
        // 解析 "X Y Z" 格式的字符串（单位 mm）
        std::istringstream iss(newValue);
        G4double x, y, z;
        if (iss >> x >> y >> z) {
            g_crystalX = x * mm;
            g_crystalY = y * mm;
            g_crystalZ = z * mm;
            G4cout << "Crystal XYZ = " << x << " x " << y << " x " << z << " mm³" << G4endl;
            notifyGeometryChange();
        } else {
            G4cerr << "ERROR: Invalid format. Use: /SiPINLC/geometry/crystalXYZ X Y Z" << G4endl;
        }
    }
    else if (command == fTopAirGapCmd) {
        g_top_airgap_thickness = fTopAirGapCmd->GetNewDoubleValue(newValue);
        G4cout << "Top air gap = " << g_top_airgap_thickness/um << " um" << G4endl;
        notifyGeometryChange();
    }
    else if (command == fSideAirGapCmd) {
        g_side_airgap_thickness = fSideAirGapCmd->GetNewDoubleValue(newValue);
        G4cout << "Side air gap = " << g_side_airgap_thickness/um << " um" << G4endl;
        notifyGeometryChange();
    }
    else if (command == fBottomGapCmd) {
        g_bottom_gap_thickness = fBottomGapCmd->GetNewDoubleValue(newValue);
        G4cout << "Bottom gap = " << g_bottom_gap_thickness/um << " um" << G4endl;
        notifyGeometryChange();
    }
    else if (command == fBottomGapMaterialCmd) {
        G4int mat = fBottomGapMaterialCmd->GetNewIntValue(newValue);
        g_bottom_gap_material = (mat == 1) ? BOTTOM_GAP_GREASE : BOTTOM_GAP_AIR;
        G4cout << "Bottom gap material = " << (mat == 1 ? "Grease" : "Air") << G4endl;
        notifyGeometryChange();
    }
    else if (command == fCrystalSigmaAlphaCmd) {
        g_crystal_sigma_alpha = fCrystalSigmaAlphaCmd->GetNewDoubleValue(newValue);
        G4cout << "Crystal sigma_alpha = " << g_crystal_sigma_alpha << " rad" << G4endl;
        notifyGeometryChange();
    }
    else if (command == fSideContactRatioCmd) {
        g_side_contact_ratio = fSideContactRatioCmd->GetNewDoubleValue(newValue);
        G4cout << "Side contact ratio p = " << g_side_contact_ratio << G4endl;
    }
    else if (command == fTopContactRatioCmd) {
        g_top_contact_ratio = fTopContactRatioCmd->GetNewDoubleValue(newValue);
        G4cout << "Top contact ratio t = " << g_top_contact_ratio << G4endl;
    }
    else if (command == fRebuildGeometryCmd) {
        // 一键重建几何和刷新可视化
        G4cout << "=== Geometry Rebuild ===" << G4endl;
        auto* rm = G4RunManager::GetRunManager();
        if (!rm) {
            G4cerr << "ERROR: RunManager not available" << G4endl;
            return;
        }
        
        // 重置材料指针以强制重新创建
        g_crystal_material = nullptr;
        
        // 重建几何
        rm->ReinitializeGeometry(true);
        G4cout << "1. Geometry rebuilt" << G4endl;
        
        // 重新初始化
        rm->Initialize();
        G4cout << "2. Run manager initialized" << G4endl;
        
        // 刷新可视化（正确的命令序列）
        auto* uiManager = G4UImanager::GetUIpointer();
        if (uiManager) {
            G4cout << "3. Refreshing visualization..." << G4endl;
            // 重新绘制几何体
            uiManager->ApplyCommand("/vis/drawVolume");
            // 刷新查看器
            uiManager->ApplyCommand("/vis/viewer/flush");
            // 重新添加轨迹可视化
            uiManager->ApplyCommand("/vis/scene/add/trajectories smooth");
            uiManager->ApplyCommand("/vis/scene/endOfEventAction accumulate");
        }
        
        G4cout << "=== Done ===" << G4endl;
    }
    // === Material Commands ===
    else if (command == fAbsorptionScaleCmd) {
        g_absorption_scale = fAbsorptionScaleCmd->GetNewDoubleValue(newValue);
        g_crystal_material = nullptr;  // 强制重新创建材料
        G4cout << "Absorption scale = " << g_absorption_scale << G4endl;
        notifyGeometryChange();
    }
    else if (command == fPtfeReflectivityCmd) {
        g_ptfe_reflectivity = fPtfeReflectivityCmd->GetNewDoubleValue(newValue);
        G4cout << "PTFE reflectivity = " << g_ptfe_reflectivity << " (" 
               << g_ptfe_reflectivity * 100 << "%)" << G4endl;
    }
    // === SiPIN Commands ===
    else if (command == fSipinPdetModeCmd) {
        g_sipin_pdet_mode = fSipinPdetModeCmd->GetNewIntValue(newValue);
        G4cout << "P_det mode = " << g_sipin_pdet_mode << G4endl;
    }
    else if (command == fSipinModelCmd) {
        g_sipin_model = fSipinModelCmd->GetNewIntValue(newValue);
        G4String modelName = (g_sipin_model == 0) ? "S3590-09 (no window)" : "S3590-08 (epoxy window)";
        G4cout << "SiPIN model = " << g_sipin_model << " (" << modelName << ")" << G4endl;
    }
    else if (command == fSipinPdetConstCmd) {
        g_sipin_pdet_const = fSipinPdetConstCmd->GetNewDoubleValue(newValue);
        G4cout << "P_det const = " << g_sipin_pdet_const << G4endl;
    }
    else if (command == fSipinIqeCmd) {
        g_sipin_iqe = fSipinIqeCmd->GetNewDoubleValue(newValue);
        G4cout << "IQE = " << g_sipin_iqe << G4endl;
    }
    else if (command == fBottomContactRatioCmd) {
        g_bottom_contact_ratio = fBottomContactRatioCmd->GetNewDoubleValue(newValue);
        G4cout << "Bottom contact ratio = " << g_bottom_contact_ratio << G4endl;
    }
    else if (command == fSiSpecularFractionCmd) {
        g_si_specular_fraction = fSiSpecularFractionCmd->GetNewDoubleValue(newValue);
        G4cout << "Si specular fraction = " << g_si_specular_fraction << G4endl;
    }
    else if (command == fSipinMaxInterfaceHitsCmd) {
        g_sipin_max_interface_hits = fSipinMaxInterfaceHitsCmd->GetNewIntValue(newValue);
        G4cout << "Max interface hits = " << g_sipin_max_interface_hits << G4endl;
    }
    // === Sanity Commands ===
    else if (command == fSanityWallModelCmd) {
        g_sanity_wall_model = fSanityWallModelCmd->GetNewIntValue(newValue);
        G4cout << "Wall model = " << g_sanity_wall_model << " (0=off,1=spec,2=lamb)" << G4endl;
    }
    else if (command == fSanityWallReflectivityCmd) {
        g_sanity_wall_reflectivity = fSanityWallReflectivityCmd->GetNewDoubleValue(newValue);
        G4cout << "Wall reflectivity = " << g_sanity_wall_reflectivity << G4endl;
    }
    else if (command == fSanityWallApplySideCmd) {
        g_sanity_wall_apply_side = fSanityWallApplySideCmd->GetNewBoolValue(newValue);
        G4cout << "Wall apply side = " << g_sanity_wall_apply_side << G4endl;
    }
    else if (command == fSanityWallApplyTopCmd) {
        g_sanity_wall_apply_top = fSanityWallApplyTopCmd->GetNewBoolValue(newValue);
        G4cout << "Wall apply top = " << g_sanity_wall_apply_top << G4endl;
    }
}

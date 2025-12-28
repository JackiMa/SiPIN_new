#include <vector>
#include <iomanip>

#include "SiPINLCDetectorConstruction.hh"
#include "SiPINLCDetectorMessenger.hh"
#include "SiPINLCLayerSensitiveDetector.hh"

#include "G4Element.hh"
#include "G4GDMLParser.hh"
#include "G4Box.hh"
#include "G4LogicalBorderSurface.hh"
#include "G4LogicalSkinSurface.hh"
#include "G4LogicalVolume.hh"
#include "G4OpticalSurface.hh"
#include "G4VPhysicalVolume.hh"
#include "G4SystemOfUnits.hh"
#include "G4ThreeVector.hh"
#include "G4VisAttributes.hh"
#include "G4SubtractionSolid.hh"
#include "G4UnionSolid.hh"
#include "G4AssemblyVolume.hh"

#include "G4GlobalMagFieldMessenger.hh"
#include "G4SDManager.hh"
#include "G4SDChargedFilter.hh"
#include "G4MultiFunctionalDetector.hh"
#include "G4VPrimitiveScorer.hh"
#include "G4PSEnergyDeposit.hh"
#include "G4Exception.hh"

#include "MyMaterials.hh"
#include "MyPhysicalVolume.hh"
#include "GeometryRegistry.hh"
#include "CustomScorer.hh"
#include "utilities.hh"
#include "config.hh"
#include "SiPINLCParameterMessenger.hh"

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
SiPINLCDetectorConstruction::SiPINLCDetectorConstruction()
    : G4VUserDetectorConstruction()
{
  fDumpGdmlFileName = "LightCollecion.gdml";
  fVerbose = false;
  fDumpGdml = false;
  fDetectorMessenger = new SiPINLCDetectorMessenger(this);
  fParameterMessenger = new SiPINLCParameterMessenger();
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
SiPINLCDetectorConstruction::~SiPINLCDetectorConstruction()
{
  delete fDetectorMessenger;
  delete fParameterMessenger;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
G4VPhysicalVolume *SiPINLCDetectorConstruction::Construct()
{
  G4bool checkOverlaps = true;
  G4String name;

  // === 清除几何体注册表（重建时需要） ===
  GeometryRegistry::Clear();

  // === 动态创建晶体材料 ===
  if (g_crystal_material == nullptr) {
    g_crystal_material = MyMaterials::GAGG_Ce_Mg(20000, g_absorption_scale, -1);
    G4cout << "[Material] Crystal material created with absorption scale = " << g_absorption_scale << G4endl;
  }

  // ============================================================
  // ========== 几何位置预计算（晶体中心在世界原点）==========
  // ============================================================
  //
  // 新结构（所有体积都是 World 的直接子体积，wrapper 用减法实心挖空）：
  //
  //     ╔═════════════════════════════════════╗
  //     ║         wrapper (PTFE 壳)           ║  ← 用 SubtractionSolid 挖空
  //     ║  ┌─────────────────────────────┐    ║
  //     ║  │      air_gap (空气)         │    ║  ← World 的子体积
  //     ║  │  ┌─────────────────────┐    │    ║
  //     ║  │  │      crystal        │    │    ║  ← air_gap 的子体积
  //     ║  │  └─────────────────────┘    │    ║
  //     ║  └─────────────────────────────┘    ║
  //     ╚═════════════════════════════════════╝ ← wrapper 底部开口
  //     ┌─────────────────────────────────────┐
  //     │         bottom_gap (air/grease)     │  ← World 的子体积
  //     └─────────────────────────────────────┘
  //     ╔═════════════════════════════════════╗
  //     ║              SiPIN                  ║
  //     ╚═════════════════════════════════════╝
  //
  // 关键：air_gap 和 wrapper 都是 World 的子体积，边界明确！

  // --- 晶体中心在原点，计算各层 Z 坐标 ---
  const G4double crystal_center_z = 0.0;
  const G4double crystal_bot_z = crystal_center_z - 0.5 * g_crystalZ;
  const G4double crystal_top_z = crystal_center_z + 0.5 * g_crystalZ;

  // air_gap 内部尺寸（包含 crystal + 侧面/顶面空气层）
  const G4double airgap_innerX = g_crystalX + 2 * g_side_airgap_thickness;
  const G4double airgap_innerY = g_crystalY + 2 * g_side_airgap_thickness;
  const G4double airgap_innerZ = g_crystalZ + g_top_airgap_thickness;  // 底部与晶体齐平

  // wrapper 外部尺寸
  const G4double wrapper_outerX = airgap_innerX + 2 * g_wrapper_thickness;
  const G4double wrapper_outerY = airgap_innerY + 2 * g_wrapper_thickness;
  const G4double wrapper_outerZ = airgap_innerZ + g_wrapper_thickness;  // 只有顶盖

  // air_gap 和 wrapper 的位置（底面与晶体底面齐平）
  const G4double airgap_bot_z = crystal_bot_z;
  const G4double airgap_center_z = airgap_bot_z + 0.5 * airgap_innerZ;
  const G4ThreeVector airgap_pos(0, 0, airgap_center_z);

  const G4double wrapper_bot_z = crystal_bot_z;
  const G4double wrapper_center_z = wrapper_bot_z + 0.5 * wrapper_outerZ;
  const G4ThreeVector wrapper_pos(0, 0, wrapper_center_z);

  // bottom_gap 位置：顶面与 crystal/airgap 底面齐平
  const G4double bottom_gap_top_z = crystal_bot_z;
  const G4double bottom_gap_center_z = bottom_gap_top_z - 0.5 * g_bottom_gap_thickness;
  const G4ThreeVector bottom_gap_pos(0, 0, bottom_gap_center_z);

  // SiPIN 位置：顶面与 bottom_gap 底面齐平
  const G4double sipin_top_z = bottom_gap_top_z - g_bottom_gap_thickness;
  const G4double sipin_center_z = sipin_top_z - 0.5 * g_sipin_thickness;
  g_sipin_pos = G4ThreeVector(0, 0, sipin_center_z);

  G4cout << "\n============================================================" << G4endl;
  G4cout << "=== Geometry Pre-calculation (Crystal Centered at Origin) ===" << G4endl;
  G4cout << "============================================================" << G4endl;
  G4cout << "Crystal center: (0, 0, 0)" << G4endl;
  G4cout << "Crystal bottom z = " << crystal_bot_z/mm << " mm" << G4endl;
  G4cout << "Crystal top z = " << crystal_top_z/mm << " mm" << G4endl;
  G4cout << "air_gap center z = " << airgap_center_z/mm << " mm" << G4endl;
  G4cout << "wrapper center z = " << wrapper_center_z/mm << " mm" << G4endl;
  G4cout << "bottom_gap center z = " << bottom_gap_center_z/mm << " mm" << G4endl;
  G4cout << "SiPIN center z = " << sipin_center_z/mm << " mm" << G4endl;
  G4cout << "============================================================\n" << G4endl;

  // ============================================================
  // ========== World ==========
  // ============================================================
  G4Box *s_world = new G4Box("World", 0.5 * g_worldX, 0.5 * g_worldY, 0.5 * g_worldZ);
  G4LogicalVolume *l_world = new G4LogicalVolume(s_world, g_world_material, "World");
  MyPhysicalVolume *p_world = new MyPhysicalVolume(0, G4ThreeVector(), "World", l_world, nullptr, false, 0, checkOverlaps);

  // ============================================================
  // ========== 1. SiPIN (Si + Ceramics) ==========
  // ============================================================
  name = "SiPIN";
  G4Box *s_sipin = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_sipin_thickness);
  G4LogicalVolume *l_sipin = new G4LogicalVolume(s_sipin, g_ceramics, name);
  MyPhysicalVolume *p_sipin = new MyPhysicalVolume(0, g_sipin_pos, name, l_sipin, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_sipin;

  // Si 层（顶部）
  name = gN_sipin_si;
  G4Box *s_si = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_si_thickness);
  G4LogicalVolume *l_si = new G4LogicalVolume(s_si, g_si_material, name);
  G4ThreeVector si_pos_in_sipin(0, 0, 0.5 * g_sipin_thickness - 0.5 * g_si_thickness);
  MyPhysicalVolume *p_si = new MyPhysicalVolume(0, si_pos_in_sipin, name, l_si, p_sipin, false, 0, checkOverlaps);
  fVolumeMap[name] = p_si;

  G4VisAttributes *siVisAtt = new G4VisAttributes(G4Colour(0.0, 0.0, 0.8, 0.2));
  siVisAtt->SetForceSolid(true);
  l_si->SetVisAttributes(siVisAtt);

  // Ceramics 层（底部）
  name = gN_sipin_ceramics;
  G4Box *s_ceramics = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_ceramics_thickness);
  G4LogicalVolume *l_ceramics = new G4LogicalVolume(s_ceramics, g_ceramics, name);
  G4ThreeVector ceramics_pos_in_sipin(0, 0, -0.5 * g_sipin_thickness + 0.5 * g_ceramics_thickness);
  MyPhysicalVolume *p_ceramics = new MyPhysicalVolume(0, ceramics_pos_in_sipin, name, l_ceramics, p_sipin, false, 0, checkOverlaps);
  fVolumeMap[name] = p_ceramics;

  G4VisAttributes *ceramicsVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.5));
  ceramicsVisAtt->SetForceSolid(true);
  l_ceramics->SetVisAttributes(ceramicsVisAtt);

  // ============================================================
  // ========== 2. bottom_gap (Air 或 Grease) ==========
  // ============================================================
  name = gN_bottom_gap;
  G4Box *s_bottom_gap = new G4Box(name, 0.5 * g_crystalX, 0.5 * g_crystalY, 0.5 * g_bottom_gap_thickness);
  G4Material* bottom_gap_mat = (g_bottom_gap_material == BOTTOM_GAP_GREASE) ? g_grease_material : g_air_material;
  G4LogicalVolume *l_bottom_gap = new G4LogicalVolume(s_bottom_gap, bottom_gap_mat, name);
  MyPhysicalVolume *p_bottom_gap = new MyPhysicalVolume(0, bottom_gap_pos, name, l_bottom_gap, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_bottom_gap;

  G4VisAttributes *bottomGapVisAtt;
  if (g_bottom_gap_material == BOTTOM_GAP_GREASE) {
    bottomGapVisAtt = new G4VisAttributes(G4Colour(0.5, 0.8, 1.0, 0.5));
  } else {
    bottomGapVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.8));
  }
  bottomGapVisAtt->SetForceSolid(true);
  l_bottom_gap->SetVisAttributes(bottomGapVisAtt);

  // ============================================================
  // ========== 3. wrapper (PTFE 壳，用 SubtractionSolid) ==========
  // ============================================================
  //
  // 外框：wrapper_outerX × wrapper_outerY × wrapper_outerZ
  // 内腔：airgap_innerX × airgap_innerY × airgap_innerZ（底部开口）
  // 
  // 内腔偏置：底面与外框底面齐平

  name = gN_scintillator;  // wrapper
  
  // 外框实心盒子
  G4Box *s_wrapper_outer = new G4Box("wrapper_outer", 
      0.5 * wrapper_outerX, 0.5 * wrapper_outerY, 0.5 * wrapper_outerZ);
  
  // 内腔（用于减法）
  G4Box *s_wrapper_inner = new G4Box("wrapper_inner", 
      0.5 * airgap_innerX, 0.5 * airgap_innerY, 0.5 * airgap_innerZ);
  
  // 内腔偏置：底面与外框底面齐平
  // inner_center_z (相对于 outer 中心) = -0.5*outerZ + 0.5*innerZ
  G4ThreeVector inner_offset(0, 0, -0.5 * wrapper_outerZ + 0.5 * airgap_innerZ);
  
  // 减法得到壳
  G4SubtractionSolid *s_wrapper = new G4SubtractionSolid(name, 
      s_wrapper_outer, s_wrapper_inner, 0, inner_offset);
  
  G4LogicalVolume *l_wrapper = new G4LogicalVolume(s_wrapper, g_wrapper_material, name);
  MyPhysicalVolume *p_wrapper = new MyPhysicalVolume(0, wrapper_pos, name, l_wrapper, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_wrapper;

  // wrapper 颜色：白色 alpha=0.7
  G4VisAttributes *wrapperVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.7));
  wrapperVisAtt->SetForceSolid(true);
  l_wrapper->SetVisAttributes(wrapperVisAtt);

  // === PTFE 表面：97.5% 朗伯反射，2.5% 吸收 ===
  // 使用 SkinSurface 应用于 wrapper 的所有表面（包括内表面）
  new G4LogicalSkinSurface("WrapperSurface", l_wrapper, surf_Hreflex);

  // ============================================================
  // ========== 4. air_gap (World 的子体积，独立于 wrapper) ==========
  // ============================================================
  name = gN_air_gap;
  G4Box *s_airgap = new G4Box(name, 0.5 * airgap_innerX, 0.5 * airgap_innerY, 0.5 * airgap_innerZ);
  G4LogicalVolume *l_airgap = new G4LogicalVolume(s_airgap, g_world_material, name);
  MyPhysicalVolume *p_airgap = new MyPhysicalVolume(0, airgap_pos, name, l_airgap, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_airgap;

  // air_gap 颜色：透明淡粉色
  G4VisAttributes *airgapVisAtt = new G4VisAttributes(G4Colour(0.9, 0.7, 0.8, 0.3));
  airgapVisAtt->SetForceSolid(true);
  l_airgap->SetVisAttributes(airgapVisAtt);

  // ============================================================
  // ========== 5. crystal (air_gap 的子体积) ==========
  // ============================================================
  name = gN_sc_crystal;
  G4Box *s_crystal = new G4Box(name, 0.5 * g_crystalX, 0.5 * g_crystalY, 0.5 * g_crystalZ);
  G4LogicalVolume *l_crystal = new G4LogicalVolume(s_crystal, g_crystal_material, name);
  
  // 晶体在 air_gap 中的位置：底面与 air_gap 底面齐平
  G4ThreeVector crystal_pos_in_airgap(0, 0, -0.5 * airgap_innerZ + 0.5 * g_crystalZ);
  MyPhysicalVolume *p_crystal = new MyPhysicalVolume(0, crystal_pos_in_airgap, name, l_crystal, p_airgap, false, 0, checkOverlaps);
  fVolumeMap[name] = p_crystal;

  // Crystal 颜色：橙黄色 alpha=0.2
  G4VisAttributes *crystalVisAtt = new G4VisAttributes(G4Colour(1.0, 0.65, 0.0, 0.2));
  crystalVisAtt->SetForceSolid(true);
  l_crystal->SetVisAttributes(crystalVisAtt);

  // === Crystal 表面微粗糙（可选）===
  if (g_crystal_sigma_alpha > 0.0) {
    auto* surfCrystal = new G4OpticalSurface("CrystalAir_UNIFIED");
    surfCrystal->SetType(dielectric_dielectric);
    surfCrystal->SetModel(unified);
    surfCrystal->SetFinish(ground);
    surfCrystal->SetSigmaAlpha(g_crystal_sigma_alpha);
    new G4LogicalBorderSurface("CrystalToAirgapSurface", p_crystal, p_airgap, surfCrystal);
    new G4LogicalBorderSurface("AirgapToCrystalSurface", p_airgap, p_crystal, surfCrystal);
    G4cout << "[Surface] Crystal sigma_alpha = " << g_crystal_sigma_alpha << " rad" << G4endl;
  }

  // ============================================================
  // ========== 6. air_gap → wrapper 边界表面 ==========
  // ============================================================
  // 当光子从 air_gap 进入 wrapper 时，触发 PTFE 反射
  // 注意：由于 air_gap 和 wrapper 不是母子关系，需要 BorderSurface
  new G4LogicalBorderSurface("AirgapToWrapper", p_airgap, p_wrapper, surf_Hreflex);
  new G4LogicalBorderSurface("WrapperToAirgap", p_wrapper, p_airgap, surf_Hreflex);

  // ============================================================
  // ========== 打印几何体信息 ==========
  // ============================================================
  G4cout << "\n" << std::string(80, '=') << G4endl;
  G4cout << "                      GEOMETRY REGISTRY (fVolumeMap)" << G4endl;
  G4cout << std::string(80, '=') << G4endl;
  G4cout << std::left << std::setw(20) << "Name" 
         << std::setw(20) << "Shape" 
         << std::setw(25) << "Size (mm³ or μm)" 
         << "Absolute Position (mm)" << G4endl;
  G4cout << std::string(80, '-') << G4endl;

  for (const auto& kv : fVolumeMap) {
    const G4String& volName = kv.first;
    MyPhysicalVolume* pv = kv.second;
    G4ThreeVector absPos = pv->GetAbsolutePosition();
    
    G4VSolid* solid = pv->GetLogicalVolume()->GetSolid();
    G4String shapeType = solid->GetEntityType();
    
    G4String sizeStr = "";
    if (shapeType == "G4Box") {
      G4Box* box = dynamic_cast<G4Box*>(solid);
      if (box) {
        G4double hx = box->GetXHalfLength();
        G4double hy = box->GetYHalfLength();
        G4double hz = box->GetZHalfLength();
        if (hz * 2 < 1.0 * mm) {
          std::ostringstream oss;
          oss << std::fixed << std::setprecision(1) 
              << 2*hx/mm << "x" << 2*hy/mm << "x" << 2*hz/um << "μm";
          sizeStr = oss.str();
        } else {
          std::ostringstream oss;
          oss << std::fixed << std::setprecision(2) 
              << 2*hx/mm << "x" << 2*hy/mm << "x" << 2*hz/mm;
          sizeStr = oss.str();
        }
      }
    } else if (shapeType == "G4SubtractionSolid") {
      sizeStr = "(PTFE shell)";
    }
    
    G4cout << std::left << std::setw(20) << volName
           << std::setw(20) << shapeType
           << std::setw(25) << sizeStr
           << "(" << std::fixed << std::setprecision(3) 
           << absPos.x()/mm << ", " << absPos.y()/mm << ", " << absPos.z()/mm << ")" << G4endl;
  }
  G4cout << std::string(80, '=') << "\n" << G4endl;

  // ========== 打印层级关系树 ==========
  G4cout << std::string(60, '=') << G4endl;
  G4cout << "              GEOMETRY HIERARCHY TREE" << G4endl;
  G4cout << std::string(60, '=') << G4endl;
  G4cout << "World" << G4endl;
  G4cout << "├── SiPIN" << G4endl;
  G4cout << "│   ├── " << gN_sipin_si << G4endl;
  G4cout << "│   └── " << gN_sipin_ceramics << G4endl;
  G4cout << "├── " << gN_bottom_gap << G4endl;
  G4cout << "├── " << gN_scintillator << " (PTFE shell, SubtractionSolid)" << G4endl;
  G4cout << "└── " << gN_air_gap << " (independent of wrapper)" << G4endl;
  G4cout << "    └── " << gN_sc_crystal << G4endl;
  G4cout << std::string(60, '=') << "\n" << G4endl;

  // ========== 边界对齐检查 ==========
  G4cout << std::string(60, '-') << G4endl;
  G4cout << "              BOUNDARY ALIGNMENT CHECK" << G4endl;
  G4cout << std::string(60, '-') << G4endl;
  
  G4ThreeVector si_abs = fVolumeMap[gN_sipin_si]->GetAbsolutePosition();
  G4ThreeVector bg_abs = fVolumeMap[gN_bottom_gap]->GetAbsolutePosition();
  G4ThreeVector airgap_abs = fVolumeMap[gN_air_gap]->GetAbsolutePosition();
  G4ThreeVector crystal_abs = fVolumeMap[gN_sc_crystal]->GetAbsolutePosition();
  
  G4double si_top = si_abs.z() + 0.5 * g_si_thickness;
  G4double bg_bot = bg_abs.z() - 0.5 * g_bottom_gap_thickness;
  G4double bg_top = bg_abs.z() + 0.5 * g_bottom_gap_thickness;
  G4double airgap_bot = airgap_abs.z() - 0.5 * airgap_innerZ;
  G4double crystal_bot = crystal_abs.z() - 0.5 * g_crystalZ;
  
  auto printCheck = [](const char* desc, G4double val, G4double ref, const char* refName) {
    G4cout << std::left << std::setw(25) << desc 
           << "= " << std::right << std::setw(10) << std::fixed << std::setprecision(4) << val/mm << " mm";
    if (std::abs(val - ref) < 1e-9) {
      G4cout << "  ✓ aligned with " << refName;
    }
    G4cout << G4endl;
  };
  
  printCheck("SiPIN top (Si top)", si_top, 0, "");
  printCheck("bottom_gap bottom", bg_bot, si_top, "SiPIN top");
  printCheck("bottom_gap top", bg_top, 0, "");
  printCheck("air_gap bottom", airgap_bot, bg_top, "bottom_gap top");
  printCheck("Crystal bottom", crystal_bot, airgap_bot, "air_gap bottom");
  printCheck("Crystal center", crystal_abs.z(), 0, "world origin");

  G4cout << std::string(60, '-') << "\n" << G4endl;

  // === 注册所有几何体到全局注册表 ===
  for (const auto& kv : fVolumeMap) {
    GeometryRegistry::Register(kv.first, kv.second);
  }
  GeometryRegistry::Print();

  // 保存 GDML
  if (fDumpGdml) {
    std::ifstream ifile(fDumpGdmlFileName);
    if (ifile) {
      G4cout << fDumpGdmlFileName << " 已存在，不再写入。" << G4endl;
    } else {
      G4GDMLParser *parser = new G4GDMLParser();
      parser->Write(fDumpGdmlFileName, p_world);
    }
  }

  return p_world;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
MyPhysicalVolume *SiPINLCDetectorConstruction::GetMyVolume(G4String volumeName) const
{
  auto it = fVolumeMap.find(volumeName);
  if (it != fVolumeMap.end()) {
    return it->second;
  } else {
    G4Exception("SiPINLCDetectorConstruction::GetMyVolume",
                "VolumeNotFound", FatalException,
                ("Volume " + volumeName + " not found in the volume map.").c_str());
    return nullptr;
  }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
void SiPINLCDetectorConstruction::ConstructSDandField()
{
  G4SDManager* sdManager = G4SDManager::GetSDMpointer();
  sdManager->SetVerboseLevel(1);
  
  G4VSensitiveDetector* existingSD = sdManager->FindSensitiveDetector(gN_sc_crystal, false);
  
  if (!existingSD) {
    G4VPrimitiveScorer *primitive;
    G4int fillH1ID;

    auto crystal = new G4MultiFunctionalDetector(gN_sc_crystal);
    sdManager->AddNewDetector(crystal);
    primitive = new G4PSEnergyDeposit("Edep");
    crystal->RegisterPrimitive(primitive);

    fillH1ID = 0;
    primitive = new SCLightScorer("crystal_scintillation_H1", fillH1ID);
    crystal->RegisterPrimitive(primitive);

    fillH1ID = 1;
    primitive = new CherenkovLightScorer("crystal_cherenkovLight_H1", fillH1ID);
    crystal->RegisterPrimitive(primitive);

    SetSensitiveDetector(gN_sc_crystal, crystal);
  } else {
    SetSensitiveDetector(gN_sc_crystal, existingSD);
  }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
void SiPINLCDetectorConstruction::SetDumpGdml(G4bool val) { fDumpGdml = val; }
G4bool SiPINLCDetectorConstruction::IsDumpGdml() const { return fDumpGdml; }
void SiPINLCDetectorConstruction::SetVerbose(G4bool val) { fVerbose = val; }
G4bool SiPINLCDetectorConstruction::IsVerbose() const { return fVerbose; }
void SiPINLCDetectorConstruction::SetDumpGdmlFile(G4String filename) { fDumpGdmlFileName = filename; }
G4String SiPINLCDetectorConstruction::GetDumpGdmlFile() const { return fDumpGdmlFileName; }
void SiPINLCDetectorConstruction::PrintError(G4String ed) {
  G4Exception("SiPINLCDetectorConstruction:MaterialProperty test", "op001", FatalException, ed);
}

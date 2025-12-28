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
  // 结构示意图（从上到下 -z 方向）：
  //
  //     ┌─────────────────────────────────────┐
  //     │         Wrapper (PTFE, 底部开口)    │
  //     │  ┌─────────────────────────────┐    │
  //     │  │      top_airgap             │    │ ← Scintillator
  //     │  │  ┌─────────────────────┐    │    │
  //     │  │  │      Crystal        │    │    │
  //  ───┴──┴──┴─────────────────────┴────┴────┴─── ← crystal/scintillator 底面 (z = crystal_bot)
  //     ┌─────────────────────────────────────┐
  //     │         bottom_gap (air/grease)     │ ← bottom_gap
  //     └─────────────────────────────────────┘
  //     ╔═════════════════════════════════════╗
  //     ║              Si                     ║ ← SiPIN
  //     ╠═════════════════════════════════════╣
  //     ║           Ceramics                  ║
  //     ╚═════════════════════════════════════╝
  //
  // 对齐关系：
  //   crystal_bot = scintillator_bot = bottom_gap_top
  //   bottom_gap_bot = sipin_top

  // --- 晶体中心在原点，计算各层 Z 坐标 ---
  const G4double crystal_center_z = 0.0;
  const G4double crystal_bot_z = crystal_center_z - 0.5 * g_crystalZ;  // 晶体底面
  const G4double crystal_top_z = crystal_center_z + 0.5 * g_crystalZ;  // 晶体顶面

  // Scintillator 内部结构尺寸
  const G4double scint_innerX = g_crystalX + 2 * g_side_airgap_thickness;  // 内腔 X
  const G4double scint_innerY = g_crystalY + 2 * g_side_airgap_thickness;  // 内腔 Y
  const G4double scint_innerZ = g_crystalZ + g_top_airgap_thickness;       // 内腔 Z (无底)
  
  // Scintillator (wrapper) 外框尺寸
  const G4double scint_outerX = scint_innerX + 2 * g_wrapper_thickness;
  const G4double scint_outerY = scint_innerY + 2 * g_wrapper_thickness;
  const G4double scint_outerZ = scint_innerZ + g_wrapper_thickness;  // 只有顶盖

  // Scintillator 位置：底面与晶体底面平齐
  const G4double scint_bot_z = crystal_bot_z;
  const G4double scint_center_z = scint_bot_z + 0.5 * scint_outerZ;
  const G4ThreeVector scint_pos(0, 0, scint_center_z);

  // bottom_gap 位置：顶面与 scintillator 底面平齐
  const G4double bottom_gap_top_z = scint_bot_z;
  const G4double bottom_gap_center_z = bottom_gap_top_z - 0.5 * g_bottom_gap_thickness;
  const G4ThreeVector bottom_gap_pos(0, 0, bottom_gap_center_z);

  // SiPIN 位置：顶面与 bottom_gap 底面平齐
  const G4double sipin_top_z = bottom_gap_top_z - g_bottom_gap_thickness;
  const G4double sipin_center_z = sipin_top_z - 0.5 * g_sipin_thickness;
  g_sipin_pos = G4ThreeVector(0, 0, sipin_center_z);

  G4cout << "\n============================================================" << G4endl;
  G4cout << "=== Geometry Pre-calculation (Crystal Centered at Origin) ===" << G4endl;
  G4cout << "============================================================" << G4endl;
  G4cout << "Crystal center: (0, 0, 0)" << G4endl;
  G4cout << "Crystal bottom z = " << crystal_bot_z/mm << " mm" << G4endl;
  G4cout << "Crystal top z = " << crystal_top_z/mm << " mm" << G4endl;
  G4cout << "Scintillator center z = " << scint_center_z/mm << " mm" << G4endl;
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
  // SiPIN 容器
  name = "SiPIN";
  G4Box *s_sipin = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_sipin_thickness);
  G4LogicalVolume *l_sipin = new G4LogicalVolume(s_sipin, g_ceramics, name);
  MyPhysicalVolume *p_sipin = new MyPhysicalVolume(0, g_sipin_pos, name, l_sipin, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_sipin;

  // Si 层（顶部，上表面与 SiPIN 上表面平齐）
  name = gN_sipin_si;
  G4Box *s_si = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_si_thickness);
  G4LogicalVolume *l_si = new G4LogicalVolume(s_si, g_si_material, name);
  G4ThreeVector si_pos_in_sipin(0, 0, 0.5 * g_sipin_thickness - 0.5 * g_si_thickness);
  MyPhysicalVolume *p_si = new MyPhysicalVolume(0, si_pos_in_sipin, name, l_si, p_sipin, false, 0, checkOverlaps);
  fVolumeMap[name] = p_si;

  // Si 颜色：深蓝色 alpha=0.2
  G4VisAttributes *siVisAtt = new G4VisAttributes(G4Colour(0.0, 0.0, 0.8, 0.2));
  siVisAtt->SetForceSolid(true);
  siVisAtt->SetVisibility(true);
  l_si->SetVisAttributes(siVisAtt);

  // Ceramics 层（底部）
  name = gN_sipin_ceramics;
  G4Box *s_ceramics = new G4Box(name, 0.5 * g_sipin_X, 0.5 * g_sipin_Y, 0.5 * g_ceramics_thickness);
  G4LogicalVolume *l_ceramics = new G4LogicalVolume(s_ceramics, g_ceramics, name);
  G4ThreeVector ceramics_pos_in_sipin(0, 0, -0.5 * g_sipin_thickness + 0.5 * g_ceramics_thickness);
  MyPhysicalVolume *p_ceramics = new MyPhysicalVolume(0, ceramics_pos_in_sipin, name, l_ceramics, p_sipin, false, 0, checkOverlaps);
  fVolumeMap[name] = p_ceramics;

  // Ceramics 颜色：白色 alpha=0.5
  G4VisAttributes *ceramicsVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.5));
  ceramicsVisAtt->SetForceSolid(true);
  ceramicsVisAtt->SetVisibility(true);
  l_ceramics->SetVisAttributes(ceramicsVisAtt);

  // ============================================================
  // ========== 2. bottom_gap (Air 或 Grease) ==========
  // ============================================================
  name = gN_bottom_gap;
  G4Box *s_bottom_gap = new G4Box(name, 0.5 * g_crystalX, 0.5 * g_crystalY, 0.5 * g_bottom_gap_thickness);
  
  // 根据配置选择材料
  G4Material* bottom_gap_mat = (g_bottom_gap_material == BOTTOM_GAP_GREASE) ? g_grease_material : g_air_material;
  G4LogicalVolume *l_bottom_gap = new G4LogicalVolume(s_bottom_gap, bottom_gap_mat, name);
  MyPhysicalVolume *p_bottom_gap = new MyPhysicalVolume(0, bottom_gap_pos, name, l_bottom_gap, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_bottom_gap;

  // bottom_gap 颜色
  G4VisAttributes *bottomGapVisAtt;
  if (g_bottom_gap_material == BOTTOM_GAP_GREASE) {
    // Grease：浅蓝色 alpha=0.5
    bottomGapVisAtt = new G4VisAttributes(G4Colour(0.5, 0.8, 1.0, 0.5));
  } else {
    // Air：白色 alpha=0.8
    bottomGapVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.8));
  }
  bottomGapVisAtt->SetForceSolid(true);
  bottomGapVisAtt->SetVisibility(true);
  l_bottom_gap->SetVisAttributes(bottomGapVisAtt);

  // ============================================================
  // ========== 3. Scintillator (实心PTFE → air_gap → crystal) ==========
  // ============================================================
  //
  // 方案A：Scintillator 是实心 PTFE 盒子，包含：
  //   └── air_gap (空气, 偏置使底面与 Scintillator 底面重合)
  //       └── crystal (GAGG, 偏置使底面与 air_gap 底面重合)
  //
  // 通过偏置实现"底部开口"效果：
  //   crystal_bot = air_gap_bot = Scintillator_bot = bottom_gap_top
  //   光子从 crystal 向下 → 离开 air_gap → 离开 Scintillator → 进入 bottom_gap
  
  // --- 3.1 Scintillator (实心 PTFE 盒子) ---
  name = gN_scintillator;
  G4Box *s_scint = new G4Box(name, 0.5 * scint_outerX, 0.5 * scint_outerY, 0.5 * scint_outerZ);
  G4LogicalVolume *l_scint = new G4LogicalVolume(s_scint, g_wrapper_material, name);
  MyPhysicalVolume *p_scint = new MyPhysicalVolume(0, scint_pos, name, l_scint, p_world, false, 0, checkOverlaps);
  fVolumeMap[name] = p_scint;

  // Scintillator (wrapper) 颜色：白色 alpha=0.5
  G4VisAttributes *scintVisAtt = new G4VisAttributes(G4Colour(1.0, 1.0, 1.0, 0.7));
  scintVisAtt->SetForceSolid(true);
  scintVisAtt->SetVisibility(true);
  l_scint->SetVisAttributes(scintVisAtt);

  // PTFE 反射表面（应用于 Scintillator 外表面）
  new G4LogicalSkinSurface("ScintillatorSurface", l_scint, surf_Hreflex);

  // --- 3.2 air_gap (Scintillator 的子体积) ---
  // 偏置使 air_gap 底面与 Scintillator 底面重合
  name = gN_air_gap;
  G4Box *s_airgap = new G4Box(name, 0.5 * scint_innerX, 0.5 * scint_innerY, 0.5 * scint_innerZ);
  G4LogicalVolume *l_airgap = new G4LogicalVolume(s_airgap, g_world_material, name);
  // 偏置：air_gap 底面 = Scintillator 底面
  // air_gap_center_z (相对于 Scintillator 中心) = -0.5*outerZ + 0.5*innerZ
  G4ThreeVector airgap_pos_in_scint(0, 0, -0.5 * scint_outerZ + 0.5 * scint_innerZ);
  MyPhysicalVolume *p_airgap = new MyPhysicalVolume(0, airgap_pos_in_scint, name, l_airgap, p_scint, false, 0, checkOverlaps);
  fVolumeMap[name] = p_airgap;

  // air_gap 颜色：透明（不显示）
  G4VisAttributes *airgapVisAtt = new G4VisAttributes(G4Colour(0.9, 0.7, 0.8, 0.9));
  airgapVisAtt->SetForceSolid(true);
  airgapVisAtt->SetVisibility(true);
  l_airgap->SetVisAttributes(airgapVisAtt);

  // --- 3.3 Crystal (air_gap 的子体积) ---
  // 偏置使 crystal 底面与 air_gap 底面重合
  name = gN_sc_crystal;
  G4Box *s_crystal = new G4Box(name, 0.5 * g_crystalX, 0.5 * g_crystalY, 0.5 * g_crystalZ);
  G4LogicalVolume *l_crystal = new G4LogicalVolume(s_crystal, g_crystal_material, name);
  // 偏置：crystal 底面 = air_gap 底面
  // crystal_center_z (相对于 air_gap 中心) = -0.5*innerZ + 0.5*crystalZ
  G4ThreeVector crystal_pos_in_airgap(0, 0, -0.5 * scint_innerZ + 0.5 * g_crystalZ);
  MyPhysicalVolume *p_crystal = new MyPhysicalVolume(0, crystal_pos_in_airgap, name, l_crystal, p_airgap, false, 0, checkOverlaps);
  fVolumeMap[name] = p_crystal;

  // Crystal 颜色：橙黄色 alpha=0.3
  G4VisAttributes *crystalVisAtt = new G4VisAttributes(G4Colour(1.0, 0.65, 0.0, 0.2));
  crystalVisAtt->SetForceSolid(true);
  crystalVisAtt->SetVisibility(true);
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
  // ========== 打印几何体层级和详细信息（遍历式）==========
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
    
    // 获取几何体形状信息
    G4VSolid* solid = pv->GetLogicalVolume()->GetSolid();
    G4String shapeType = solid->GetEntityType();
    
    // 获取尺寸信息（针对 G4Box）
    G4String sizeStr = "";
    if (shapeType == "G4Box") {
      G4Box* box = dynamic_cast<G4Box*>(solid);
      if (box) {
        G4double hx = box->GetXHalfLength();
        G4double hy = box->GetYHalfLength();
        G4double hz = box->GetZHalfLength();
        // 如果 Z 尺寸很小（< 1mm），用 μm 显示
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
      sizeStr = "(shell)";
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
  G4cout << "└── " << gN_scintillator << " (PTFE wrapper)" << G4endl;
  G4cout << "    └── " << gN_air_gap << G4endl;
  G4cout << "        └── " << gN_sc_crystal << G4endl;
  G4cout << std::string(60, '=') << "\n" << G4endl;

  // ========== 边界对齐检查 ==========
  G4cout << std::string(60, '-') << G4endl;
  G4cout << "              BOUNDARY ALIGNMENT CHECK" << G4endl;
  G4cout << std::string(60, '-') << G4endl;
  
  // 使用 fVolumeMap 获取绝对位置
  G4ThreeVector si_abs = fVolumeMap[gN_sipin_si]->GetAbsolutePosition();
  G4ThreeVector bg_abs = fVolumeMap[gN_bottom_gap]->GetAbsolutePosition();
  G4ThreeVector airgap_abs = fVolumeMap[gN_air_gap]->GetAbsolutePosition();
  G4ThreeVector crystal_abs = fVolumeMap[gN_sc_crystal]->GetAbsolutePosition();
  
  G4double si_top = si_abs.z() + 0.5 * g_si_thickness;
  G4double bg_bot = bg_abs.z() - 0.5 * g_bottom_gap_thickness;
  G4double bg_top = bg_abs.z() + 0.5 * g_bottom_gap_thickness;
  G4double airgap_bot = airgap_abs.z() - 0.5 * scint_innerZ;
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

  // === 注册所有几何体到全局注册表（供 SteppingAction 使用）===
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

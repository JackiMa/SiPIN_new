// ============================================================================
// SiPINLCPrimaryGeneratorAction.cc
// 粒子源实现
// ============================================================================
//
// 两种模式：
//   0 = 调试模式 (SOURCE_DEBUG)
//       - 位置：晶体中心（默认 0,0,0）
//       - 方向：球面均匀抽样（各向同性）
//       - 粒子/能量：可通过宏命令配置
//
//   1 = 实验模式 (SOURCE_EXPERIMENT)
//       - 位置：(0, 0, g_source_height)，默认 3cm
//       - 方向：根据晶体投影抽样（朝向晶体）
//       - 粒子/能量：gamma 662keV
//
// 宏命令：
//   /SiPINLC/source/mode 0|1
//   /SiPINLC/source/particle opticalphoton|e-|gamma
//   /SiPINLC/source/energy 2.0 eV
//   /SiPINLC/source/position 0 0 0 mm
//
// ============================================================================

#include "SiPINLCPrimaryGeneratorAction.hh"
#include "SiPINLCPrimaryGeneratorMessenger.hh"

#include "G4Event.hh"
#include "G4ParticleDefinition.hh"
#include "G4ParticleGun.hh"
#include "G4ParticleTable.hh"
#include "G4SystemOfUnits.hh"
#include "G4Box.hh"
#include "G4VPhysicalVolume.hh"
#include "G4LogicalVolume.hh"
#include "G4RunManager.hh"
#include "G4AnalysisManager.hh"
#include "Randomize.hh"

#include "SiPINLCDetectorConstruction.hh"
#include "MyPhysicalVolume.hh"
#include "config.hh"

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCPrimaryGeneratorAction::SiPINLCPrimaryGeneratorAction(
    SiPINLCDetectorConstruction* detectorConstruction)
    : G4VUserPrimaryGeneratorAction()
    , fParticleGun(nullptr)
    , fDetectorConstruction(detectorConstruction)
{
    fGunMessenger = new SiPINLCPrimaryGeneratorMessenger(this);
    
    // 初始化 ParticleGun
    fParticleGun = new G4ParticleGun(1);
    
    // 默认设置（会被 GeneratePrimaries 覆盖）
    G4ParticleDefinition* particle = 
        G4ParticleTable::GetParticleTable()->FindParticle("opticalphoton");
    fParticleGun->SetParticleDefinition(particle);
    fParticleGun->SetParticleEnergy(2.0 * eV);
    fParticleGun->SetParticlePosition(G4ThreeVector(0, 0, 0));
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCPrimaryGeneratorAction::~SiPINLCPrimaryGeneratorAction()
{
    delete fParticleGun;
    delete fGunMessenger;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCPrimaryGeneratorAction::GeneratePrimaries(G4Event* anEvent)
{
    // 获取 DetectorConstruction
    G4RunManager* runManager = G4RunManager::GetRunManager();
    fDetectorConstruction = dynamic_cast<const SiPINLCDetectorConstruction*>(
        runManager->GetUserDetectorConstruction());
    
    if (!fDetectorConstruction) {
        G4ExceptionDescription msg;
        msg << "Detector construction is not found!";
        G4Exception("SiPINLCPrimaryGeneratorAction::GeneratePrimaries()",
                    "SiPINLC_001", FatalException, msg);
    }
    
    // 根据模式生成粒子
    if (g_source_mode == SOURCE_DEBUG) {
        GenerateDebugMode(anEvent);
    } else {
        GenerateExperimentMode(anEvent);
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
// 调试模式：晶体中心，球面均匀抽样
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCPrimaryGeneratorAction::GenerateDebugMode(G4Event* anEvent)
{
    // 设置粒子类型
    G4ParticleDefinition* particle = 
        G4ParticleTable::GetParticleTable()->FindParticle(g_source_particle);
    if (!particle) {
        G4cerr << "WARNING: Particle '" << g_source_particle 
               << "' not found, using opticalphoton" << G4endl;
        particle = G4ParticleTable::GetParticleTable()->FindParticle("opticalphoton");
    }
    fParticleGun->SetParticleDefinition(particle);
    
    // 设置能量
    fParticleGun->SetParticleEnergy(g_source_energy);
    
    // 设置位置
    // 如果位置是 (0,0,0)，使用晶体中心
    G4ThreeVector position = g_source_position;
    if (position.mag() < 0.001 * mm) {
        MyPhysicalVolume* physCrystal = fDetectorConstruction->GetMyVolume(gN_sc_crystal);
        if (physCrystal) {
            position = physCrystal->GetAbsolutePosition();
        }
    }
    fParticleGun->SetParticlePosition(position);
    
    // 设置方向
    G4ThreeVector direction;
    if (g_source_isotropic) {
        // 球面均匀抽样（各向同性）
        direction = SampleIsotropicDirection();
    } else {
        // 使用固定方向
        direction = g_source_direction.unit();
    }
    fParticleGun->SetParticleMomentumDirection(direction);
    
    // 如果是光子，设置随机偏振
    if (particle->GetParticleName() == "opticalphoton") {
        SetRandomPolarization(direction);
    }
    
    fParticleGun->GeneratePrimaryVertex(anEvent);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
// 实验模式：从上方照射，根据晶体投影抽样角度
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCPrimaryGeneratorAction::GenerateExperimentMode(G4Event* anEvent)
{
    // 粒子：gamma 662 keV
    G4ParticleDefinition* particle = 
        G4ParticleTable::GetParticleTable()->FindParticle("gamma");
    fParticleGun->SetParticleDefinition(particle);
    fParticleGun->SetParticleEnergy(662 * keV);
    
    // 源位置：(0, 0, g_source_height)
    G4ThreeVector sourcePos(0, 0, g_source_height);
    fParticleGun->SetParticlePosition(sourcePos);
    
    // 获取晶体几何信息
    MyPhysicalVolume* physCrystal = fDetectorConstruction->GetMyVolume(gN_sc_crystal);
    if (!physCrystal) {
        // Fallback：垂直向下
        fParticleGun->SetParticleMomentumDirection(G4ThreeVector(0, 0, -1));
        fParticleGun->GeneratePrimaryVertex(anEvent);
        return;
    }
    
    G4ThreeVector crystalPos = physCrystal->GetAbsolutePosition();
    G4Box* box = dynamic_cast<G4Box*>(physCrystal->GetLogicalVolume()->GetSolid());
    
    if (!box) {
        // Fallback：垂直向下
        fParticleGun->SetParticleMomentumDirection(G4ThreeVector(0, 0, -1));
        fParticleGun->GeneratePrimaryVertex(anEvent);
        return;
    }
    
    // 晶体尺寸
    G4double halfX = box->GetXHalfLength();
    G4double halfY = box->GetYHalfLength();
    G4double halfZ = box->GetZHalfLength();
    
    // 源到晶体顶面的距离
    G4double h = sourcePos.z() - (crystalPos.z() + halfZ);
    
    // 晶体投影半径（取对角线）
    G4double r = std::sqrt(halfX * halfX + halfY * halfY);
    
    // 最大 cosTheta（从源指向晶体边缘）
    // 注意：这里 theta=0 是 +z 方向，所以指向 -z 方向时 cosTheta < 0
    G4double cosThetaMax = -h / std::sqrt(h * h + r * r);
    
    // 在 [-1, cosThetaMax] 范围内均匀抽样 cosTheta
    // 这确保方向指向晶体及其下方区域
    G4double cosTheta = cosThetaMax - (cosThetaMax + 1.0) * G4UniformRand();
    G4double sinTheta = std::sqrt(1.0 - cosTheta * cosTheta);
    G4double phi = 2.0 * CLHEP::pi * G4UniformRand();
    
    G4ThreeVector direction(sinTheta * std::cos(phi), 
                            sinTheta * std::sin(phi), 
                            cosTheta);
    fParticleGun->SetParticleMomentumDirection(direction);
    
    // 记录源位置到直方图
    auto analysisManager = G4AnalysisManager::Instance();
    analysisManager->FillH2(gID_H2_source_pos, sourcePos.x(), sourcePos.y());
    
    fParticleGun->GeneratePrimaryVertex(anEvent);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......
// 辅助函数
//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

G4ThreeVector SiPINLCPrimaryGeneratorAction::SampleIsotropicDirection()
{
    // 球面均匀抽样（各向同性）
    // 
    // 正确方法：cosTheta 在 [-1, 1] 均匀分布
    // 
    // 物理解释：
    //   球面面积元 dΩ = sin(θ) dθ dφ = -d(cosθ) dφ
    //   要使 dΩ 均匀，需要 cosθ 均匀分布
    //
    // 常见错误：
    //   theta = pi * U（θ 均匀分布）
    //   这会导致极点附近密度过高
    
    G4double cosTheta = 2.0 * G4UniformRand() - 1.0;  // [-1, 1] 均匀分布
    G4double sinTheta = std::sqrt(1.0 - cosTheta * cosTheta);
    G4double phi = 2.0 * CLHEP::pi * G4UniformRand();  // [0, 2π) 均匀分布
    
    return G4ThreeVector(sinTheta * std::cos(phi),
                         sinTheta * std::sin(phi),
                         cosTheta);
}

void SiPINLCPrimaryGeneratorAction::SetRandomPolarization(const G4ThreeVector& direction)
{
    // 为光子设置随机偏振方向
    // 偏振方向必须垂直于传播方向
    
    G4ThreeVector e1 = direction.orthogonal().unit();
    G4ThreeVector e2 = direction.cross(e1).unit();
    
    G4double polarAngle = G4UniformRand() * 360.0 * deg;
    G4ThreeVector polarization = std::cos(polarAngle) * e1 + std::sin(polarAngle) * e2;
    
    fParticleGun->SetParticlePolarization(polarization);
}

void SiPINLCPrimaryGeneratorAction::SetOptPhotonPolar()
{
    G4double angle = G4UniformRand() * 360.0 * deg;
    SetOptPhotonPolar(angle);
}

void SiPINLCPrimaryGeneratorAction::SetOptPhotonPolar(G4double angle)
{
    if (fParticleGun->GetParticleDefinition()->GetParticleName() != "opticalphoton") {
        G4ExceptionDescription ed;
        ed << "Warning: the particleGun is not an opticalphoton";
        G4Exception("SiPINLCPrimaryGeneratorAction::SetOptPhotonPolar()",
                    "SiPINLC_010", JustWarning, ed);
        return;
    }
    
    G4ThreeVector normal(1., 0., 0.);
    G4ThreeVector kphoton = fParticleGun->GetParticleMomentumDirection();
    G4ThreeVector product = normal.cross(kphoton);
    G4double modul2 = product * product;
    
    G4ThreeVector e_perpend(0., 0., 1.);
    if (modul2 > 0.) {
        e_perpend = (1. / std::sqrt(modul2)) * product;
    }
    G4ThreeVector e_paralle = e_perpend.cross(kphoton);
    
    G4ThreeVector polar = std::cos(angle) * e_paralle + std::sin(angle) * e_perpend;
    fParticleGun->SetParticlePolarization(polar);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

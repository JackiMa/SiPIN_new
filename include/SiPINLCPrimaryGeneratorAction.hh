// ============================================================================
// SiPINLCPrimaryGeneratorAction.hh
// 粒子源定义
// ============================================================================

#ifndef SiPINLCPrimaryGeneratorAction_h
#define SiPINLCPrimaryGeneratorAction_h 1

#include "G4VUserPrimaryGeneratorAction.hh"
#include "G4ThreeVector.hh"
#include "globals.hh"

class G4ParticleGun;
class G4Event;
class SiPINLCDetectorConstruction;
class SiPINLCPrimaryGeneratorMessenger;

class SiPINLCPrimaryGeneratorAction : public G4VUserPrimaryGeneratorAction
{
public:
    SiPINLCPrimaryGeneratorAction(SiPINLCDetectorConstruction*);
    ~SiPINLCPrimaryGeneratorAction() override;
    
    void GeneratePrimaries(G4Event*) override;
    
    // 设置光子偏振
    void SetOptPhotonPolar();
    void SetOptPhotonPolar(G4double);
    
    // 获取 ParticleGun（用于 Messenger）
    G4ParticleGun* GetParticleGun() const { return fParticleGun; }

private:
    G4ParticleGun* fParticleGun;
    SiPINLCPrimaryGeneratorMessenger* fGunMessenger;
    const SiPINLCDetectorConstruction* fDetectorConstruction;
    
    // 调试模式：晶体中心，球面均匀抽样
    void GenerateDebugMode(G4Event*);
    
    // 实验模式：从上方照射，投影抽样
    void GenerateExperimentMode(G4Event*);
    
    // 辅助函数：球面均匀抽样
    G4ThreeVector SampleIsotropicDirection();
    
    // 辅助函数：设置随机偏振
    void SetRandomPolarization(const G4ThreeVector& direction);
};

#endif

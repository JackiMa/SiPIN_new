// ============================================================================
// SiPINLCPrimaryGeneratorMessenger.hh
// 粒子源宏命令定义
// ============================================================================
//
// 宏命令：
//   /SiPINLC/source/mode 0|1        - 0=调试, 1=实验
//   /SiPINLC/source/particle gamma  - 粒子类型
//   /SiPINLC/source/energy 662 keV  - 能量
//   /SiPINLC/source/position X Y Z  - 位置（调试模式）
//   /SiPINLC/source/height 3 cm     - 源高度（实验模式）
//
// ============================================================================

#ifndef SiPINLCPrimaryGeneratorMessenger_h
#define SiPINLCPrimaryGeneratorMessenger_h 1

#include "globals.hh"
#include "G4UImessenger.hh"

class SiPINLCPrimaryGeneratorAction;
class G4UIdirectory;
class G4UIcmdWithAnInteger;
class G4UIcmdWithAString;
class G4UIcmdWithADoubleAndUnit;
class G4UIcmdWith3VectorAndUnit;
class G4UIcmdWith3Vector;
class G4UIcmdWithABool;

class SiPINLCPrimaryGeneratorMessenger : public G4UImessenger
{
public:
    SiPINLCPrimaryGeneratorMessenger(SiPINLCPrimaryGeneratorAction*);
    ~SiPINLCPrimaryGeneratorMessenger() override;
    
    void SetNewValue(G4UIcommand*, G4String) override;

private:
    SiPINLCPrimaryGeneratorAction* fAction;
    
    G4UIdirectory* fSourceDir;
    
    G4UIcmdWithAnInteger*      fModeCmd;       // 模式：0=调试, 1=实验
    G4UIcmdWithAString*        fParticleCmd;   // 粒子类型
    G4UIcmdWithADoubleAndUnit* fEnergyCmd;     // 能量
    G4UIcmdWith3VectorAndUnit* fPositionCmd;   // 位置
    G4UIcmdWithADoubleAndUnit* fHeightCmd;     // 源高度（实验模式）
    G4UIcmdWithABool*          fIsotropicCmd;  // 是否球面均匀抽样
    G4UIcmdWith3Vector*        fDirectionCmd;  // 固定方向
    G4UIcmdWithADoubleAndUnit* fPolarCmd;      // 偏振角（可选）
};

#endif

// ============================================================================
// SiPINLCPrimaryGeneratorMessenger.cc
// 粒子源宏命令实现
// ============================================================================

#include "SiPINLCPrimaryGeneratorMessenger.hh"
#include "SiPINLCPrimaryGeneratorAction.hh"
#include "config.hh"

#include "G4UIdirectory.hh"
#include "G4UIcmdWithAnInteger.hh"
#include "G4UIcmdWithAString.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWith3VectorAndUnit.hh"
#include "G4UIcmdWith3Vector.hh"
#include "G4UIcmdWithABool.hh"
#include "G4SystemOfUnits.hh"

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCPrimaryGeneratorMessenger::SiPINLCPrimaryGeneratorMessenger(
    SiPINLCPrimaryGeneratorAction* action)
    : G4UImessenger()
    , fAction(action)
{
    // === 目录 ===
    fSourceDir = new G4UIdirectory("/SiPINLC/source/");
    fSourceDir->SetGuidance("Particle source control commands.");
    fSourceDir->SetGuidance("  Mode 0 (debug): Isotropic from crystal center");
    fSourceDir->SetGuidance("  Mode 1 (experiment): Gamma from above, projected sampling");
    
    // === 模式 ===
    fModeCmd = new G4UIcmdWithAnInteger("/SiPINLC/source/mode", this);
    fModeCmd->SetGuidance("Set source mode: 0=debug, 1=experiment");
    fModeCmd->SetGuidance("  Debug: Isotropic emission from crystal center");
    fModeCmd->SetGuidance("  Experiment: 662keV gamma from (0,0,height), projected sampling");
    fModeCmd->SetParameterName("mode", false);
    fModeCmd->SetRange("mode>=0 && mode<=1");
    fModeCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 粒子类型 ===
    fParticleCmd = new G4UIcmdWithAString("/SiPINLC/source/particle", this);
    fParticleCmd->SetGuidance("Set particle type (debug mode only).");
    fParticleCmd->SetGuidance("  Examples: opticalphoton, e-, gamma");
    fParticleCmd->SetParameterName("particle", false);
    fParticleCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 能量 ===
    fEnergyCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/source/energy", this);
    fEnergyCmd->SetGuidance("Set particle energy (debug mode only).");
    fEnergyCmd->SetGuidance("  For opticalphoton: use eV (e.g. 2.0 eV ~ 620 nm)");
    fEnergyCmd->SetGuidance("  For e-/gamma: use keV/MeV");
    fEnergyCmd->SetParameterName("energy", false);
    fEnergyCmd->SetUnitCategory("Energy");
    fEnergyCmd->SetDefaultUnit("keV");
    fEnergyCmd->SetRange("energy>0.");
    fEnergyCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 位置（调试模式）===
    fPositionCmd = new G4UIcmdWith3VectorAndUnit("/SiPINLC/source/position", this);
    fPositionCmd->SetGuidance("Set source position (debug mode only).");
    fPositionCmd->SetGuidance("  (0,0,0) means crystal center");
    fPositionCmd->SetParameterName("X", "Y", "Z", false);
    fPositionCmd->SetUnitCategory("Length");
    fPositionCmd->SetDefaultUnit("mm");
    fPositionCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 源高度（实验模式）===
    fHeightCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/source/height", this);
    fHeightCmd->SetGuidance("Set source height z-coordinate (experiment mode).");
    fHeightCmd->SetParameterName("height", false);
    fHeightCmd->SetUnitCategory("Length");
    fHeightCmd->SetDefaultUnit("cm");
    fHeightCmd->SetRange("height>0.");
    fHeightCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 是否球面均匀抽样 ===
    fIsotropicCmd = new G4UIcmdWithABool("/SiPINLC/source/isotropic", this);
    fIsotropicCmd->SetGuidance("Set direction sampling mode (debug mode only).");
    fIsotropicCmd->SetGuidance("  true = isotropic (uniform on sphere)");
    fIsotropicCmd->SetGuidance("  false = fixed direction (use /SiPINLC/source/direction)");
    fIsotropicCmd->SetParameterName("isotropic", false);
    fIsotropicCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 固定方向 ===
    fDirectionCmd = new G4UIcmdWith3Vector("/SiPINLC/source/direction", this);
    fDirectionCmd->SetGuidance("Set fixed emission direction (when isotropic=false).");
    fDirectionCmd->SetGuidance("  Example: /SiPINLC/source/direction 0 0 -1");
    fDirectionCmd->SetParameterName("Dx", "Dy", "Dz", false);
    fDirectionCmd->AvailableForStates(G4State_PreInit, G4State_Idle);
    
    // === 偏振角（可选）===
    fPolarCmd = new G4UIcmdWithADoubleAndUnit("/SiPINLC/source/polarization", this);
    fPolarCmd->SetGuidance("Set linear polarization angle for opticalphoton.");
    fPolarCmd->SetGuidance("  -360 deg means random polarization");
    fPolarCmd->SetParameterName("angle", true);
    fPolarCmd->SetUnitCategory("Angle");
    fPolarCmd->SetDefaultUnit("deg");
    fPolarCmd->SetDefaultValue(-360.0);
    fPolarCmd->AvailableForStates(G4State_Idle);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SiPINLCPrimaryGeneratorMessenger::~SiPINLCPrimaryGeneratorMessenger()
{
    delete fModeCmd;
    delete fParticleCmd;
    delete fEnergyCmd;
    delete fPositionCmd;
    delete fHeightCmd;
    delete fIsotropicCmd;
    delete fDirectionCmd;
    delete fPolarCmd;
    delete fSourceDir;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

void SiPINLCPrimaryGeneratorMessenger::SetNewValue(G4UIcommand* command,
                                                    G4String newValue)
{
    if (command == fModeCmd) {
        G4int mode = fModeCmd->GetNewIntValue(newValue);
        g_source_mode = (mode == 0) ? SOURCE_DEBUG : SOURCE_EXPERIMENT;
        G4cout << "Source mode = " << (mode == 0 ? "DEBUG" : "EXPERIMENT") << G4endl;
    }
    else if (command == fParticleCmd) {
        g_source_particle = newValue;
        G4cout << "Source particle = " << g_source_particle << G4endl;
    }
    else if (command == fEnergyCmd) {
        g_source_energy = fEnergyCmd->GetNewDoubleValue(newValue);
        G4cout << "Source energy = " << g_source_energy / keV << " keV" << G4endl;
    }
    else if (command == fPositionCmd) {
        g_source_position = fPositionCmd->GetNew3VectorValue(newValue);
        G4cout << "Source position = " << g_source_position / mm << " mm" << G4endl;
    }
    else if (command == fHeightCmd) {
        g_source_height = fHeightCmd->GetNewDoubleValue(newValue);
        G4cout << "Source height = " << g_source_height / cm << " cm" << G4endl;
    }
    else if (command == fIsotropicCmd) {
        g_source_isotropic = fIsotropicCmd->GetNewBoolValue(newValue);
        G4cout << "Source isotropic = " << (g_source_isotropic ? "true" : "false") << G4endl;
    }
    else if (command == fDirectionCmd) {
        g_source_direction = fDirectionCmd->GetNew3VectorValue(newValue);
        g_source_isotropic = false;  // 自动切换到固定方向模式
        G4cout << "Source direction = " << g_source_direction 
               << " (isotropic -> false)" << G4endl;
    }
    else if (command == fPolarCmd) {
        G4double angle = fPolarCmd->GetNewDoubleValue(newValue);
        if (angle == -360.0 * deg) {
            fAction->SetOptPhotonPolar();
        } else {
            fAction->SetOptPhotonPolar(angle);
        }
    }
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

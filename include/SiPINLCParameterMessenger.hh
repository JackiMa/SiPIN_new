//
// SiPINLCParameterMessenger.hh
// 参数控制宏命令
//

#ifndef SiPINLCParameterMessenger_h
#define SiPINLCParameterMessenger_h 1

#include "G4UImessenger.hh"
#include "globals.hh"

class G4UIdirectory;
class G4UIcmdWithADouble;
class G4UIcmdWithADoubleAndUnit;
class G4UIcmdWithABool;
class G4UIcmdWithAnInteger;
class G4UIcmdWithAString;
class G4UIcmdWithoutParameter;

class SiPINLCParameterMessenger : public G4UImessenger
{
public:
    SiPINLCParameterMessenger();
    ~SiPINLCParameterMessenger() override;

    void SetNewValue(G4UIcommand*, G4String) override;

private:
    // Directories
    G4UIdirectory* fSiPINLCDir;
    G4UIdirectory* fGeometryDir;
    G4UIdirectory* fMaterialDir;
    G4UIdirectory* fSipinDir;
    G4UIdirectory* fSanityDir;

    // Geometry: Crystal dimensions (single command)
    G4UIcmdWithAString* fCrystalXYZCmd;
    
    // Geometry: Air gaps
    G4UIcmdWithADoubleAndUnit* fTopAirGapCmd;
    G4UIcmdWithADoubleAndUnit* fSideAirGapCmd;
    G4UIcmdWithADoubleAndUnit* fBottomGapCmd;
    G4UIcmdWithAnInteger* fBottomGapMaterialCmd;
    
    // Geometry: Surface
    G4UIcmdWithADoubleAndUnit* fCrystalSigmaAlphaCmd;
    G4UIcmdWithADouble* fSideContactRatioCmd;
    G4UIcmdWithADouble* fTopContactRatioCmd;
    
    // Geometry: Rebuild
    G4UIcmdWithoutParameter* fRebuildGeometryCmd;
    
    // Material
    G4UIcmdWithADouble* fAbsorptionScaleCmd;
    G4UIcmdWithADouble* fPtfeReflectivityCmd;

    // SiPIN
    G4UIcmdWithAnInteger* fSipinPdetModeCmd;
    G4UIcmdWithAnInteger* fSipinModelCmd;
    G4UIcmdWithADouble* fSipinPdetConstCmd;
    G4UIcmdWithADouble* fSipinIqeCmd;
    G4UIcmdWithADouble* fBottomContactRatioCmd;
    G4UIcmdWithADouble* fSiSpecularFractionCmd;
    G4UIcmdWithAnInteger* fSipinMaxInterfaceHitsCmd;

    // Sanity wall override
    G4UIcmdWithAnInteger* fSanityWallModelCmd;
    G4UIcmdWithADouble* fSanityWallReflectivityCmd;
    G4UIcmdWithABool* fSanityWallApplySideCmd;
    G4UIcmdWithABool* fSanityWallApplyTopCmd;
};

#endif

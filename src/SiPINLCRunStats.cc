// SiPINLCRunStats.cc

#include "SiPINLCRunStats.hh"
#include "G4ios.hh"

SiPINLCRunStats& SiPINLCRunStats::Instance()
{
    static SiPINLCRunStats instance;
    return instance;
}

void SiPINLCRunStats::Reset()
{
    fAccNEvents = 0;
    
    fAccScintGenerated = 0;
    fAccCherenkovGenerated = 0;
    
    fAccDetected = 0;
    fAccLossIQE = 0;
    fAccAbsorbedCrystal = 0;
    fAccAbsorbedPTFE = 0;
    fAccAbsorbedGrease = 0;
    fAccEscapedTop = 0;
    fAccEscapedSide = 0;
    fAccEscapedOther = 0;
    fAccEscapedWorld = 0;
    
    fAccThetaSumDeg = 0.0;
    fAccThetaCount = 0;
    
    fAccHitCountSum = 0.0;
    fAccHitCountN = 0;
}

void SiPINLCRunStats::AccumulateEventStats(
    G4int detected,
    G4int scintGenerated,
    G4int cherenkovGenerated,
    G4int absorbedCrystal,
    G4int escapedTop,
    G4int escapedSide,
    G4int absorbedPTFE,
    G4int absorbedGrease,
    G4int escapedOther,
    G4int escapedWorld,
    G4int lossIQE,
    G4double thetaSumDeg,
    G4int thetaCount,
    G4double hitCountSum,
    G4int hitCountN)
{
    // 使用 fetch_add 确保原子操作
    fAccNEvents.fetch_add(1);
    
    // 光子产生
    fAccScintGenerated.fetch_add(scintGenerated);
    fAccCherenkovGenerated.fetch_add(cherenkovGenerated);
    
    // 光子去向
    fAccDetected.fetch_add(detected);
    fAccLossIQE.fetch_add(lossIQE);
    fAccAbsorbedCrystal.fetch_add(absorbedCrystal);
    fAccAbsorbedPTFE.fetch_add(absorbedPTFE);
    fAccAbsorbedGrease.fetch_add(absorbedGrease);
    fAccEscapedTop.fetch_add(escapedTop);
    fAccEscapedSide.fetch_add(escapedSide);
    fAccEscapedOther.fetch_add(escapedOther);
    fAccEscapedWorld.fetch_add(escapedWorld);
    
    // 入射角统计（对于 double，使用 compare_exchange）
    {
        G4double old_val = fAccThetaSumDeg.load();
        while (!fAccThetaSumDeg.compare_exchange_weak(old_val, old_val + thetaSumDeg)) {}
    }
    fAccThetaCount.fetch_add(thetaCount);
    
    // 撞击次数统计
    {
        G4double old_val = fAccHitCountSum.load();
        while (!fAccHitCountSum.compare_exchange_weak(old_val, old_val + hitCountSum)) {}
    }
    fAccHitCountN.fetch_add(hitCountN);
}

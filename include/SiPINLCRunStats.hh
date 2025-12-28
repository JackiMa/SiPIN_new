// SiPINLCRunStats.hh
// 线程安全的 Run 级别统计（基于 std::atomic）
//
// 光子去向分类（必须守恒）：
// 总产生 = Detected + LossIQE + AbsorbedCrystal + AbsorbedPTFE + AbsorbedGrease + EscapedTop + EscapedSide + EscapedOther
//
// 使用方式：
// - BeginOfRunAction：Reset()
// - EventAction：AccumulateEventStats(...)
// - EndOfRunAction (master)：读取各 Getter

#ifndef SiPINLCRunStats_h
#define SiPINLCRunStats_h 1

#include "globals.hh"
#include <atomic>

class SiPINLCRunStats
{
public:
    static SiPINLCRunStats& Instance();
    
    // === 生命周期管理 ===
    void Reset();  // BeginOfRunAction 调用
    
    // === 事件级累加 ===
    void AccumulateEventStats(
        G4int detected,           // 探测到的光子
        G4int scintGenerated,     // 产生的闪烁光子
        G4int cherenkovGenerated, // 产生的切伦科夫光子
        G4int absorbedCrystal,    // 被晶体自吸收
        G4int escapedTop,         // 从顶面逃逸
        G4int escapedSide,        // 从侧面逃逸
        G4int absorbedPTFE,       // 被 PTFE 吸收
        G4int absorbedGrease,     // 被 grease 吸收
        G4int escapedOther,       // 其他损失
        G4int escapedWorld,       // 逃到 World 的光子（调试用）
        G4int lossIQE,            // IQE 损失
        G4double thetaSumDeg,     // 入射角求和（度）
        G4int thetaCount,         // 入射角样本数
        G4double hitCountSum,     // 撞击次数求和
        G4int hitCountN           // 撞击次数样本数
    );
    
    // === Getters ===
    G4int NEvents() const { return fAccNEvents.load(); }
    
    // 光子产生
    G4int ScintGenerated() const { return fAccScintGenerated.load(); }
    G4int CherenkovGenerated() const { return fAccCherenkovGenerated.load(); }
    G4int TotalGenerated() const { return ScintGenerated() + CherenkovGenerated(); }
    
    // 光子去向
    G4int Detected() const { return fAccDetected.load(); }
    G4int LossIQE() const { return fAccLossIQE.load(); }
    G4int AbsorbedCrystal() const { return fAccAbsorbedCrystal.load(); }
    G4int AbsorbedPTFE() const { return fAccAbsorbedPTFE.load(); }
    G4int AbsorbedGrease() const { return fAccAbsorbedGrease.load(); }
    G4int EscapedTop() const { return fAccEscapedTop.load(); }
    G4int EscapedSide() const { return fAccEscapedSide.load(); }
    G4int EscapedOther() const { return fAccEscapedOther.load(); }
    G4int EscapedWorld() const { return fAccEscapedWorld.load(); }  // 调试用
    
    // 汇总
    G4int TotalAccounted() const {
        return Detected() + LossIQE() + AbsorbedCrystal() + AbsorbedPTFE() 
             + AbsorbedGrease() + EscapedTop() + EscapedSide() + EscapedOther();
    }
    
    // 守恒检查：返回 true 表示守恒
    G4bool CheckConservation() const {
        return TotalGenerated() == TotalAccounted();
    }
    
    // 守恒差异
    G4int ConservationDelta() const {
        return TotalGenerated() - TotalAccounted();
    }
    
    // 入射角均值
    G4double ThetaSumDeg() const { return fAccThetaSumDeg.load(); }
    G4int ThetaCount() const { return fAccThetaCount.load(); }
    G4double MeanThetaDeg() const {
        return (ThetaCount() > 0) ? (ThetaSumDeg() / ThetaCount()) : 0.0;
    }
    
    // 撞击次数均值
    G4double HitCountSum() const { return fAccHitCountSum.load(); }
    G4int HitCountN() const { return fAccHitCountN.load(); }
    G4double MeanHitCount() const {
        return (HitCountN() > 0) ? (HitCountSum() / HitCountN()) : 0.0;
    }
    
    // 光收集效率
    G4double LightCollectionEfficiency() const {
        G4int total = TotalGenerated();
        return (total > 0) ? (G4double)Detected() / total : 0.0;
    }

private:
    SiPINLCRunStats() = default;
    
    std::atomic<G4int> fAccNEvents{0};
    
    // 光子产生
    std::atomic<G4int> fAccScintGenerated{0};
    std::atomic<G4int> fAccCherenkovGenerated{0};
    
    // 光子去向（8个分类）
    std::atomic<G4int> fAccDetected{0};        // 探测成功
    std::atomic<G4int> fAccLossIQE{0};         // IQE 损失
    std::atomic<G4int> fAccAbsorbedCrystal{0}; // 晶体自吸收
    std::atomic<G4int> fAccAbsorbedPTFE{0};    // PTFE 吸收
    std::atomic<G4int> fAccAbsorbedGrease{0};  // Grease 吸收
    std::atomic<G4int> fAccEscapedTop{0};      // 顶面逃逸
    std::atomic<G4int> fAccEscapedSide{0};     // 侧面逃逸
    std::atomic<G4int> fAccEscapedOther{0};    // 其他
    std::atomic<G4int> fAccEscapedWorld{0};    // 逃到 World（调试用）
    
    // 入射角统计
    std::atomic<G4double> fAccThetaSumDeg{0.0};
    std::atomic<G4int> fAccThetaCount{0};
    
    // 撞击次数统计
    std::atomic<G4double> fAccHitCountSum{0.0};
    std::atomic<G4int> fAccHitCountN{0};
};

#endif

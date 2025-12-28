// SiPINLCSteppingAction.hh
// 光学边界处理
//
// 处理流程：
// 1. 光子产生统计
// 2. 底面贴合处理（概率 q）
// 3. Si 界面处理（TMM 三分支）
// 4. wallModel 调试拦截
// 5. 侧面贴合处理（概率 p）
// 6. 光子终止归类
//
// 重要：使用 Kill + Spawn 策略处理反射
// 因为 Geant4 会在 UserSteppingAction 返回后覆盖 track 状态

#ifndef SiPINLCSteppingAction_h
#define SiPINLCSteppingAction_h 1

#include "G4UserSteppingAction.hh"
#include "G4ThreeVector.hh"
#include "globals.hh"

class SiPINLCEventAction;
class G4Step;
class G4Track;
class G4SteppingManager;

class SiPINLCSteppingAction : public G4UserSteppingAction
{
public:
    SiPINLCSteppingAction(SiPINLCEventAction* event);
    ~SiPINLCSteppingAction() override;
    
    void UserSteppingAction(const G4Step* step) override;

private:
    SiPINLCEventAction* fEventAction;
    
    // === 辅助方法 ===
    
    // 统计光子产生（闪烁/切伦科夫/GPS）
    void CountPhotonGeneration(G4Track* track);
    
    // 判断位置是否在晶体底面
    G4bool IsAtCrystalBottom(const G4ThreeVector& pos);
    
    // 处理底面贴合（GAGG→Si TMM）
    // 返回 true 表示已处理
    G4bool HandleBottomContact(G4Track* track, const G4Step* step);
    
    // 处理 Si 界面（grease/air→Si TMM）
    G4bool HandleSiInterface(G4Track* track, const G4Step* step, const G4String& preVolName);
    
    // 处理 wallModel 调试拦截
    G4bool HandleWallModel(G4Track* track, const G4Step* step);
    
    // wallModel fallback：处理漏过主拦截点的光子
    G4bool HandleWallModelFallback(G4Track* track, const G4Step* step);
    
    // 处理侧面贴合（PTFE 反射）
    G4bool HandleSideContact(G4Track* track, const G4Step* step);
    
    // 处理顶面贴合（PTFE 反射）
    G4bool HandleTopContact(G4Track* track, const G4Step* step);
    
    // 处理 air_gap → Scintillator (PTFE) 边界
    // 当 p/t < 1 时，进入 air_gap 的光子到达 PTFE 边界
    G4bool HandleAirGapToPTFE(G4Track* track, const G4Step* step);
    
    // 记录探测成功
    void RecordDetection(G4Track* track, const G4Step* step);
    
    // 分类光子终止原因
    void ClassifyPhotonFate(G4Track* track, const G4String& preVolName, const G4String& postVolName);
    
    // === Kill + Spawn 策略 ===
    // Kill 当前光子并发射一个反射后的新光子
    // 使用 fpSteppingManager->GetfSecondary() 添加新粒子
    void SpawnReflectedPhoton(G4Track* originalTrack,
                               const G4ThreeVector& newPos,
                               const G4ThreeVector& newDir);
};

#endif

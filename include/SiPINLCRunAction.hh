// SiPINLCRunAction.hh
// Run 管理：直方图定义、文件输出、统计汇总

#ifndef SiPINLCRunAction_h
#define SiPINLCRunAction_h 1

#include "G4UserRunAction.hh"
#include "globals.hh"
#include <fstream>

class SiPINLCPrimaryGeneratorAction;
class SiPINLCRun;
class G4Run;

class SiPINLCRunAction : public G4UserRunAction
{
public:
    SiPINLCRunAction(SiPINLCPrimaryGeneratorAction* prim = nullptr);
    ~SiPINLCRunAction() override;
    
    G4Run* GenerateRun() override;
    void BeginOfRunAction(const G4Run*) override;
    void EndOfRunAction(const G4Run*) override;

private:
    SiPINLCRun* fRun;
    SiPINLCPrimaryGeneratorAction* fPrimary;
    
    // 创建直方图
    void CreateHistograms();
    
    // 写入 CSV 统计汇总
    void WriteRunSummaryCSV(G4int runID);
    
    // 打印 Run 统计摘要
    void PrintRunSummary(G4int runID);
    
    // 文件工具
    bool fileExists(const G4String& fileName);
    G4String getNewfileName(G4String baseFileName = "SiPINLC_run");
};

#endif

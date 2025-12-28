// GeometryRegistry.hh
// 全局几何体注册表，可通过名字获取几何体信息
//
// 用法：
//   在 DetectorConstruction::Construct() 中：
//     GeometryRegistry::Register("crystal", p_crystal);
//   
//   在 SteppingAction 中：
//     auto* crystal = GeometryRegistry::Get("crystal");
//     if (crystal) {
//         G4ThreeVector pos = crystal->GetAbsolutePosition();
//     }

#ifndef GeometryRegistry_hh
#define GeometryRegistry_hh

#include "MyPhysicalVolume.hh"
#include <map>
#include <string>

class GeometryRegistry
{
public:
    // 注册几何体
    static void Register(const G4String& name, MyPhysicalVolume* volume) {
        GetMap()[name] = volume;
    }
    
    // 获取几何体（不存在返回 nullptr）
    static MyPhysicalVolume* Get(const G4String& name) {
        auto& map = GetMap();
        auto it = map.find(name);
        return (it != map.end()) ? it->second : nullptr;
    }
    
    // 获取几何体位置（不存在返回零向量）
    static G4ThreeVector GetPosition(const G4String& name) {
        auto* vol = Get(name);
        return vol ? vol->GetAbsolutePosition() : G4ThreeVector(0, 0, 0);
    }
    
    // 清除所有注册（在重建几何时调用）
    static void Clear() {
        GetMap().clear();
    }
    
    // 打印所有注册的几何体
    static void Print() {
        G4cout << "\n=== Registered Geometry Volumes ===" << G4endl;
        for (const auto& kv : GetMap()) {
            auto pos = kv.second->GetAbsolutePosition();
            G4cout << "  " << kv.first << ": (" 
                   << pos.x()/mm << ", " << pos.y()/mm << ", " << pos.z()/mm 
                   << ") mm" << G4endl;
        }
        G4cout << "==================================\n" << G4endl;
    }

private:
    static std::map<G4String, MyPhysicalVolume*>& GetMap() {
        static std::map<G4String, MyPhysicalVolume*> registry;
        return registry;
    }
};

#endif



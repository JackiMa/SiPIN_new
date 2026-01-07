## 模拟说明


## 统计信息
### 获取的统计信息
#### Energy Spectrum
- Source Spectrum: 放射源抽样的能谱
- PassingEnergy: 从上到下穿透所有屏蔽层的总能谱，包含初级粒子和次级粒子
- Edep in Crystal: 在闪烁体中沉积能量的总能谱
#### Spectrum
- ScintillationWavelength: 闪烁体中产生的闪烁光光谱
- CherenkovLightWavelength: 闪烁体中产生的切伦科夫光光谱
- FiberNumericalAperturelength: 从闪烁体进入到光纤数值孔径的光谱
- ScintillationWavelength: 从闪烁体进入到光纤的光谱
#### SourcePosition
- 所抽样的放射源位置分布

## 工具

- Geant4 stepping table 轨迹可视化（GUI/CLI）：见 `docs/g4_track_viewer_gui.md`（脚本：`scripts/g4_track_viewer_gui.py`）

## 项目总入口（工作台）

- 建议从 `WORKBENCH.md` 开始：它把“模拟代码 / 需要跑的宏 / 原始结果 / 结果分析 / 论文 / 过程文档”串成一条可追溯流水线。

# TODO
增加hit到si的角度分布进行统计
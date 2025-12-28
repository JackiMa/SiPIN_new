## Geant4 轨迹（Stepping Table）可视化：GUI 小工具

脚本位置：`scripts/g4_track_viewer_gui.py`

### 你需要粘贴/输入的文本格式

类似下面这种（可以带前缀 `G4WT2 >`，没关系）：

```text
G4WT2 > Step#    X(mm)    Y(mm)    Z(mm) KinE(MeV)  dE(MeV) StepLeng TrackLeng  NextVolume ProcName
G4WT2 >     0        0        0    -10.2     2e-06        0        0         0 Scintillator_crystal initStep
...
```

### GUI 模式（推荐）

```bash
python3 /home/wsl2/myGeant4/SiPINLC/scripts/g4_track_viewer_gui.py
```

如果报错 `No module named 'tkinter'`（WSL/Ubuntu 常见），先安装：

```bash
sudo apt-get update && sudo apt-get install -y python3-tk
```

功能：
- **Paste/Open**：直接粘贴文本或打开 `.log/.out/.txt`
- **View**：`3d` 或 `proj`（XY/XZ/YZ 三视图）
- **Color by**：按 `NextVolume` / `ProcName` 着色，或选 `step` 做 **Step# 红→蓝渐变**（方便看顺序）
- **Save PNG**：一键导出图片

### CLI 导出模式（无显示环境也能用）

```bash
python3 /home/wsl2/myGeant4/SiPINLC/scripts/g4_track_viewer_gui.py \
  -i your.log -o track.png --view 3d --color-by volume

# 按 step 顺序红→蓝渐变
python3 /home/wsl2/myGeant4/SiPINLC/scripts/g4_track_viewer_gui.py \
  -i your.log -o track_step.png --view proj --color-by step
```



# Geant4 stepping table 轨迹可视化（GUI/CLI）

这个工具用于把 Geant4 的 stepping table（例如 `SiPINLC.out`、`optPhoton.out`、或其它含 Step# / X/Y/Z / ProcName 的输出）转换为更易读的轨迹图，支持 **GUI 交互** 和 **命令行批处理导出**。

对应脚本：`scripts/g4_track_viewer_gui.py`

---

## 输入文件应该长什么样？

典型输入来自 Geant4 verbose 输出（stepping table），例如包含如下列：

- Step#
- X(mm), Y(mm), Z(mm)
- ProcName / NextVolume（或类似信息）

你可以直接把 `build/SiPINLC.out` 或 `optPhoton.out` 之类的文件作为输入。

---

## GUI 模式（交互查看）

在工程根目录运行：

```bash
python3 scripts/g4_track_viewer_gui.py
```

然后在 GUI 中选择输入文件并导出图片。

---

## CLI 模式（批处理导出图片）

脚本支持命令行模式：必须显式指定输入与输出路径。

示例：

```bash
python3 scripts/g4_track_viewer_gui.py --input build/SiPINLC.out --output track.png
```

如果未提供 `--output`，脚本会报错并退出（这是刻意设计，避免“输出写到哪里不清楚”）。

---

## 常见问题

- **打不开文件 / 中文乱码**：脚本会用 `utf-8` 并允许忽略错误字符；如果你的输出编码非常特殊，建议先用 `iconv` 转成 UTF-8 再导入。
- **轨迹太密**：建议先在 Geant4 侧减少 `beamOn` 或降低 verbose 范围，只导出你关心的事件。



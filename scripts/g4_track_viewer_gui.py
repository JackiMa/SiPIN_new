#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Geant4 trajectory (stepping table) viewer.

Supports input like:
G4WT2 > Step#    X(mm)    Y(mm)    Z(mm) KinE(MeV)  dE(MeV) StepLeng TrackLeng  NextVolume ProcName
G4WT2 >     0        0        0    -10.2     2e-06        0        0         0 Scintillator_crystal initStep
...

GUI: paste text / open file -> visualize 3D + projections.
CLI: --input ... --output ... (headless export).
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple, Union


def _try_import_matplotlib(headless: bool) -> None:
    # Use a safe backend for CLI export / no display.
    if headless:
        import matplotlib

        matplotlib.use("Agg")


@dataclass
class StepRow:
    step: int
    x_mm: float
    y_mm: float
    z_mm: float
    kine_mev: float
    de_mev: float
    step_len: float
    track_len: float
    next_volume: str
    proc_name: str


HEADER_RE = re.compile(r"\bStep#\b.*\bX\(mm\)\b.*\bY\(mm\)\b.*\bZ\(mm\)\b", re.IGNORECASE)


def parse_geant4_stepping_table(text: str) -> List[StepRow]:
    """
    Parse stepping table lines. Robust to:
    - prefix like "G4WT2 >"
    - multiple spaces
    - scientific notation
    - missing/extra lines
    """
    rows: List[StepRow] = []
    started = False

    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue

        # Remove optional thread prefix like: "G4WT2 >"
        if ">" in line:
            # keep right side for table rows
            line = line.split(">", 1)[1].strip()

        if not started:
            if HEADER_RE.search(line):
                started = True
            continue

        # Allow repeated headers later
        if HEADER_RE.search(line):
            continue

        parts = line.split()
        # Expected: Step# X Y Z KinE dE StepLeng TrackLeng NextVolume ProcName
        # Some Geant4 prints may omit ProcName; guard for that.
        if len(parts) < 9:
            continue

        try:
            step = int(parts[0])
            x_mm = float(parts[1])
            y_mm = float(parts[2])
            z_mm = float(parts[3])
            kine_mev = float(parts[4])
            de_mev = float(parts[5])
            step_len = float(parts[6])
            track_len = float(parts[7])
        except ValueError:
            # Not a data row
            continue

        next_volume = parts[8]
        proc_name = parts[9] if len(parts) >= 10 else ""

        rows.append(
            StepRow(
                step=step,
                x_mm=x_mm,
                y_mm=y_mm,
                z_mm=z_mm,
                kine_mev=kine_mev,
                de_mev=de_mev,
                step_len=step_len,
                track_len=track_len,
                next_volume=next_volume,
                proc_name=proc_name,
            )
        )

    # If there was no header, try a fallback: parse any line starting with integer + 3 floats.
    if not rows:
        for raw in text.splitlines():
            line = raw.strip()
            if not line:
                continue
            if ">" in line:
                line = line.split(">", 1)[1].strip()
            parts = line.split()
            if len(parts) < 4:
                continue
            try:
                step = int(parts[0])
                x_mm = float(parts[1])
                y_mm = float(parts[2])
                z_mm = float(parts[3])
            except ValueError:
                continue
            # Fill unknown columns with zeros.
            kine_mev = float(parts[4]) if len(parts) > 4 else 0.0
            de_mev = float(parts[5]) if len(parts) > 5 else 0.0
            step_len = float(parts[6]) if len(parts) > 6 else 0.0
            track_len = float(parts[7]) if len(parts) > 7 else 0.0
            next_volume = parts[8] if len(parts) > 8 else ""
            proc_name = parts[9] if len(parts) > 9 else ""
            rows.append(
                StepRow(
                    step=step,
                    x_mm=x_mm,
                    y_mm=y_mm,
                    z_mm=z_mm,
                    kine_mev=kine_mev,
                    de_mev=de_mev,
                    step_len=step_len,
                    track_len=track_len,
                    next_volume=next_volume,
                    proc_name=proc_name,
                )
            )

    rows.sort(key=lambda r: r.step)
    return rows


def _palette(n: int) -> List[str]:
    # deterministic palette
    base = [
        "#1f77b4",
        "#ff7f0e",
        "#2ca02c",
        "#d62728",
        "#9467bd",
        "#8c564b",
        "#e377c2",
        "#7f7f7f",
        "#bcbd22",
        "#17becf",
    ]
    if n <= len(base):
        return base[:n]
    out = base[:]
    i = 0
    while len(out) < n:
        out.append(base[i % len(base)])
        i += 1
    return out


ColorLegend = Union[Dict[str, str], None]


def build_color_map(rows: Sequence[StepRow], mode: str) -> Tuple[List[str], ColorLegend]:
    """
    mode: 'volume' or 'process' or 'step'
    Returns per-row colors (by segment start) and legend map (None for 'step').
    """
    if mode not in {"volume", "process", "step"}:
        mode = "volume"

    if mode == "step":
        # red -> blue with increasing step order
        try:
            from matplotlib.colors import LinearSegmentedColormap, to_hex
        except Exception:
            # Should not happen if matplotlib is installed; fallback to fixed color.
            return ["#ff0000" for _ in rows], None

        n = max(1, len(rows))
        cmap = LinearSegmentedColormap.from_list("step_red_to_blue", ["#ff0000", "#0000ff"])
        if n == 1:
            return [to_hex(cmap(0.0))], None
        per = [to_hex(cmap(i / (n - 1))) for i in range(n)]
        return per, None

    keys = []
    for r in rows:
        keys.append(r.next_volume if mode == "volume" else r.proc_name)
    uniq = []
    seen = set()
    for k in keys:
        if k not in seen:
            seen.add(k)
            uniq.append(k)

    colors = _palette(len(uniq))
    legend: Dict[str, str] = {k: colors[i] for i, k in enumerate(uniq)}
    per = [legend[k] for k in keys]
    return per, legend


def plot_trajectory(
    rows: Sequence[StepRow],
    view: str = "3d",
    color_by: str = "volume",
    show_points: bool = True,
    annotate_steps: bool = False,
    title: Optional[str] = None,
):
    import matplotlib.pyplot as plt

    if not rows:
        fig = plt.figure(figsize=(8, 5))
        ax = fig.add_subplot(111)
        ax.text(0.5, 0.5, "No steps parsed.", ha="center", va="center")
        ax.set_axis_off()
        return fig

    xs = [r.x_mm for r in rows]
    ys = [r.y_mm for r in rows]
    zs = [r.z_mm for r in rows]

    per_color, legend = build_color_map(rows, color_by)

    fig = plt.figure(figsize=(10, 7))
    if view == "3d":
        ax = fig.add_subplot(111, projection="3d")
        for i in range(len(rows) - 1):
            ax.plot(
                xs[i : i + 2],
                ys[i : i + 2],
                zs[i : i + 2],
                color=per_color[i],
                linewidth=2.0,
            )
        if show_points:
            ax.scatter(xs, ys, zs, s=18, c=per_color, depthshade=False)
        if annotate_steps:
            for r in rows:
                ax.text(r.x_mm, r.y_mm, r.z_mm, str(r.step), fontsize=8)
        ax.set_xlabel("X (mm)")
        ax.set_ylabel("Y (mm)")
        ax.set_zlabel("Z (mm)")
    else:
        # projections in one figure
        ax_xy = fig.add_subplot(2, 2, 1)
        ax_xz = fig.add_subplot(2, 2, 2)
        ax_yz = fig.add_subplot(2, 2, 3)
        ax_info = fig.add_subplot(2, 2, 4)
        ax_info.axis("off")

        def draw_2d(ax, a, b, xlabel, ylabel):
            for i in range(len(rows) - 1):
                ax.plot(a[i : i + 2], b[i : i + 2], color=per_color[i], linewidth=2.0)
            if show_points:
                ax.scatter(a, b, s=18, c=per_color)
            if annotate_steps:
                for r, aa, bb in zip(rows, a, b):
                    ax.text(aa, bb, str(r.step), fontsize=8)
            ax.set_xlabel(xlabel)
            ax.set_ylabel(ylabel)
            ax.grid(True, alpha=0.25)

        draw_2d(ax_xy, xs, ys, "X (mm)", "Y (mm)")
        ax_xy.set_title("XY")
        draw_2d(ax_xz, xs, zs, "X (mm)", "Z (mm)")
        ax_xz.set_title("XZ")
        draw_2d(ax_yz, ys, zs, "Y (mm)", "Z (mm)")
        ax_yz.set_title("YZ")

        # info block
        r0, rN = rows[0], rows[-1]
        info = (
            f"Steps: {len(rows)} (#{r0.step} → #{rN.step})\n"
            f"Start: ({r0.x_mm:.3g}, {r0.y_mm:.3g}, {r0.z_mm:.3g}) mm\n"
            f"End:   ({rN.x_mm:.3g}, {rN.y_mm:.3g}, {rN.z_mm:.3g}) mm\n"
            f"TrackLen(end): {rN.track_len:.6g}\n"
            f"ColorBy: {color_by}\n"
        )
        ax_info.text(0.0, 1.0, info, va="top", family="monospace")

    if title is None:
        title = "Geant4 Track Viewer"
    fig.suptitle(title)

    # Legend or step colorbar
    if color_by == "step":
        try:
            from matplotlib.cm import ScalarMappable
            from matplotlib.colors import LinearSegmentedColormap, Normalize

            cmap = LinearSegmentedColormap.from_list("step_red_to_blue", ["#ff0000", "#0000ff"])
            norm = Normalize(vmin=rows[0].step, vmax=rows[-1].step if rows[-1].step != rows[0].step else rows[0].step + 1)
            sm = ScalarMappable(norm=norm, cmap=cmap)
            sm.set_array([])
            cbar = fig.colorbar(sm, ax=fig.axes, fraction=0.03, pad=0.02)
            cbar.set_label("Step# (red → blue)")
        except Exception:
            pass
    else:
        # Legend (limit size to keep readable)
        import matplotlib.lines as mlines

        handles = []
        if isinstance(legend, dict):
            for k, c in list(legend.items())[:12]:
                label = k if k else "(empty)"
                handles.append(mlines.Line2D([], [], color=c, label=label, linewidth=3))
        if handles:
            fig.legend(handles=handles, loc="upper right", bbox_to_anchor=(0.98, 0.95))

    # Note: colorbar/3D axes can conflict with tight_layout; keep it best-effort and quiet.
    try:
        import warnings

        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            fig.tight_layout(rect=(0, 0, 0.95, 0.95))
    except Exception:
        pass
    return fig


def run_cli(args: argparse.Namespace) -> int:
    _try_import_matplotlib(headless=True)
    import matplotlib.pyplot as plt

    with open(args.input, "r", encoding="utf-8", errors="ignore") as f:
        text = f.read()

    rows = parse_geant4_stepping_table(text)
    fig = plot_trajectory(
        rows,
        view=args.view,
        color_by=args.color_by,
        show_points=not args.no_points,
        annotate_steps=args.annotate,
        title=os.path.basename(args.input),
    )
    fig.savefig(args.output, dpi=200)
    plt.close(fig)
    return 0


def run_gui() -> int:
    # GUI needs a display + tkinter.
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, ttk
    except ModuleNotFoundError as e:
        print("ERROR: GUI mode requires tkinter, but it is not available in your Python.", file=sys.stderr)
        print("", file=sys.stderr)
        print("On Ubuntu/WSL you can install it with:", file=sys.stderr)
        print("  sudo apt-get update && sudo apt-get install -y python3-tk", file=sys.stderr)
        print("", file=sys.stderr)
        print(f"Original error: {e}", file=sys.stderr)
        return 2

    import matplotlib
    from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg, NavigationToolbar2Tk

    # Try to pick a reasonable interactive backend.
    matplotlib.use("TkAgg")

    class App(tk.Tk):
        def __init__(self) -> None:
            super().__init__()
            self.title("Geant4 Track Viewer (Paste stepping table)")
            self.geometry("1200x800")

            self.rows: List[StepRow] = []

            # Left panel (input)
            left = ttk.Frame(self)
            left.pack(side=tk.LEFT, fill=tk.Y, padx=8, pady=8)

            ttk.Label(left, text="Paste Geant4 stepping table here:").pack(anchor="w")
            self.text = tk.Text(left, width=55, height=30, wrap="none")
            self.text.pack(fill=tk.BOTH, expand=False)

            btns = ttk.Frame(left)
            btns.pack(fill=tk.X, pady=(6, 0))
            ttk.Button(btns, text="Open file...", command=self.open_file).pack(side=tk.LEFT)
            ttk.Button(btns, text="Clear", command=lambda: self.text.delete("1.0", tk.END)).pack(
                side=tk.LEFT, padx=6
            )
            ttk.Button(btns, text="Parse + Draw", command=self.parse_and_draw).pack(side=tk.LEFT)

            opts = ttk.LabelFrame(left, text="Options")
            opts.pack(fill=tk.X, pady=10)

            self.view_var = tk.StringVar(value="3d")
            ttk.Label(opts, text="View:").grid(row=0, column=0, sticky="w", padx=6, pady=4)
            ttk.Combobox(opts, textvariable=self.view_var, values=["3d", "proj"], width=10).grid(
                row=0, column=1, sticky="w", padx=6, pady=4
            )

            self.color_var = tk.StringVar(value="volume")
            ttk.Label(opts, text="Color by:").grid(row=1, column=0, sticky="w", padx=6, pady=4)
            ttk.Combobox(opts, textvariable=self.color_var, values=["volume", "process", "step"], width=10).grid(
                row=1, column=1, sticky="w", padx=6, pady=4
            )

            self.points_var = tk.BooleanVar(value=True)
            ttk.Checkbutton(opts, text="Show step points", variable=self.points_var).grid(
                row=2, column=0, columnspan=2, sticky="w", padx=6, pady=2
            )

            self.annot_var = tk.BooleanVar(value=False)
            ttk.Checkbutton(opts, text="Annotate step#", variable=self.annot_var).grid(
                row=3, column=0, columnspan=2, sticky="w", padx=6, pady=2
            )

            ttk.Button(opts, text="Save plot as PNG...", command=self.save_png).grid(
                row=4, column=0, columnspan=2, sticky="we", padx=6, pady=(8, 6)
            )

            self.status = ttk.Label(left, text="Ready.", foreground="#444")
            self.status.pack(fill=tk.X, pady=(10, 0))

            # Right panel (plot)
            right = ttk.Frame(self)
            right.pack(side=tk.RIGHT, fill=tk.BOTH, expand=True, padx=8, pady=8)

            self.fig = None
            self.canvas = None
            self.toolbar = None
            self.plot_container = right

        def set_status(self, msg: str) -> None:
            self.status.configure(text=msg)
            self.update_idletasks()

        def open_file(self) -> None:
            path = filedialog.askopenfilename(
                title="Open stepping table text",
                filetypes=[("Text", "*.txt *.log *.out *.dat *.csv"), ("All files", "*.*")],
            )
            if not path:
                return
            try:
                with open(path, "r", encoding="utf-8", errors="ignore") as f:
                    content = f.read()
                self.text.delete("1.0", tk.END)
                self.text.insert(tk.END, content)
                self.set_status(f"Loaded: {path}")
            except Exception as e:
                messagebox.showerror("Open file failed", str(e))

        def parse_and_draw(self) -> None:
            txt = self.text.get("1.0", tk.END)
            rows = parse_geant4_stepping_table(txt)
            if not rows:
                messagebox.showwarning(
                    "Parse failed",
                    "No steps parsed.\n\nTip: make sure you pasted the header line containing 'Step# X(mm) Y(mm) Z(mm)'.",
                )
                self.set_status("Parse failed: 0 rows")
                return
            self.rows = rows
            self.draw()
            self.set_status(f"Parsed {len(rows)} steps. Start step={rows[0].step}, end step={rows[-1].step}.")

        def draw(self) -> None:
            import matplotlib.pyplot as plt

            if self.canvas is not None:
                self.canvas.get_tk_widget().destroy()
                self.canvas = None
            if self.toolbar is not None:
                self.toolbar.destroy()
                self.toolbar = None
            if self.fig is not None:
                plt.close(self.fig)
                self.fig = None

            view = self.view_var.get().strip().lower()
            if view not in {"3d", "proj"}:
                view = "3d"

            self.fig = plot_trajectory(
                self.rows,
                view=view,
                color_by=self.color_var.get().strip().lower(),
                show_points=bool(self.points_var.get()),
                annotate_steps=bool(self.annot_var.get()),
                title="Geant4 Track Viewer",
            )
            self.canvas = FigureCanvasTkAgg(self.fig, master=self.plot_container)
            self.canvas.draw()
            self.canvas.get_tk_widget().pack(fill=tk.BOTH, expand=True)
            self.toolbar = NavigationToolbar2Tk(self.canvas, self.plot_container)
            self.toolbar.update()

        def save_png(self) -> None:
            if not self.rows:
                messagebox.showinfo("Nothing to save", "Please parse and draw first.")
                return
            path = filedialog.asksaveasfilename(
                title="Save plot as PNG",
                defaultextension=".png",
                filetypes=[("PNG image", "*.png")],
            )
            if not path:
                return
            try:
                # Re-render with current options to ensure consistent export.
                fig = plot_trajectory(
                    self.rows,
                    view=self.view_var.get().strip().lower(),
                    color_by=self.color_var.get().strip().lower(),
                    show_points=bool(self.points_var.get()),
                    annotate_steps=bool(self.annot_var.get()),
                    title="Geant4 Track Viewer",
                )
                fig.savefig(path, dpi=220)
                import matplotlib.pyplot as plt

                plt.close(fig)
                self.set_status(f"Saved: {path}")
            except Exception as e:
                messagebox.showerror("Save failed", str(e))

    app = App()
    app.mainloop()
    return 0


def main(argv: Optional[Sequence[str]] = None) -> int:
    p = argparse.ArgumentParser(description="Geant4 stepping table trajectory viewer (GUI + CLI export).")
    p.add_argument("--gui", action="store_true", help="Force GUI mode (default if no --input).")
    p.add_argument("--input", "-i", help="Input text/log file containing the stepping table.")
    p.add_argument("--output", "-o", help="Output image path (e.g. out.png) for CLI mode.")
    p.add_argument("--view", choices=["3d", "proj"], default="3d", help="3d or 2d projections.")
    p.add_argument("--color-by", choices=["volume", "process", "step"], default="volume", help="Color segments by.")
    p.add_argument("--no-points", action="store_true", help="Do not draw step points.")
    p.add_argument("--annotate", action="store_true", help="Annotate step numbers.")

    args = p.parse_args(argv)

    if args.input:
        if not args.output:
            print("ERROR: CLI mode needs --output, e.g. -o track.png", file=sys.stderr)
            return 2
        if not os.path.exists(args.input):
            print(f"ERROR: input not found: {args.input}", file=sys.stderr)
            return 2
        return run_cli(args)

    # Default: GUI
    return run_gui()


if __name__ == "__main__":
    raise SystemExit(main())



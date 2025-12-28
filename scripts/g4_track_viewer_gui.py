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
import signal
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


def _float_or_none(s: str) -> Optional[float]:
    try:
        return float(str(s).strip())
    except Exception:
        return None


@dataclass
class Box3D:
    """Axis-aligned box in mm, centered at (cx, cy, cz)."""

    dx_mm: float = 5.0
    dy_mm: float = 5.0
    dz_mm: float = 5.0
    cx_mm: float = 0.0
    cy_mm: float = 0.0
    cz_mm: float = 0.0

    def half_sizes(self) -> Tuple[float, float, float]:
        return (abs(self.dx_mm) / 2.0, abs(self.dy_mm) / 2.0, abs(self.dz_mm) / 2.0)


def _point_in_box(x: float, y: float, z: float, box: Box3D, tol_mm: float = 0.0) -> bool:
    hx, hy, hz = box.half_sizes()
    cx, cy, cz = box.cx_mm, box.cy_mm, box.cz_mm
    tol = abs(tol_mm)
    return (abs(x - cx) <= hx + tol) and (abs(y - cy) <= hy + tol) and (abs(z - cz) <= hz + tol)


def _filter_rows_in_box(rows: Sequence[StepRow], box: Box3D, tol_mm: float = 0.0) -> List[StepRow]:
    out: List[StepRow] = []
    for r in rows:
        if _point_in_box(r.x_mm, r.y_mm, r.z_mm, box, tol_mm=tol_mm):
            out.append(r)
    return out


def _points_on_box_surface_mask(
    xs: Sequence[float],
    ys: Sequence[float],
    zs: Sequence[float],
    box: Box3D,
    tol_mm: float,
) -> List[bool]:
    """
    Return mask for points that are on/near the box surface (within tolerance).
    A point is considered "on surface" if it is inside the box (with tolerance)
    AND at least one coordinate is within tol of a face plane.
    """
    hx, hy, hz = box.half_sizes()
    cx, cy, cz = box.cx_mm, box.cy_mm, box.cz_mm
    tol = abs(tol_mm)
    out: List[bool] = []
    for x, y, z in zip(xs, ys, zs):
        dx = abs(x - cx)
        dy = abs(y - cy)
        dz = abs(z - cz)
        inside = (dx <= hx + tol) and (dy <= hy + tol) and (dz <= hz + tol)
        if not inside:
            out.append(False)
            continue
        on_face = (abs(dx - hx) <= tol) or (abs(dy - hy) <= tol) or (abs(dz - hz) <= tol)
        out.append(bool(on_face))
    return out


def _draw_box_wireframe_3d(ax, box: Box3D, color: str = "#444", linewidth: float = 1.2, alpha: float = 0.8):
    hx, hy, hz = box.half_sizes()
    cx, cy, cz = box.cx_mm, box.cy_mm, box.cz_mm
    x0, x1 = cx - hx, cx + hx
    y0, y1 = cy - hy, cy + hy
    z0, z1 = cz - hz, cz + hz
    # 12 edges
    edges = [
        # bottom rectangle (z0)
        ((x0, y0, z0), (x1, y0, z0)),
        ((x1, y0, z0), (x1, y1, z0)),
        ((x1, y1, z0), (x0, y1, z0)),
        ((x0, y1, z0), (x0, y0, z0)),
        # top rectangle (z1)
        ((x0, y0, z1), (x1, y0, z1)),
        ((x1, y0, z1), (x1, y1, z1)),
        ((x1, y1, z1), (x0, y1, z1)),
        ((x0, y1, z1), (x0, y0, z1)),
        # verticals
        ((x0, y0, z0), (x0, y0, z1)),
        ((x1, y0, z0), (x1, y0, z1)),
        ((x1, y1, z0), (x1, y1, z1)),
        ((x0, y1, z0), (x0, y1, z1)),
    ]
    for (xa, ya, za), (xb, yb, zb) in edges:
        ax.plot([xa, xb], [ya, yb], [za, zb], color=color, linewidth=linewidth, alpha=alpha)


def _draw_box_outline_2d(ax, box: Box3D, plane: str, color: str = "#444", linewidth: float = 1.2, alpha: float = 0.8):
    hx, hy, hz = box.half_sizes()
    cx, cy, cz = box.cx_mm, box.cy_mm, box.cz_mm
    if plane == "xy":
        x0, x1 = cx - hx, cx + hx
        y0, y1 = cy - hy, cy + hy
        ax.plot([x0, x1, x1, x0, x0], [y0, y0, y1, y1, y0], color=color, linewidth=linewidth, alpha=alpha)
    elif plane == "xz":
        x0, x1 = cx - hx, cx + hx
        z0, z1 = cz - hz, cz + hz
        ax.plot([x0, x1, x1, x0, x0], [z0, z0, z1, z1, z0], color=color, linewidth=linewidth, alpha=alpha)
    elif plane == "yz":
        y0, y1 = cy - hy, cy + hy
        z0, z1 = cz - hz, cz + hz
        ax.plot([y0, y1, y1, y0, y0], [z0, z0, z1, z1, z0], color=color, linewidth=linewidth, alpha=alpha)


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
    crystal_box: Optional[Box3D] = None,
    show_crystal_box: bool = True,
    circle_on_box: bool = True,
    surface_tol_mm: float = 1e-3,
    world_box: Optional[Box3D] = None,
    crop_to_world: bool = True,
):
    import matplotlib.pyplot as plt

    if not rows:
        fig = plt.figure(figsize=(8, 5))
        ax = fig.add_subplot(111)
        ax.text(0.5, 0.5, "No steps parsed.", ha="center", va="center")
        ax.set_axis_off()
        return fig

    rows_plot = list(rows)
    if crop_to_world and world_box is not None:
        rows_plot = _filter_rows_in_box(rows_plot, world_box, tol_mm=0.0)
        if not rows_plot:
            fig = plt.figure(figsize=(8, 5))
            ax = fig.add_subplot(111)
            ax.text(0.5, 0.5, "All points are outside the world box; nothing to draw.", ha="center", va="center")
            ax.set_axis_off()
            return fig

    xs = [r.x_mm for r in rows_plot]
    ys = [r.y_mm for r in rows_plot]
    zs = [r.z_mm for r in rows_plot]

    per_color, legend = build_color_map(rows_plot, color_by)

    fig = plt.figure(figsize=(10, 7))
    if view == "3d":
        ax = fig.add_subplot(111, projection="3d")
        # crystal wireframe
        if crystal_box is not None and show_crystal_box:
            _draw_box_wireframe_3d(ax, crystal_box, color="#333", linewidth=1.2, alpha=0.65)
        for i in range(len(rows_plot) - 1):
            ax.plot(
                xs[i : i + 2],
                ys[i : i + 2],
                zs[i : i + 2],
                color=per_color[i],
                linewidth=2.0,
            )
        if show_points:
            ax.scatter(xs, ys, zs, s=18, c=per_color, depthshade=False)
            # circle points on crystal surface for easy in/out discrimination
            if crystal_box is not None and circle_on_box:
                mask = _points_on_box_surface_mask(xs, ys, zs, crystal_box, tol_mm=surface_tol_mm)
                xs_on = [x for x, m in zip(xs, mask) if m]
                ys_on = [y for y, m in zip(ys, mask) if m]
                zs_on = [z for z, m in zip(zs, mask) if m]
                if xs_on:
                    ax.scatter(
                        xs_on,
                        ys_on,
                        zs_on,
                        s=70,
                        facecolors="none",
                        edgecolors="#000000",
                        linewidths=1.4,
                        depthshade=False,
                    )
        if annotate_steps:
            for r in rows_plot:
                ax.text(r.x_mm, r.y_mm, r.z_mm, str(r.step), fontsize=8)
        ax.set_xlabel("X (mm)")
        ax.set_ylabel("Y (mm)")
        ax.set_zlabel("Z (mm)")

        # Keep crystal centered and enforce 1:1:1 aspect.
        center_box = crystal_box or world_box
        if center_box is not None:
            cx, cy, cz = center_box.cx_mm, center_box.cy_mm, center_box.cz_mm
        else:
            cx = sum(xs) / max(1, len(xs))
            cy = sum(ys) / max(1, len(ys))
            cz = sum(zs) / max(1, len(zs))
        half = None
        if world_box is not None:
            hx, hy, hz = world_box.half_sizes()
            half = max(hx, hy, hz)
        elif crystal_box is not None:
            hx, hy, hz = crystal_box.half_sizes()
            half = max(hx, hy, hz) * 1.2
        if half is None:
            # fallback: use data range
            half = max(
                max(abs(x - cx) for x in xs) if xs else 1.0,
                max(abs(y - cy) for y in ys) if ys else 1.0,
                max(abs(z - cz) for z in zs) if zs else 1.0,
            )
        ax.set_xlim(cx - half, cx + half)
        ax.set_ylim(cy - half, cy + half)
        ax.set_zlim(cz - half, cz + half)
        try:
            ax.set_box_aspect((1, 1, 1))
        except Exception:
            pass
    else:
        # projections in one figure
        ax_xy = fig.add_subplot(2, 2, 1)
        ax_xz = fig.add_subplot(2, 2, 2)
        ax_yz = fig.add_subplot(2, 2, 3)
        ax_info = fig.add_subplot(2, 2, 4)
        ax_info.axis("off")

        def draw_2d(ax, a, b, xlabel, ylabel):
            for i in range(len(rows_plot) - 1):
                ax.plot(a[i : i + 2], b[i : i + 2], color=per_color[i], linewidth=2.0)
            if show_points:
                ax.scatter(a, b, s=18, c=per_color)
                if crystal_box is not None and circle_on_box:
                    mask = _points_on_box_surface_mask(xs, ys, zs, crystal_box, tol_mm=surface_tol_mm)
                    a_on = [aa for aa, m in zip(a, mask) if m]
                    b_on = [bb for bb, m in zip(b, mask) if m]
                    if a_on:
                        ax.scatter(a_on, b_on, s=70, facecolors="none", edgecolors="#000000", linewidths=1.4)
            if annotate_steps:
                for r, aa, bb in zip(rows_plot, a, b):
                    ax.text(aa, bb, str(r.step), fontsize=8)
            ax.set_xlabel(xlabel)
            ax.set_ylabel(ylabel)
            ax.grid(True, alpha=0.25)
            ax.set_aspect("equal", adjustable="box")

        draw_2d(ax_xy, xs, ys, "X (mm)", "Y (mm)")
        ax_xy.set_title("XY")
        if crystal_box is not None and show_crystal_box:
            _draw_box_outline_2d(ax_xy, crystal_box, "xy", color="#333", linewidth=1.2, alpha=0.65)
        draw_2d(ax_xz, xs, zs, "X (mm)", "Z (mm)")
        ax_xz.set_title("XZ")
        if crystal_box is not None and show_crystal_box:
            _draw_box_outline_2d(ax_xz, crystal_box, "xz", color="#333", linewidth=1.2, alpha=0.65)
        draw_2d(ax_yz, ys, zs, "Y (mm)", "Z (mm)")
        ax_yz.set_title("YZ")
        if crystal_box is not None and show_crystal_box:
            _draw_box_outline_2d(ax_yz, crystal_box, "yz", color="#333", linewidth=1.2, alpha=0.65)

        # Keep crystal centered and enforce equal scale in 2D projections.
        center_box = crystal_box or world_box
        if center_box is not None:
            cx, cy, cz = center_box.cx_mm, center_box.cy_mm, center_box.cz_mm
        else:
            cx = sum(xs) / max(1, len(xs))
            cy = sum(ys) / max(1, len(ys))
            cz = sum(zs) / max(1, len(zs))
        half = None
        if world_box is not None:
            hx, hy, hz = world_box.half_sizes()
            half = max(hx, hy, hz)
        elif crystal_box is not None:
            hx, hy, hz = crystal_box.half_sizes()
            half = max(hx, hy, hz) * 1.2
        if half is None:
            half = max(
                max(abs(x - cx) for x in xs) if xs else 1.0,
                max(abs(y - cy) for y in ys) if ys else 1.0,
                max(abs(z - cz) for z in zs) if zs else 1.0,
            )
        ax_xy.set_xlim(cx - half, cx + half)
        ax_xy.set_ylim(cy - half, cy + half)
        ax_xz.set_xlim(cx - half, cx + half)
        ax_xz.set_ylim(cz - half, cz + half)
        ax_yz.set_xlim(cy - half, cy + half)
        ax_yz.set_ylim(cz - half, cz + half)

        # info block
        r0, rN = rows_plot[0], rows_plot[-1]
        info = (
            f"Steps: {len(rows)} (#{r0.step} → #{rN.step})\n"
            f"Start: ({r0.x_mm:.3g}, {r0.y_mm:.3g}, {r0.z_mm:.3g}) mm\n"
            f"End:   ({rN.x_mm:.3g}, {rN.y_mm:.3g}, {rN.z_mm:.3g}) mm\n"
            f"TrackLen(end): {rN.track_len:.6g}\n"
            f"ColorBy: {color_by}\n"
        )
        if world_box is not None:
            info += (
                f"\nWorld box (mm): {world_box.dx_mm:g}×{world_box.dy_mm:g}×{world_box.dz_mm:g}\n"
                f"CropToWorld: {bool(crop_to_world)}\n"
                f"Drawn rows: {len(rows_plot)}/{len(rows)}\n"
            )
        if crystal_box is not None:
            info += (
                f"\nCrystal box (mm): {crystal_box.dx_mm:g}×{crystal_box.dy_mm:g}×{crystal_box.dz_mm:g}\n"
                f"Center (mm): ({crystal_box.cx_mm:g}, {crystal_box.cy_mm:g}, {crystal_box.cz_mm:g})\n"
                f"Surface tol (mm): {surface_tol_mm:g}\n"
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
    box = Box3D(
        dx_mm=args.box_dx,
        dy_mm=args.box_dy,
        dz_mm=args.box_dz,
        cx_mm=args.box_cx,
        cy_mm=args.box_cy,
        cz_mm=args.box_cz,
    )
    world = Box3D(
        dx_mm=args.world_dx,
        dy_mm=args.world_dy,
        dz_mm=args.world_dz,
        cx_mm=box.cx_mm,
        cy_mm=box.cy_mm,
        cz_mm=box.cz_mm,
    )
    fig = plot_trajectory(
        rows,
        view=args.view,
        color_by=args.color_by,
        show_points=not args.no_points,
        annotate_steps=args.annotate,
        title=os.path.basename(args.input),
        crystal_box=box,
        show_crystal_box=not args.no_box,
        circle_on_box=not args.no_circle_on_box,
        surface_tol_mm=args.surface_tol_mm,
        world_box=world,
        crop_to_world=not args.no_crop_to_world,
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

    # Make Ctrl+C (SIGINT) quit the GUI reliably.
    _SIGINT_REQUESTED = {"flag": False}

    def _sigint_handler(sig, frame):  # type: ignore[no-untyped-def]
        _SIGINT_REQUESTED["flag"] = True

    try:
        signal.signal(signal.SIGINT, _sigint_handler)
    except Exception:
        pass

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

            # Crystal box options
            boxf = ttk.LabelFrame(left, text="Crystal box (mm)")
            boxf.pack(fill=tk.X, pady=(0, 10))

            self.show_box_var = tk.BooleanVar(value=True)
            ttk.Checkbutton(boxf, text="Show crystal box wireframe", variable=self.show_box_var).grid(
                row=0, column=0, columnspan=4, sticky="w", padx=6, pady=(6, 2)
            )

            self.circle_on_box_var = tk.BooleanVar(value=True)
            ttk.Checkbutton(boxf, text="Circle points on box surface", variable=self.circle_on_box_var).grid(
                row=1, column=0, columnspan=4, sticky="w", padx=6, pady=2
            )

            ttk.Label(boxf, text="Size dx,dy,dz:").grid(row=2, column=0, sticky="w", padx=6, pady=2)
            self.box_dx_var = tk.StringVar(value="5")
            self.box_dy_var = tk.StringVar(value="5")
            self.box_dz_var = tk.StringVar(value="5")
            ttk.Entry(boxf, textvariable=self.box_dx_var, width=7).grid(row=2, column=1, sticky="w", padx=(2, 6), pady=2)
            ttk.Entry(boxf, textvariable=self.box_dy_var, width=7).grid(row=2, column=2, sticky="w", padx=(2, 6), pady=2)
            ttk.Entry(boxf, textvariable=self.box_dz_var, width=7).grid(row=2, column=3, sticky="w", padx=(2, 6), pady=2)

            ttk.Label(boxf, text="Center cx,cy,cz:").grid(row=3, column=0, sticky="w", padx=6, pady=2)
            self.box_cx_var = tk.StringVar(value="0")
            self.box_cy_var = tk.StringVar(value="0")
            self.box_cz_var = tk.StringVar(value="0")
            ttk.Entry(boxf, textvariable=self.box_cx_var, width=7).grid(row=3, column=1, sticky="w", padx=(2, 6), pady=2)
            ttk.Entry(boxf, textvariable=self.box_cy_var, width=7).grid(row=3, column=2, sticky="w", padx=(2, 6), pady=2)
            ttk.Entry(boxf, textvariable=self.box_cz_var, width=7).grid(row=3, column=3, sticky="w", padx=(2, 6), pady=2)

            ttk.Label(boxf, text="Surface tol:").grid(row=4, column=0, sticky="w", padx=6, pady=(2, 6))
            self.box_tol_var = tk.StringVar(value="1e-3")
            ttk.Entry(boxf, textvariable=self.box_tol_var, width=10).grid(row=4, column=1, sticky="w", padx=(2, 6), pady=(2, 6))
            ttk.Label(boxf, text="(mm)").grid(row=4, column=2, sticky="w", padx=(0, 6), pady=(2, 6))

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

            # Poll for SIGINT so Ctrl+C works even inside Tk mainloop.
            self.after(100, self._poll_sigint)

        def set_status(self, msg: str) -> None:
            self.status.configure(text=msg)
            self.update_idletasks()

        def _poll_sigint(self) -> None:
            if _SIGINT_REQUESTED["flag"]:
                try:
                    self.quit()
                    self.destroy()
                except Exception:
                    pass
                return
            self.after(100, self._poll_sigint)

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

            dx = _float_or_none(self.box_dx_var.get()) or 5.0
            dy = _float_or_none(self.box_dy_var.get()) or 5.0
            dz = _float_or_none(self.box_dz_var.get()) or 5.0
            cx = _float_or_none(self.box_cx_var.get()) or 0.0
            cy = _float_or_none(self.box_cy_var.get()) or 0.0
            cz = _float_or_none(self.box_cz_var.get()) or 0.0
            tol = _float_or_none(self.box_tol_var.get())
            if tol is None:
                tol = 1e-3
            box = Box3D(dx_mm=dx, dy_mm=dy, dz_mm=dz, cx_mm=cx, cy_mm=cy, cz_mm=cz)
            # World box: fixed for now (1cm x 1cm x 1cm), centered on crystal.
            world = Box3D(dx_mm=10.0, dy_mm=10.0, dz_mm=10.0, cx_mm=cx, cy_mm=cy, cz_mm=cz)

            self.fig = plot_trajectory(
                self.rows,
                view=view,
                color_by=self.color_var.get().strip().lower(),
                show_points=bool(self.points_var.get()),
                annotate_steps=bool(self.annot_var.get()),
                title="Geant4 Track Viewer",
                crystal_box=box,
                show_crystal_box=bool(self.show_box_var.get()),
                circle_on_box=bool(self.circle_on_box_var.get()),
                surface_tol_mm=tol,
                world_box=world,
                crop_to_world=True,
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
                dx = _float_or_none(self.box_dx_var.get()) or 5.0
                dy = _float_or_none(self.box_dy_var.get()) or 5.0
                dz = _float_or_none(self.box_dz_var.get()) or 5.0
                cx = _float_or_none(self.box_cx_var.get()) or 0.0
                cy = _float_or_none(self.box_cy_var.get()) or 0.0
                cz = _float_or_none(self.box_cz_var.get()) or 0.0
                tol = _float_or_none(self.box_tol_var.get())
                if tol is None:
                    tol = 1e-3
                box = Box3D(dx_mm=dx, dy_mm=dy, dz_mm=dz, cx_mm=cx, cy_mm=cy, cz_mm=cz)
                world = Box3D(dx_mm=20.0, dy_mm=20.0, dz_mm=20.0, cx_mm=cx, cy_mm=cy, cz_mm=cz)
                # Re-render with current options to ensure consistent export.
                fig = plot_trajectory(
                    self.rows,
                    view=self.view_var.get().strip().lower(),
                    color_by=self.color_var.get().strip().lower(),
                    show_points=bool(self.points_var.get()),
                    annotate_steps=bool(self.annot_var.get()),
                    title="Geant4 Track Viewer",
                    crystal_box=box,
                    show_crystal_box=bool(self.show_box_var.get()),
                    circle_on_box=bool(self.circle_on_box_var.get()),
                    surface_tol_mm=tol,
                    world_box=world,
                    crop_to_world=True,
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
    p.add_argument("--no-box", action="store_true", help="Do not draw the crystal box wireframe/outline.")
    p.add_argument("--no-circle-on-box", action="store_true", help="Do not circle points on the box surface.")
    p.add_argument("--box-dx", type=float, default=5.0, help="Crystal box size dx in mm (default 5).")
    p.add_argument("--box-dy", type=float, default=5.0, help="Crystal box size dy in mm (default 5).")
    p.add_argument("--box-dz", type=float, default=5.0, help="Crystal box size dz in mm (default 5).")
    p.add_argument("--box-cx", type=float, default=0.0, help="Crystal box center cx in mm (default 0).")
    p.add_argument("--box-cy", type=float, default=0.0, help="Crystal box center cy in mm (default 0).")
    p.add_argument("--box-cz", type=float, default=0.0, help="Crystal box center cz in mm (default 0).")
    p.add_argument("--surface-tol-mm", type=float, default=1e-3, help="Tolerance to consider a point on box surface (mm).")
    p.add_argument("--world-dx", type=float, default=20.0, help="World box size dx in mm (default 20).")
    p.add_argument("--world-dy", type=float, default=20.0, help="World box size dy in mm (default 20).")
    p.add_argument("--world-dz", type=float, default=20.0, help="World box size dz in mm (default 20).")
    p.add_argument("--no-crop-to-world", action="store_true", help="Do not crop trajectories to the world box.")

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



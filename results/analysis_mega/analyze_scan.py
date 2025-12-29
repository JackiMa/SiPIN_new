#!/usr/bin/env python3
"""
Comprehensive analysis of RTA parameter scan results
Generates multiple plots for visualization
"""

import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
import matplotlib.colors as mcolors
from matplotlib.gridspec import GridSpec
import os
from pathlib import Path

# ============================================================================
# Configuration
# ============================================================================

plt.rcParams.update({
    'font.size': 11,
    'axes.titlesize': 12,
    'axes.labelsize': 11,
    'xtick.labelsize': 10,
    'ytick.labelsize': 10,
    'legend.fontsize': 9,
    'figure.titlesize': 14,
    'figure.dpi': 150,
    'savefig.dpi': 150,
    'savefig.bbox': 'tight',
})

# Color palettes
COLORS = {
    'S3590-09': '#2E86AB',  # Blue
    'S3590-08': '#E94F37',  # Red
    'air': '#3A86FF',       # Light blue
    'grease': '#8338EC',    # Purple
}

OUTPUT_DIR = Path(__file__).parent / "figures"
OUTPUT_DIR.mkdir(exist_ok=True)

# ============================================================================
# Load Data
# ============================================================================

def load_data():
    """Load and preprocess the scan data"""
    csv_path = Path(__file__).parent / "scan_mega_20251229_104201_sorted.csv"
    df = pd.read_csv(csv_path)
    
    # Filter only successful runs
    df = df[df['status'] == 'ok'].copy()
    
    # Create combined labels
    df['config'] = df['model_name'] + ' + ' + df['gap_name']
    
    # Calculate derived quantities
    df['iqe_loss_pct'] = df['iqe_loss'] / df['total_generated'] * 100
    df['ptfe_loss_pct'] = df['ptfe_absorbed'] / df['total_generated'] * 100
    df['crystal_loss_pct'] = df['crystal_absorbed'] / df['total_generated'] * 100
    
    print(f"Loaded {len(df)} successful runs")
    print(f"Models: {df['model_name'].unique()}")
    print(f"Gaps: {df['gap_name'].unique()}")
    print(f"p range: {df['p'].unique()}")
    print(f"q range: {df['q'].unique()}")
    print(f"sigma range: {df['sigma'].unique()}")
    
    return df

# ============================================================================
# Plot Functions
# ============================================================================

def plot_overall_summary(df):
    """Overall summary statistics"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # 1. LCE distribution by config
    ax = axes[0, 0]
    configs = df['config'].unique()
    data = [df[df['config'] == c]['lce'] for c in configs]
    bp = ax.boxplot(data, labels=configs, patch_artist=True)
    colors = ['#2E86AB', '#3A86FF', '#E94F37', '#FF6B6B']
    for patch, color in zip(bp['boxes'], colors):
        patch.set_facecolor(color)
        patch.set_alpha(0.7)
    ax.set_ylabel('Light Collection Efficiency (%)')
    ax.set_title('LCE Distribution by Configuration')
    ax.grid(True, alpha=0.3)
    
    # 2. LCE vs p=t (averaged over other params)
    ax = axes[0, 1]
    for config in df['config'].unique():
        subset = df[df['config'] == config]
        means = subset.groupby('p')['lce'].mean()
        stds = subset.groupby('p')['lce'].std()
        ax.errorbar(means.index, means.values, yerr=stds.values, 
                   label=config, marker='o', capsize=3, linewidth=2)
    ax.set_xlabel('p = t (Contact Ratio)')
    ax.set_ylabel('LCE (%)')
    ax.set_title('LCE vs Contact Ratio (mean ± std)')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 3. IQE Loss comparison
    ax = axes[1, 0]
    for config in df['config'].unique():
        subset = df[df['config'] == config]
        means = subset.groupby('p')['iqe_loss_pct'].mean()
        ax.plot(means.index, means.values, label=config, marker='s', linewidth=2)
    ax.set_xlabel('p = t (Contact Ratio)')
    ax.set_ylabel('IQE Loss (%)')
    ax.set_title('IQE Loss vs Contact Ratio')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 4. PTFE absorption
    ax = axes[1, 1]
    for config in df['config'].unique():
        subset = df[df['config'] == config]
        means = subset.groupby('p')['ptfe_loss_pct'].mean()
        ax.plot(means.index, means.values, label=config, marker='^', linewidth=2)
    ax.set_xlabel('p = t (Contact Ratio)')
    ax.set_ylabel('PTFE Absorption (%)')
    ax.set_title('PTFE Absorption vs Contact Ratio')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    plt.suptitle('Overall Scan Summary', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '01_overall_summary.png')
    plt.close()
    print("Saved: 01_overall_summary.png")

def plot_q_effect(df):
    """Effect of bottom contact ratio q (S3590-09 only)"""
    df_09 = df[df['model_name'] == 'S3590-09'].copy()
    
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # 1. LCE vs q for different p values (air)
    ax = axes[0, 0]
    df_air = df_09[df_09['gap_name'] == 'air']
    for p_val in [0.2, 0.5, 0.8, 1.0]:
        subset = df_air[df_air['p'] == p_val]
        means = subset.groupby('q')['lce'].mean()
        ax.plot(means.index, means.values, label=f'p=t={p_val}', marker='o', linewidth=2)
    ax.set_xlabel('q (Bottom Contact Ratio)')
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-09 + Air: LCE vs q')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 2. LCE vs q for different p values (grease)
    ax = axes[0, 1]
    df_grease = df_09[df_09['gap_name'] == 'grease']
    for p_val in [0.2, 0.5, 0.8, 1.0]:
        subset = df_grease[df_grease['p'] == p_val]
        means = subset.groupby('q')['lce'].mean()
        ax.plot(means.index, means.values, label=f'p=t={p_val}', marker='o', linewidth=2)
    ax.set_xlabel('q (Bottom Contact Ratio)')
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-09 + Grease: LCE vs q')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 3. Heatmap: LCE vs (p, q) for air, sigma=0.1
    ax = axes[1, 0]
    df_sub = df_air[(df_air['sigma'] == 0.1)]
    pivot = df_sub.pivot_table(values='lce', index='q', columns='p', aggfunc='mean')
    im = ax.imshow(pivot.values, aspect='auto', origin='lower', cmap='viridis',
                   extent=[pivot.columns.min()-0.05, pivot.columns.max()+0.05,
                          pivot.index.min()-0.05, pivot.index.max()+0.05])
    ax.set_xlabel('p = t')
    ax.set_ylabel('q')
    ax.set_title('S3590-09 + Air: LCE Heatmap (σ=0.1)')
    plt.colorbar(im, ax=ax, label='LCE (%)')
    
    # 4. Heatmap: LCE vs (p, q) for grease, sigma=0.1
    ax = axes[1, 1]
    df_sub = df_grease[(df_grease['sigma'] == 0.1)]
    pivot = df_sub.pivot_table(values='lce', index='q', columns='p', aggfunc='mean')
    im = ax.imshow(pivot.values, aspect='auto', origin='lower', cmap='viridis',
                   extent=[pivot.columns.min()-0.05, pivot.columns.max()+0.05,
                          pivot.index.min()-0.05, pivot.index.max()+0.05])
    ax.set_xlabel('p = t')
    ax.set_ylabel('q')
    ax.set_title('S3590-09 + Grease: LCE Heatmap (σ=0.1)')
    plt.colorbar(im, ax=ax, label='LCE (%)')
    
    plt.suptitle('Effect of Bottom Contact Ratio (q) - S3590-09 Only', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '02_q_effect.png')
    plt.close()
    print("Saved: 02_q_effect.png")

def plot_sigma_effect(df):
    """Effect of surface roughness sigma"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    configs = [
        ('S3590-09', 'air'),
        ('S3590-09', 'grease'),
        ('S3590-08', 'air'),
        ('S3590-08', 'grease'),
    ]
    
    for idx, (model, gap) in enumerate(configs):
        ax = axes[idx // 2, idx % 2]
        subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
        
        for p_val in [0.2, 0.5, 0.8, 1.0]:
            sub2 = subset[(subset['p'] == p_val) & (subset['q'] == 0.0)]
            if len(sub2) > 0:
                means = sub2.groupby('sigma')['lce'].mean()
                ax.plot(means.index, means.values, label=f'p=t={p_val}', marker='o', linewidth=2)
        
        ax.set_xlabel('σ (Surface Roughness, rad)')
        ax.set_ylabel('LCE (%)')
        ax.set_title(f'{model} + {gap}')
        ax.legend()
        ax.grid(True, alpha=0.3)
    
    plt.suptitle('Effect of Surface Roughness (σ_alpha) at q=0', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '03_sigma_effect.png')
    plt.close()
    print("Saved: 03_sigma_effect.png")

def plot_model_comparison(df):
    """Direct comparison between S3590-09 and S3590-08"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # 1. LCE difference (09 - 08) for air
    ax = axes[0, 0]
    df_09_air = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & (df['q'] == 0)].copy()
    df_08_air = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'air')].copy()
    
    # Group by p, sigma to get mean LCE
    df_09_agg = df_09_air.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    df_08_agg = df_08_air.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    
    merged = df_09_agg.merge(df_08_agg, on=['p', 'sigma'], suffixes=('_09', '_08'))
    merged['lce_diff'] = merged['lce_09'] - merged['lce_08']
    
    for sigma in [0.01, 0.1, 0.3]:
        sub = merged[merged['sigma'] == sigma]
        ax.plot(sub['p'], sub['lce_diff'], label=f'σ={sigma}', marker='o', linewidth=2)
    
    ax.axhline(y=0, color='gray', linestyle='--', alpha=0.5)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE Difference (S3590-09 − S3590-08) (%)')
    ax.set_title('Air Coupling: Model Difference')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 2. LCE difference for grease
    ax = axes[0, 1]
    df_09_grease = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'grease') & (df['q'] == 0)].copy()
    df_08_grease = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'grease')].copy()
    
    df_09_agg = df_09_grease.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    df_08_agg = df_08_grease.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    
    merged = df_09_agg.merge(df_08_agg, on=['p', 'sigma'], suffixes=('_09', '_08'))
    merged['lce_diff'] = merged['lce_09'] - merged['lce_08']
    
    for sigma in [0.01, 0.1, 0.3]:
        sub = merged[merged['sigma'] == sigma]
        ax.plot(sub['p'], sub['lce_diff'], label=f'σ={sigma}', marker='o', linewidth=2)
    
    ax.axhline(y=0, color='gray', linestyle='--', alpha=0.5)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE Difference (S3590-09 − S3590-08) (%)')
    ax.set_title('Grease Coupling: Model Difference')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 3. IQE Loss comparison
    ax = axes[1, 0]
    for (model, gap) in [('S3590-09', 'air'), ('S3590-08', 'air')]:
        subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
        if model == 'S3590-09':
            subset = subset[subset['q'] == 0]
        means = subset.groupby('p')['iqe_loss_pct'].mean()
        ax.plot(means.index, means.values, label=f'{model}', marker='o', linewidth=2)
    ax.set_xlabel('p = t')
    ax.set_ylabel('IQE + Epoxy Loss (%)')
    ax.set_title('Air Coupling: IQE/Epoxy Loss Comparison')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 4. IQE Loss for grease
    ax = axes[1, 1]
    for (model, gap) in [('S3590-09', 'grease'), ('S3590-08', 'grease')]:
        subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
        if model == 'S3590-09':
            subset = subset[subset['q'] == 0]
        means = subset.groupby('p')['iqe_loss_pct'].mean()
        ax.plot(means.index, means.values, label=f'{model}', marker='o', linewidth=2)
    ax.set_xlabel('p = t')
    ax.set_ylabel('IQE + Epoxy Loss (%)')
    ax.set_title('Grease Coupling: IQE/Epoxy Loss Comparison')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    plt.suptitle('S3590-09 vs S3590-08 Comparison', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '04_model_comparison.png')
    plt.close()
    print("Saved: 04_model_comparison.png")

def plot_air_vs_grease(df):
    """Comparison between air and grease coupling"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # 1. S3590-09: Air vs Grease
    ax = axes[0, 0]
    for gap in ['air', 'grease']:
        subset = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == gap) & (df['q'] == 0)]
        means = subset.groupby('p')['lce'].mean()
        ax.plot(means.index, means.values, label=gap.capitalize(), marker='o', linewidth=2)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-09: Air vs Grease (q=0)')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 2. S3590-08: Air vs Grease
    ax = axes[0, 1]
    for gap in ['air', 'grease']:
        subset = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == gap)]
        means = subset.groupby('p')['lce'].mean()
        ax.plot(means.index, means.values, label=gap.capitalize(), marker='o', linewidth=2)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-08: Air vs Grease')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 3. LCE gain from grease (S3590-09)
    ax = axes[1, 0]
    df_09_air = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & (df['q'] == 0)]
    df_09_grease = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'grease') & (df['q'] == 0)]
    
    df_air_agg = df_09_air.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    df_grease_agg = df_09_grease.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    
    merged = df_air_agg.merge(df_grease_agg, on=['p', 'sigma'], suffixes=('_air', '_grease'))
    merged['lce_gain'] = merged['lce_grease'] - merged['lce_air']
    
    for sigma in [0.01, 0.1, 0.3]:
        sub = merged[merged['sigma'] == sigma]
        ax.plot(sub['p'], sub['lce_gain'], label=f'σ={sigma}', marker='o', linewidth=2)
    ax.axhline(y=0, color='gray', linestyle='--', alpha=0.5)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE Gain from Grease (%)')
    ax.set_title('S3590-09: Grease Benefit (q=0)')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # 4. LCE gain from grease (S3590-08)
    ax = axes[1, 1]
    df_08_air = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'air')]
    df_08_grease = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'grease')]
    
    df_air_agg = df_08_air.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    df_grease_agg = df_08_grease.groupby(['p', 'sigma'])['lce'].mean().reset_index()
    
    merged = df_air_agg.merge(df_grease_agg, on=['p', 'sigma'], suffixes=('_air', '_grease'))
    merged['lce_gain'] = merged['lce_grease'] - merged['lce_air']
    
    for sigma in [0.01, 0.1, 0.3]:
        sub = merged[merged['sigma'] == sigma]
        ax.plot(sub['p'], sub['lce_gain'], label=f'σ={sigma}', marker='o', linewidth=2)
    ax.axhline(y=0, color='gray', linestyle='--', alpha=0.5)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE Gain from Grease (%)')
    ax.set_title('S3590-08: Grease Benefit')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    plt.suptitle('Air vs Grease Coupling Comparison', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '05_air_vs_grease.png')
    plt.close()
    print("Saved: 05_air_vs_grease.png")

def plot_detailed_heatmaps(df):
    """Detailed heatmaps for each configuration"""
    
    # S3590-09 heatmaps
    for gap in ['air', 'grease']:
        fig, axes = plt.subplots(2, 3, figsize=(16, 10))
        
        df_sub = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == gap)]
        q_values = sorted(df_sub['q'].unique())[:6]  # Take first 6 q values
        
        for idx, q_val in enumerate(q_values):
            ax = axes[idx // 3, idx % 3]
            subset = df_sub[(df_sub['q'] == q_val) & (df_sub['sigma'] == 0.1)]
            
            if len(subset) > 0:
                pivot = subset.pivot_table(values='lce', index='sigma', columns='p', aggfunc='mean')
                # Use p values directly for heatmap
                pivot = df_sub[(df_sub['q'] == q_val)].pivot_table(
                    values='lce', index='sigma', columns='p', aggfunc='mean')
                
                im = ax.imshow(pivot.values, aspect='auto', origin='lower', cmap='viridis',
                              vmin=30, vmax=90)
                ax.set_xticks(range(len(pivot.columns)))
                ax.set_xticklabels([f'{x:.1f}' for x in pivot.columns], rotation=45)
                ax.set_yticks(range(len(pivot.index)))
                ax.set_yticklabels([f'{y:.2f}' for y in pivot.index])
                ax.set_xlabel('p = t')
                ax.set_ylabel('σ (rad)')
                ax.set_title(f'q = {q_val}')
                plt.colorbar(im, ax=ax, label='LCE (%)')
        
        plt.suptitle(f'S3590-09 + {gap.capitalize()}: LCE Heatmaps', fontsize=14, fontweight='bold')
        plt.tight_layout()
        plt.savefig(OUTPUT_DIR / f'06_heatmap_s3590-09_{gap}.png')
        plt.close()
        print(f"Saved: 06_heatmap_s3590-09_{gap}.png")
    
    # S3590-08 heatmaps
    for gap in ['air', 'grease']:
        fig, ax = plt.subplots(figsize=(10, 8))
        
        df_sub = df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == gap)]
        pivot = df_sub.pivot_table(values='lce', index='sigma', columns='p', aggfunc='mean')
        
        im = ax.imshow(pivot.values, aspect='auto', origin='lower', cmap='viridis',
                      vmin=30, vmax=90)
        ax.set_xticks(range(len(pivot.columns)))
        ax.set_xticklabels([f'{x:.1f}' for x in pivot.columns], rotation=45)
        ax.set_yticks(range(len(pivot.index)))
        ax.set_yticklabels([f'{y:.2f}' for y in pivot.index])
        ax.set_xlabel('p = t')
        ax.set_ylabel('σ (rad)')
        plt.colorbar(im, ax=ax, label='LCE (%)')
        
        plt.title(f'S3590-08 + {gap.capitalize()}: LCE Heatmap', fontsize=14, fontweight='bold')
        plt.tight_layout()
        plt.savefig(OUTPUT_DIR / f'07_heatmap_s3590-08_{gap}.png')
        plt.close()
        print(f"Saved: 07_heatmap_s3590-08_{gap}.png")

def plot_loss_breakdown(df):
    """Breakdown of photon loss mechanisms"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    configs = [
        ('S3590-09', 'air'),
        ('S3590-09', 'grease'),
        ('S3590-08', 'air'),
        ('S3590-08', 'grease'),
    ]
    
    for idx, (model, gap) in enumerate(configs):
        ax = axes[idx // 2, idx % 2]
        subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
        if model == 'S3590-09':
            subset = subset[subset['q'] == 0]
        
        # Group by p
        grouped = subset.groupby('p').agg({
            'lce': 'mean',
            'iqe_loss_pct': 'mean',
            'ptfe_loss_pct': 'mean',
            'crystal_loss_pct': 'mean',
        }).reset_index()
        
        # Stacked bar chart
        width = 0.06
        x = grouped['p']
        
        ax.bar(x, grouped['lce'], width, label='Detected', color='#2ecc71')
        bottom = grouped['lce'].values
        ax.bar(x, grouped['iqe_loss_pct'], width, bottom=bottom, label='IQE/Epoxy Loss', color='#e74c3c')
        bottom += grouped['iqe_loss_pct'].values
        ax.bar(x, grouped['ptfe_loss_pct'], width, bottom=bottom, label='PTFE Absorbed', color='#3498db')
        bottom += grouped['ptfe_loss_pct'].values
        ax.bar(x, grouped['crystal_loss_pct'], width, bottom=bottom, label='Crystal Absorbed', color='#9b59b6')
        
        ax.set_xlabel('p = t')
        ax.set_ylabel('Fraction (%)')
        ax.set_title(f'{model} + {gap}')
        ax.legend(loc='lower left', fontsize=8)
        ax.set_ylim(0, 105)
        ax.grid(True, alpha=0.3, axis='y')
    
    plt.suptitle('Photon Loss Breakdown', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '08_loss_breakdown.png')
    plt.close()
    print("Saved: 08_loss_breakdown.png")

def plot_optimal_parameters(df):
    """Find and visualize optimal parameters"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # Find best LCE for each configuration
    results = []
    for model in df['model_name'].unique():
        for gap in df['gap_name'].unique():
            subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
            if len(subset) == 0:
                continue
            best = subset.loc[subset['lce'].idxmax()]
            results.append({
                'model': model,
                'gap': gap,
                'best_lce': best['lce'],
                'best_p': best['p'],
                'best_q': best['q'],
                'best_sigma': best['sigma'],
            })
    
    results_df = pd.DataFrame(results)
    
    # 1. Best LCE bar chart
    ax = axes[0, 0]
    configs = [f"{r['model']}\n{r['gap']}" for _, r in results_df.iterrows()]
    ax.bar(configs, results_df['best_lce'], color=['#2E86AB', '#3A86FF', '#E94F37', '#FF6B6B'])
    ax.set_ylabel('Best LCE (%)')
    ax.set_title('Maximum Achievable LCE')
    for i, v in enumerate(results_df['best_lce']):
        ax.text(i, v + 0.5, f'{v:.1f}%', ha='center', fontsize=10)
    ax.set_ylim(0, 100)
    ax.grid(True, alpha=0.3, axis='y')
    
    # 2. Optimal p value
    ax = axes[0, 1]
    ax.bar(configs, results_df['best_p'], color=['#2E86AB', '#3A86FF', '#E94F37', '#FF6B6B'])
    ax.set_ylabel('Optimal p = t')
    ax.set_title('Optimal Contact Ratio')
    ax.set_ylim(0, 1.1)
    ax.grid(True, alpha=0.3, axis='y')
    
    # 3. S3590-09: LCE surface plot (p vs q)
    ax = axes[1, 0]
    df_09_air = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & (df['sigma'] == 0.1)]
    pivot = df_09_air.pivot_table(values='lce', index='q', columns='p', aggfunc='mean')
    
    im = ax.contourf(pivot.columns, pivot.index, pivot.values, levels=20, cmap='viridis')
    ax.set_xlabel('p = t')
    ax.set_ylabel('q')
    ax.set_title('S3590-09 + Air: LCE Contour (σ=0.1)')
    plt.colorbar(im, ax=ax, label='LCE (%)')
    
    # Mark optimal point
    best_09_air = results_df[(results_df['model'] == 'S3590-09') & (results_df['gap'] == 'air')]
    if len(best_09_air) > 0:
        ax.scatter(best_09_air['best_p'].values[0], best_09_air['best_q'].values[0], 
                  color='red', s=100, marker='*', edgecolors='white', linewidths=2,
                  label=f"Best: {best_09_air['best_lce'].values[0]:.1f}%")
        ax.legend()
    
    # 4. Summary table
    ax = axes[1, 1]
    ax.axis('off')
    table_data = []
    for _, r in results_df.iterrows():
        table_data.append([
            f"{r['model']} + {r['gap']}",
            f"{r['best_lce']:.1f}%",
            f"p=t={r['best_p']:.1f}",
            f"q={r['best_q']:.1f}",
            f"σ={r['best_sigma']:.2f}"
        ])
    
    table = ax.table(
        cellText=table_data,
        colLabels=['Configuration', 'Best LCE', 'Optimal p=t', 'Optimal q', 'Optimal σ'],
        loc='center',
        cellLoc='center',
    )
    table.auto_set_font_size(False)
    table.set_fontsize(11)
    table.scale(1.2, 1.8)
    ax.set_title('Optimal Parameters Summary', fontsize=12, fontweight='bold', pad=20)
    
    plt.suptitle('Optimal Parameter Analysis', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '09_optimal_parameters.png')
    plt.close()
    print("Saved: 09_optimal_parameters.png")

def plot_3d_surface(df):
    """3D surface plot of LCE"""
    from mpl_toolkits.mplot3d import Axes3D
    
    fig = plt.figure(figsize=(16, 6))
    
    # S3590-09 + air
    ax1 = fig.add_subplot(121, projection='3d')
    df_sub = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & (df['sigma'] == 0.1)]
    pivot = df_sub.pivot_table(values='lce', index='q', columns='p', aggfunc='mean')
    X, Y = np.meshgrid(pivot.columns, pivot.index)
    Z = pivot.values
    
    surf = ax1.plot_surface(X, Y, Z, cmap='viridis', alpha=0.8)
    ax1.set_xlabel('p = t')
    ax1.set_ylabel('q')
    ax1.set_zlabel('LCE (%)')
    ax1.set_title('S3590-09 + Air (σ=0.1)')
    ax1.view_init(elev=25, azim=45)
    
    # S3590-09 + grease
    ax2 = fig.add_subplot(122, projection='3d')
    df_sub = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'grease') & (df['sigma'] == 0.1)]
    pivot = df_sub.pivot_table(values='lce', index='q', columns='p', aggfunc='mean')
    X, Y = np.meshgrid(pivot.columns, pivot.index)
    Z = pivot.values
    
    surf = ax2.plot_surface(X, Y, Z, cmap='viridis', alpha=0.8)
    ax2.set_xlabel('p = t')
    ax2.set_ylabel('q')
    ax2.set_zlabel('LCE (%)')
    ax2.set_title('S3590-09 + Grease (σ=0.1)')
    ax2.view_init(elev=25, azim=45)
    
    plt.suptitle('3D LCE Surface: Effect of Contact Ratios', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '10_3d_surface.png')
    plt.close()
    print("Saved: 10_3d_surface.png")

def generate_summary_report(df):
    """Generate a text summary report"""
    report = []
    report.append("=" * 70)
    report.append("RTA Parameter Scan Analysis Report")
    report.append("=" * 70)
    report.append("")
    
    # Overall statistics
    report.append("## Overall Statistics")
    report.append(f"Total successful runs: {len(df)}")
    report.append(f"LCE range: {df['lce'].min():.1f}% - {df['lce'].max():.1f}%")
    report.append(f"Mean LCE: {df['lce'].mean():.1f}%")
    report.append("")
    
    # Best configurations
    report.append("## Best Configurations")
    for model in df['model_name'].unique():
        for gap in df['gap_name'].unique():
            subset = df[(df['model_name'] == model) & (df['gap_name'] == gap)]
            if len(subset) == 0:
                continue
            best = subset.loc[subset['lce'].idxmax()]
            report.append(f"\n{model} + {gap}:")
            report.append(f"  Best LCE: {best['lce']:.2f}%")
            report.append(f"  At p=t={best['p']}, q={best['q']}, σ={best['sigma']}")
            report.append(f"  IQE Loss: {best['iqe_loss_pct']:.2f}%")
            report.append(f"  PTFE Absorbed: {best['ptfe_loss_pct']:.2f}%")
    
    report.append("")
    report.append("## Key Findings")
    
    # S3590-09 vs 08 comparison
    df_09 = df[df['model_name'] == 'S3590-09']
    df_08 = df[df['model_name'] == 'S3590-08']
    
    if len(df_09) > 0 and len(df_08) > 0:
        mean_diff = df_09['lce'].mean() - df_08['lce'].mean()
        report.append(f"1. S3590-09 achieves {mean_diff:.1f}% higher mean LCE than S3590-08")
        report.append(f"   (due to epoxy absorption in S3590-08)")
    
    # q effect
    if 'q' in df.columns:
        df_q0 = df[(df['model_name'] == 'S3590-09') & (df['q'] == 0)]
        df_q1 = df[(df['model_name'] == 'S3590-09') & (df['q'] == 1)]
        if len(df_q0) > 0 and len(df_q1) > 0:
            q_effect = df_q1['lce'].mean() - df_q0['lce'].mean()
            report.append(f"2. Bottom contact (q=1) increases LCE by ~{q_effect:.1f}% for S3590-09")
    
    # Grease effect
    df_air = df[df['gap_name'] == 'air']
    df_grease = df[df['gap_name'] == 'grease']
    if len(df_air) > 0 and len(df_grease) > 0:
        grease_effect = df_grease['lce'].mean() - df_air['lce'].mean()
        report.append(f"3. Grease coupling increases mean LCE by ~{grease_effect:.1f}%")
    
    report.append("")
    report.append("=" * 70)
    
    report_text = "\n".join(report)
    
    with open(OUTPUT_DIR / "analysis_report.txt", "w") as f:
        f.write(report_text)
    
    print(report_text)
    print("\nSaved: analysis_report.txt")

# ============================================================================
# Main
# ============================================================================

def main():
    print("Loading data...")
    df = load_data()
    print()
    
    print("Generating plots...")
    plot_overall_summary(df)
    plot_q_effect(df)
    plot_sigma_effect(df)
    plot_model_comparison(df)
    plot_air_vs_grease(df)
    plot_detailed_heatmaps(df)
    plot_loss_breakdown(df)
    plot_optimal_parameters(df)
    plot_3d_surface(df)
    
    print()
    generate_summary_report(df)
    
    print(f"\n✅ All plots saved to: {OUTPUT_DIR}")

if __name__ == "__main__":
    main()


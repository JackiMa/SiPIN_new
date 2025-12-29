#!/usr/bin/env python3
"""
Additional analysis plots for RTA parameter scan
"""

import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.gridspec import GridSpec
from pathlib import Path

plt.rcParams.update({
    'font.size': 11,
    'axes.titlesize': 12,
    'axes.labelsize': 11,
    'figure.dpi': 150,
    'savefig.dpi': 150,
    'savefig.bbox': 'tight',
})

OUTPUT_DIR = Path(__file__).parent / "figures"

def load_data():
    csv_path = Path(__file__).parent / "scan_mega_20251229_104201_sorted.csv"
    df = pd.read_csv(csv_path)
    df = df[df['status'] == 'ok'].copy()
    df['config'] = df['model_name'] + ' + ' + df['gap_name']
    df['iqe_loss_pct'] = df['iqe_loss'] / df['total_generated'] * 100
    df['ptfe_loss_pct'] = df['ptfe_absorbed'] / df['total_generated'] * 100
    df['crystal_loss_pct'] = df['crystal_absorbed'] / df['total_generated'] * 100
    return df

def plot_p_sweep_by_q(df):
    """LCE vs p for each q value"""
    df_09_air = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & (df['sigma'] == 0.1)]
    
    fig, ax = plt.subplots(figsize=(12, 8))
    
    cmap = plt.cm.viridis
    q_values = sorted(df_09_air['q'].unique())
    
    for i, q in enumerate(q_values):
        color = cmap(i / len(q_values))
        subset = df_09_air[df_09_air['q'] == q]
        means = subset.groupby('p')['lce'].mean()
        ax.plot(means.index, means.values, label=f'q={q:.1f}', 
               marker='o', linewidth=2, color=color)
    
    ax.set_xlabel('p = t (Side/Top Contact Ratio)', fontsize=12)
    ax.set_ylabel('Light Collection Efficiency (%)', fontsize=12)
    ax.set_title('S3590-09 + Air: LCE vs Contact Ratio (σ=0.1)', fontsize=14, fontweight='bold')
    ax.legend(title='Bottom Contact (q)', bbox_to_anchor=(1.02, 1), loc='upper left')
    ax.grid(True, alpha=0.3)
    ax.set_xlim(0, 1.05)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '11_p_sweep_by_q.png')
    plt.close()
    print("Saved: 11_p_sweep_by_q.png")

def plot_violin_distributions(df):
    """Violin plots of LCE distribution"""
    fig, axes = plt.subplots(1, 2, figsize=(14, 6))
    
    # By model
    ax = axes[0]
    data_09 = df[df['model_name'] == 'S3590-09']['lce']
    data_08 = df[df['model_name'] == 'S3590-08']['lce']
    
    parts = ax.violinplot([data_09, data_08], positions=[1, 2], showmeans=True)
    for pc, color in zip(parts['bodies'], ['#2E86AB', '#E94F37']):
        pc.set_facecolor(color)
        pc.set_alpha(0.7)
    ax.set_xticks([1, 2])
    ax.set_xticklabels(['S3590-09', 'S3590-08'])
    ax.set_ylabel('LCE (%)')
    ax.set_title('LCE Distribution by SiPIN Model')
    ax.grid(True, alpha=0.3, axis='y')
    
    # By gap
    ax = axes[1]
    data_air = df[df['gap_name'] == 'air']['lce']
    data_grease = df[df['gap_name'] == 'grease']['lce']
    
    parts = ax.violinplot([data_air, data_grease], positions=[1, 2], showmeans=True)
    for pc, color in zip(parts['bodies'], ['#3A86FF', '#8338EC']):
        pc.set_facecolor(color)
        pc.set_alpha(0.7)
    ax.set_xticks([1, 2])
    ax.set_xticklabels(['Air', 'Grease'])
    ax.set_ylabel('LCE (%)')
    ax.set_title('LCE Distribution by Coupling Medium')
    ax.grid(True, alpha=0.3, axis='y')
    
    plt.suptitle('LCE Distribution Analysis', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '12_violin_distributions.png')
    plt.close()
    print("Saved: 12_violin_distributions.png")

def plot_correlation_matrix(df):
    """Correlation between parameters and LCE"""
    fig, ax = plt.subplots(figsize=(10, 8))
    
    # Select numeric columns
    cols = ['p', 'q', 'sigma', 'lce', 'iqe_loss_pct', 'ptfe_loss_pct', 'crystal_loss_pct']
    df_sub = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air')][cols]
    
    corr = df_sub.corr()
    
    im = ax.imshow(corr, cmap='RdBu_r', vmin=-1, vmax=1)
    
    # Add labels
    ax.set_xticks(range(len(cols)))
    ax.set_xticklabels(['p=t', 'q', 'σ', 'LCE', 'IQE Loss', 'PTFE', 'Crystal'], rotation=45, ha='right')
    ax.set_yticks(range(len(cols)))
    ax.set_yticklabels(['p=t', 'q', 'σ', 'LCE', 'IQE Loss', 'PTFE', 'Crystal'])
    
    # Add correlation values
    for i in range(len(cols)):
        for j in range(len(cols)):
            val = corr.iloc[i, j]
            color = 'white' if abs(val) > 0.5 else 'black'
            ax.text(j, i, f'{val:.2f}', ha='center', va='center', color=color, fontsize=10)
    
    plt.colorbar(im, ax=ax, label='Correlation')
    ax.set_title('S3590-09 + Air: Parameter Correlations', fontsize=14, fontweight='bold')
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '13_correlation_matrix.png')
    plt.close()
    print("Saved: 13_correlation_matrix.png")

def plot_marginal_effects(df):
    """Marginal effect of each parameter"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    df_09_air = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air')]
    
    # Effect of p (marginal over q, sigma)
    ax = axes[0, 0]
    means = df_09_air.groupby('p')['lce'].agg(['mean', 'std']).reset_index()
    ax.errorbar(means['p'], means['mean'], yerr=means['std'], 
                marker='o', capsize=3, linewidth=2, color='#2E86AB')
    ax.fill_between(means['p'], means['mean'] - means['std'], 
                    means['mean'] + means['std'], alpha=0.2)
    ax.set_xlabel('p = t')
    ax.set_ylabel('LCE (%)')
    ax.set_title('Marginal Effect of p=t')
    ax.grid(True, alpha=0.3)
    
    # Effect of q
    ax = axes[0, 1]
    means = df_09_air.groupby('q')['lce'].agg(['mean', 'std']).reset_index()
    ax.errorbar(means['q'], means['mean'], yerr=means['std'], 
                marker='o', capsize=3, linewidth=2, color='#E94F37')
    ax.fill_between(means['q'], means['mean'] - means['std'], 
                    means['mean'] + means['std'], alpha=0.2, color='#E94F37')
    ax.set_xlabel('q (Bottom Contact)')
    ax.set_ylabel('LCE (%)')
    ax.set_title('Marginal Effect of q')
    ax.grid(True, alpha=0.3)
    
    # Effect of sigma
    ax = axes[1, 0]
    means = df_09_air.groupby('sigma')['lce'].agg(['mean', 'std']).reset_index()
    ax.errorbar(means['sigma'], means['mean'], yerr=means['std'], 
                marker='o', capsize=3, linewidth=2, color='#8338EC')
    ax.fill_between(means['sigma'], means['mean'] - means['std'], 
                    means['mean'] + means['std'], alpha=0.2, color='#8338EC')
    ax.set_xlabel('σ (Surface Roughness)')
    ax.set_ylabel('LCE (%)')
    ax.set_title('Marginal Effect of σ')
    ax.grid(True, alpha=0.3)
    
    # Combined effect size
    ax = axes[1, 1]
    
    # Calculate effect sizes
    lce_p_range = df_09_air.groupby('p')['lce'].mean().max() - df_09_air.groupby('p')['lce'].mean().min()
    lce_q_range = df_09_air.groupby('q')['lce'].mean().max() - df_09_air.groupby('q')['lce'].mean().min()
    lce_sigma_range = df_09_air.groupby('sigma')['lce'].mean().max() - df_09_air.groupby('sigma')['lce'].mean().min()
    
    params = ['p=t', 'q', 'σ']
    effects = [lce_p_range, lce_q_range, lce_sigma_range]
    colors = ['#2E86AB', '#E94F37', '#8338EC']
    
    bars = ax.bar(params, effects, color=colors)
    ax.set_ylabel('LCE Range (max - min) (%)')
    ax.set_title('Parameter Effect Size Comparison')
    ax.grid(True, alpha=0.3, axis='y')
    
    for bar, val in zip(bars, effects):
        ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.5, 
               f'{val:.1f}%', ha='center', fontsize=11)
    
    plt.suptitle('S3590-09 + Air: Marginal Parameter Effects', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '14_marginal_effects.png')
    plt.close()
    print("Saved: 14_marginal_effects.png")

def plot_practical_scenarios(df):
    """Practical application scenarios"""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # Scenario 1: Typical lab setup (polished crystal, moderate contact)
    ax = axes[0, 0]
    scenarios = [
        ('Ideal (q=1, σ=0)', df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & 
                                (df['q'] == 1.0) & (df['sigma'] == 0.0) & (df['p'] == 0.5)]),
        ('Typical Lab', df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & 
                          (df['q'] == 0.3) & (df['sigma'] == 0.1) & (df['p'] == 0.5)]),
        ('With Grease', df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'grease') & 
                          (df['q'] == 0.3) & (df['sigma'] == 0.1) & (df['p'] == 0.5)]),
        ('Poor Contact', df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air') & 
                           (df['q'] == 0.0) & (df['sigma'] == 0.3) & (df['p'] == 0.2)]),
    ]
    
    labels = [s[0] for s in scenarios]
    values = [s[1]['lce'].mean() if len(s[1]) > 0 else 0 for s in scenarios]
    colors = ['#2ecc71', '#3498db', '#9b59b6', '#e74c3c']
    
    bars = ax.bar(labels, values, color=colors)
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-09: Practical Scenarios (p=t=0.5)')
    ax.set_ylim(0, 100)
    ax.grid(True, alpha=0.3, axis='y')
    for bar, val in zip(bars, values):
        ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 1, 
               f'{val:.1f}%', ha='center', fontsize=10)
    
    # Scenario 2: S3590-08 scenarios
    ax = axes[0, 1]
    scenarios = [
        ('Best Case', df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'grease') & 
                        (df['sigma'] == 0.5) & (df['p'] == 0.3)]),
        ('Grease Medium', df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'grease') & 
                            (df['sigma'] == 0.1) & (df['p'] == 0.5)]),
        ('Air Medium', df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'air') & 
                         (df['sigma'] == 0.1) & (df['p'] == 0.5)]),
        ('Worst Case', df[(df['model_name'] == 'S3590-08') & (df['gap_name'] == 'air') & 
                         (df['sigma'] == 0.0) & (df['p'] == 1.0)]),
    ]
    
    labels = [s[0] for s in scenarios]
    values = [s[1]['lce'].mean() if len(s[1]) > 0 else 0 for s in scenarios]
    
    bars = ax.bar(labels, values, color=['#2ecc71', '#3498db', '#f39c12', '#e74c3c'])
    ax.set_ylabel('LCE (%)')
    ax.set_title('S3590-08: Practical Scenarios')
    ax.set_ylim(0, 100)
    ax.grid(True, alpha=0.3, axis='y')
    for bar, val in zip(bars, values):
        ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 1, 
               f'{val:.1f}%', ha='center', fontsize=10)
    
    # Sensitivity analysis: which parameter matters most?
    ax = axes[1, 0]
    
    # For S3590-09 + air
    df_sub = df[(df['model_name'] == 'S3590-09') & (df['gap_name'] == 'air')]
    
    # Partial dependence
    p_effect = df_sub.groupby('p')['lce'].mean()
    q_effect = df_sub.groupby('q')['lce'].mean()
    sigma_effect = df_sub.groupby('sigma')['lce'].mean()
    
    ax.plot(p_effect.index, p_effect.values - p_effect.mean(), 
            label='p=t', marker='o', linewidth=2)
    ax.plot(q_effect.index, q_effect.values - q_effect.mean(), 
            label='q', marker='s', linewidth=2)
    ax.plot(sigma_effect.index, sigma_effect.values - sigma_effect.mean(), 
            label='σ', marker='^', linewidth=2)
    
    ax.axhline(y=0, color='gray', linestyle='--', alpha=0.5)
    ax.set_xlabel('Parameter Value')
    ax.set_ylabel('LCE Deviation from Mean (%)')
    ax.set_title('S3590-09 + Air: Partial Dependence')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    # Model comparison summary
    ax = axes[1, 1]
    
    df_summary = df.groupby(['model_name', 'gap_name']).agg({
        'lce': ['mean', 'std', 'min', 'max'],
        'iqe_loss_pct': 'mean'
    }).reset_index()
    df_summary.columns = ['model', 'gap', 'lce_mean', 'lce_std', 'lce_min', 'lce_max', 'iqe_mean']
    
    x = np.arange(len(df_summary))
    width = 0.6
    
    bars = ax.bar(x, df_summary['lce_mean'], width, 
                  yerr=df_summary['lce_std'], capsize=5,
                  color=['#2E86AB', '#3A86FF', '#E94F37', '#FF6B6B'])
    
    labels = [f"{row['model']}\n{row['gap']}" for _, row in df_summary.iterrows()]
    ax.set_xticks(x)
    ax.set_xticklabels(labels)
    ax.set_ylabel('LCE (%)')
    ax.set_title('Configuration Comparison (mean ± std)')
    ax.grid(True, alpha=0.3, axis='y')
    
    plt.suptitle('Practical Application Analysis', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '15_practical_scenarios.png')
    plt.close()
    print("Saved: 15_practical_scenarios.png")

def plot_crystal_absorption_effect(df):
    """Effect of crystal absorption"""
    fig, ax = plt.subplots(figsize=(10, 6))
    
    # Group by absorption scale
    if 'absorption_scale' in df.columns:
        for config in df['config'].unique():
            subset = df[df['config'] == config]
            means = subset.groupby('absorption_scale')['lce'].mean()
            if len(means) > 1:
                ax.semilogx(means.index, means.values, label=config, marker='o', linewidth=2)
    
    ax.set_xlabel('Absorption Scale')
    ax.set_ylabel('LCE (%)')
    ax.set_title('Effect of Crystal Absorption')
    ax.legend()
    ax.grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig(OUTPUT_DIR / '16_crystal_absorption.png')
    plt.close()
    print("Saved: 16_crystal_absorption.png")

def main():
    print("Loading data...")
    df = load_data()
    print(f"Loaded {len(df)} runs")
    print()
    
    print("Generating additional plots...")
    plot_p_sweep_by_q(df)
    plot_violin_distributions(df)
    plot_correlation_matrix(df)
    plot_marginal_effects(df)
    plot_practical_scenarios(df)
    plot_crystal_absorption_effect(df)
    
    print(f"\n✅ Additional plots saved to: {OUTPUT_DIR}")

if __name__ == "__main__":
    main()


#!/usr/bin/env python3
"""Analisa as curvas de convergencia geradas por scripts/run_convergence.sh.

Uso:
    python3 scripts/analyze_convergence.py [DIR_CONVERGENCIA] [CSV_ANAND]

Gera em DIR_CONVERGENCIA:
    summary.csv      uma linha por instancia
    summary_by_size.csv  agregado por numero de jobs
    report.txt       resumo legivel com a leitura do PTL
    plots/*.png      makespan x PTL (por tamanho) e gap x PTL normalizado
"""
import csv
import math
import sys
from collections import defaultdict
from pathlib import Path

conv_dir = Path(sys.argv[1] if len(sys.argv) > 1 else "results/SMRDSDST/Convergence")
anand_csv = Path(sys.argv[2] if len(sys.argv) > 2 else "data/instances/ILS-BS/ResultsILS-BS.csv")
instances_dir = Path("data/instances/Instances")
THRESHOLDS = [0.05, 0.01, 0.001]  # distancia relativa ao makespan final


def read_anand(path):
    best = {}
    if path.exists():
        with path.open() as handle:
            reader = csv.reader(handle)
            next(reader, None)
            for row in reader:
                if len(row) >= 2:
                    try:
                        best[row[0].strip()] = float(row[1])
                    except ValueError:
                        pass
    return best


def read_config(path):
    config = {}
    if path.exists():
        for line in path.read_text().splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                config[key] = value
    return config


def percentile(values, fraction):
    values = sorted(values)
    if not values:
        return float("nan")
    position = fraction * (len(values) - 1)
    lower, upper = math.floor(position), math.ceil(position)
    weight = position - lower
    return values[lower] * (1 - weight) + values[upper] * weight


def mean(values):
    return sum(values) / len(values) if values else float("nan")


anand = read_anand(anand_csv)
config = read_config(conv_dir / "config.txt")
rows = []
curves = {}

for curve_file in sorted((conv_dir / "curves").glob("*.csv")):
    name = curve_file.stem
    with curve_file.open() as handle:
        points = [
            (float(r["time_ms"]), float(r["ptl"]), float(r["makespan"]))
            for r in csv.DictReader(handle)
        ]
    if len(points) < 2:
        continue
    # A ultima linha e o fim da execucao (nao e uma melhoria).
    end_time, end_ptl, final = points[-1]
    improvements = points[:-1]
    initial = improvements[0][2]
    last_time, last_ptl, _ = improvements[-1]
    instance_path = instances_dir / f"{name}.dat"
    jobs = int(instance_path.read_text().split()[0]) if instance_path.exists() else 0
    validation_file = conv_dir / "logs" / f"{name}.validation"
    validation = validation_file.read_text().strip() if validation_file.exists() else ""

    row = {
        "instance": name,
        "jobs": jobs,
        "ptl_executed": end_ptl,
        "time_ms": end_time,
        "ms_per_ptl": end_time / end_ptl if end_ptl > 0 else float("nan"),
        "initial_cmax": initial,
        "final_cmax": final,
        "last_improvement_ptl": last_ptl,
        "last_improvement_time_ms": last_time,
        "last_improvement_frac": last_ptl / end_ptl if end_ptl > 0 else float("nan"),
        "improvements": len(improvements),
        "validation": validation,
    }
    for threshold in THRESHOLDS:
        target = final * (1 + threshold)
        reached = next(p for p in improvements if p[2] <= target)
        row[f"ptl_within_{threshold:g}"] = reached[1]
        row[f"time_ms_within_{threshold:g}"] = reached[0]
    reference = anand.get(f"{name}.dat")
    row["anand_best"] = reference if reference is not None else ""
    row["gap_final_percent"] = (
        100 * (final - reference) / reference if reference else ""
    )
    # PTL em que o PT ficou tao bom quanto o melhor do Anand (se ficou)
    if reference:
        hit = next((p for p in improvements if p[2] <= reference), None)
        row["ptl_reach_anand"] = hit[1] if hit else ""
    else:
        row["ptl_reach_anand"] = ""
    rows.append(row)
    curves[name] = (jobs, improvements, end_ptl, reference)

if not rows:
    sys.exit(f"nenhuma curva em {conv_dir / 'curves'}")

fields = list(rows[0].keys())
with (conv_dir / "summary.csv").open("w", newline="") as handle:
    writer = csv.DictWriter(handle, fieldnames=fields)
    writer.writeheader()
    for row in sorted(rows, key=lambda r: (r["jobs"], r["instance"])):
        writer.writerow({k: (f"{v:.4f}" if isinstance(v, float) else v) for k, v in row.items()})

by_size = defaultdict(list)
for row in rows:
    by_size[row["jobs"]].append(row)

size_rows = []
for jobs in sorted(by_size):
    group = by_size[jobs]
    gaps = [r["gap_final_percent"] for r in group if r["gap_final_percent"] != ""]
    size_rows.append({
        "jobs": jobs,
        "instances": len(group),
        "ptl_executed_mean": mean([r["ptl_executed"] for r in group]),
        "ms_per_ptl_mean": mean([r["ms_per_ptl"] for r in group]),
        "last_improvement_ptl_mean": mean([r["last_improvement_ptl"] for r in group]),
        "last_improvement_ptl_max": max(r["last_improvement_ptl"] for r in group),
        "last_improvement_frac_mean": mean([r["last_improvement_frac"] for r in group]),
        "ptl_within_1pct_mean": mean([r["ptl_within_0.01"] for r in group]),
        "ptl_within_0.1pct_mean": mean([r["ptl_within_0.001"] for r in group]),
        "ptl_within_0.1pct_max": max(r["ptl_within_0.001"] for r in group),
        "gap_final_mean": mean(gaps) if gaps else float("nan"),
    })

with (conv_dir / "summary_by_size.csv").open("w", newline="") as handle:
    writer = csv.DictWriter(handle, fieldnames=list(size_rows[0].keys()))
    writer.writeheader()
    for row in size_rows:
        writer.writerow({k: (f"{v:.4f}" if isinstance(v, float) else v) for k, v in row.items()})

# Leitura do PTL
p90_within = percentile([r["ptl_within_0.001"] for r in rows], 0.9)
p90_last = percentile([r["last_improvement_ptl"] for r in rows], 0.9)
largest = max(by_size)
budget_largest = min(r["ptl_executed"] for r in by_size[largest])
late = [r for r in rows if r["last_improvement_frac"] >= 0.9]

lines = []
lines.append("Analise de convergencia do PT")
lines.append("=" * 60)
for key in ("date", "time_limit_s", "temp_min", "temp_max", "replicas", "mcl",
            "temp_distribution", "update_type", "neighbor_mode", "parallel_runs"):
    if key in config:
        lines.append(f"{key}={config[key]}")
lines.append(f"instancias={len(rows)}")
lines.append("")
budget_label = f"PTL em {config.get('time_limit_s', '?')}s"
lines.append(f"{'n':>4} {budget_label:>11} {'ms/PTL':>8} {'PTL ult.melh':>13} "
             f"{'%exec':>6} {'PTL 1%':>8} {'PTL 0,1%':>9} {'gap Anand':>10}")
for s in size_rows:
    lines.append(
        f"{s['jobs']:>4} {s['ptl_executed_mean']:>11.0f} {s['ms_per_ptl_mean']:>8.1f} "
        f"{s['last_improvement_ptl_mean']:>13.0f} {100*s['last_improvement_frac_mean']:>5.0f}% "
        f"{s['ptl_within_1pct_mean']:>8.0f} {s['ptl_within_0.1pct_mean']:>9.0f} "
        f"{s['gap_final_mean']:>9.2f}%"
    )
lines.append("")
lines.append("(PTL ult.melh = PTL da ultima melhoria; %exec = em que fracao do PTL "
             "executado ela ocorreu; PTL 1% / 0,1% = PTL em que a melhor solucao "
             "ficou a 1% / 0,1% do valor final)")
lines.append("")
lines.append(f"P90 do PTL para ficar a 0,1% do final: {p90_within:.0f}")
lines.append(f"P90 do PTL da ultima melhoria: {p90_last:.0f}")
lines.append(f"PTL que cabe no tempo nas instancias de {largest} jobs (min): {budget_largest:.0f}")
lines.append(f"Instancias ainda melhorando nos ultimos 10% da execucao: {len(late)}/{len(rows)}")
lines.append("")
if len(late) > len(rows) / 2:
    lines.append("Leitura: a maioria ainda melhora no fim -> o tempo/PTL e o gargalo; "
                 "um PTL que caiba no tempo das maiores instancias e o teto natural.")
else:
    lines.append("Leitura: a maioria estabiliza antes do fim -> PTL acima do P90 do "
                 "'PTL 0,1%' gasta tempo sem ganho relevante.")
# Perda de qualidade se o PT parasse num PTL fixo (vs. o valor final no tempo)
candidates = [150, 500, 1000, 2000, 3000, 4000, 5000, 6000]
lines.append("")
lines.append("% acima do makespan final se parasse no PTL indicado (media por tamanho):")
lines.append(f"{'n':>4} " + " ".join(f"{c:>7}" for c in candidates) + "   tempo(s) p/ cada PTL")
for jobs in sorted(by_size):
    losses = []
    for c in candidates:
        values = []
        for name, (j, points, end_ptl, _) in curves.items():
            if j != jobs or c > end_ptl:
                continue
            final = points[-1][2]
            best = min(p[2] for p in points if p[1] <= c)
            values.append(100 * (best - final) / final)
        losses.append(f"{mean(values):>6.2f}%" if values else f"{'-':>7}")
    ms = mean([r["ms_per_ptl"] for r in by_size[jobs]])
    lines.append(f"{jobs:>4} " + " ".join(losses) + "   "
                 + " ".join(f"{c * ms / 1000:.0f}" for c in candidates))
report = "\n".join(lines)
(conv_dir / "report.txt").write_text(report + "\n")
print(report)

# Graficos
try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError:
    print("matplotlib indisponivel; graficos nao gerados")
    sys.exit(0)

plots = conv_dir / "plots"
plots.mkdir(exist_ok=True)
sizes = sorted(by_size)
cols = 3
rows_n = math.ceil(len(sizes) / cols)
fig, axes = plt.subplots(rows_n, cols, figsize=(5 * cols, 3.6 * rows_n), squeeze=False)
for ax, jobs in zip(axes.flat, sizes):
    for name, (j, points, end_ptl, reference) in sorted(curves.items()):
        if j != jobs:
            continue
        xs = [p[1] for p in points] + [end_ptl]
        ys = [p[2] for p in points] + [points[-1][2]]
        line, = ax.step(xs, ys, where="post", linewidth=1.2, label=name)
        if reference:
            ax.axhline(reference, color=line.get_color(), linestyle=":", linewidth=0.8)
    ax.set_title(f"n = {jobs}")
    ax.set_xlabel("PTL")
    ax.set_ylabel("melhor makespan")
    ax.set_xscale("symlog", linthresh=10)
    ax.set_xlim(left=0)
    ax.legend(fontsize=7)
for ax in list(axes.flat)[len(sizes):]:
    ax.axis("off")
fig.suptitle("Convergencia do PT (pontilhado: melhor do Anand)")
fig.tight_layout()
fig.savefig(plots / "convergence_by_size.png", dpi=130)
plt.close(fig)

# Gap em relacao ao valor final x fracao do PTL executado
fig, ax = plt.subplots(figsize=(7, 4.5))
cmap = plt.get_cmap("viridis", len(sizes))
for index, jobs in enumerate(sizes):
    for name, (j, points, end_ptl, _) in curves.items():
        if j != jobs:
            continue
        final = points[-1][2]
        xs = [p[1] / end_ptl for p in points] + [1.0]
        ys = [100 * (p[2] - final) / final for p in points] + [0.0]
        ax.step(xs, ys, where="post", color=cmap(index), linewidth=0.9, alpha=0.8,
                label=f"n={jobs}" if name == min(n for n, c in curves.items() if c[0] == jobs) else None)
ax.set_yscale("symlog", linthresh=0.1)
ax.set_xlabel("fracao do PTL executado no tempo limite")
ax.set_ylabel("% acima do makespan final")
ax.set_title("Quanto falta para o valor final ao longo da execucao")
ax.legend()
fig.tight_layout()
fig.savefig(plots / "gap_to_final.png", dpi=130)
plt.close(fig)
print(f"plots={plots}")

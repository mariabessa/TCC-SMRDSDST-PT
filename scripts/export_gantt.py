#!/usr/bin/env python3
"""Exporta solucoes para o formato JSON do visualizador (scripts/gantt).

Fontes:
  baseline  sequencias do PT em results/SMRDSDST/Baseline/parts_ptl_<PTL>/*.sequence
  anand     melhores solucoes do ILS-BS em data/instances/ILS-BS/bestSolutions.txt

Cada solucao vira um arquivo <instancia>__<fonte>.json, entao exportar as duas
fontes para a mesma pasta deixa PT e Anand lado a lado na lista do visualizador.

Exemplos:
  python3 scripts/export_gantt.py --source baseline --ptl 5000 --prefix in18_30
  python3 scripts/export_gantt.py --source anand --prefix in18_30
  python3 scripts/export_gantt.py --source both --names in18_302 in18_321

Depois abra scripts/gantt/index.html no navegador e escolha a pasta de saida
(padrao: results/SMRDSDST/gantt/export) em "Open result folder".
"""
import argparse
import json
import re
import subprocess
import sys
from pathlib import Path


def read_baseline(ptl):
    parts = Path(f"results/SMRDSDST/Baseline/parts_ptl_{ptl}")
    solutions = {}
    for path in sorted(parts.glob("*.sequence")):
        name, makespan, sequence = path.read_text().strip().split(",", 2)
        solutions[name.removesuffix(".dat")] = (
            int(float(makespan)), [int(job) for job in sequence.split()])
    return solutions, f"PT baseline (PTL {ptl})", f"pt{ptl}"


def read_anand():
    text = Path("data/instances/ILS-BS/bestSolutions.txt").read_text()
    pattern = re.compile(r"(\S+?\.dat),(\d+(?:\.\d+)?)\s*\n\s*\[([^\]]*)\]")
    solutions = {}
    for name, makespan, sequence in pattern.findall(text):
        solutions[name.removesuffix(".dat")] = (
            int(float(makespan)),
            [int(job) for job in sequence.replace(",", " ").split()])
    return solutions, "ILS-BS (Anand)", "anand"


def export(binary, instances_dir, out_dir, solutions, label, suffix, selected):
    ok = failed = 0
    for name, (makespan, sequence) in solutions.items():
        if not selected(name):
            continue
        instance = Path(instances_dir) / f"{name}.dat"
        result = subprocess.run(
            [binary, str(instance), "gantt-solution", *map(str, sequence)],
            capture_output=True, text=True)
        if result.returncode != 0:
            failed += 1
            print(f"FALHOU {name} ({label}): {result.stderr.splitlines()[:1]}",
                  file=sys.stderr)
            continue
        data = json.loads(result.stdout)
        if abs(data["makespan"] - makespan) > 0.5:
            # makespan reavaliado difere do informado: avisa mas exporta
            print(f"AVISO {name} ({label}): informado {makespan}, "
                  f"recalculado {data['makespan']}", file=sys.stderr)
        data["source"] = label
        data["reported_makespan"] = makespan
        (out_dir / f"{name}__{suffix}.json").write_text(json.dumps(data))
        ok += 1
    return ok, failed


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("--source", choices=["baseline", "anand", "both"],
                        default="both")
    parser.add_argument("--ptl", type=int, default=5000,
                        help="PTL do baseline a exportar (padrao 5000)")
    parser.add_argument("--prefix", default="",
                        help="exporta so instancias cujo nome comeca assim")
    parser.add_argument("--names", nargs="*", default=None,
                        help="lista exata de instancias (sem .dat)")
    parser.add_argument("--max", type=int, default=0,
                        help="maximo de instancias por fonte (0 = todas)")
    parser.add_argument("--binary", default="build/mainSMRDSDST")
    parser.add_argument("--instances", default="data/instances/Instances")
    parser.add_argument("--out", default="results/SMRDSDST/gantt/export")
    args = parser.parse_args()

    if not Path(args.binary).exists():
        sys.exit(f"binario nao encontrado: {args.binary} (rode make)")
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)

    def selected_factory():
        count = {"n": 0}

        def selected(name):
            if args.names is not None and name not in args.names:
                return False
            if not name.startswith(args.prefix):
                return False
            if args.max and count["n"] >= args.max:
                return False
            count["n"] += 1
            return True
        return selected

    sources = []
    if args.source in ("baseline", "both"):
        sources.append(read_baseline(args.ptl))
    if args.source in ("anand", "both"):
        sources.append(read_anand())

    for solutions, label, suffix in sources:
        ok, failed = export(args.binary, args.instances, out_dir, solutions,
                            label, suffix, selected_factory())
        print(f"{label}: {ok} exportadas, {failed} com falha")
    print(f"pasta: {out_dir}")


if __name__ == "__main__":
    main()

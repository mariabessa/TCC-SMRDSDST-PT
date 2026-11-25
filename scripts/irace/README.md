# irace

```bash
bash scripts/irace/run_irace.sh --check
nohup bash scripts/irace/run_irace.sh > irace.log 2>&1 &
```

- Uma instancia por vez (`parallel = 1`), 6 replicas e 6 threads.
- `PTL_BY_SIZE` (padrao `25:1875 50:10750 75:25500 100:45750 125:65250 150:83000`):
  PTL por numero de jobs para MCL 500, 2o degrau (1/4 do teto de 9x o tempo do
  ILS-BS) da escada `scripts/run_ptl_ladder.sh`; escalado por 500/mcl.
- Custo: gap % sobre o melhor do ILS-BS (`data/instances/ILS-BS/ResultsILS-BS.csv`).
- `instances.txt`: 180 instancias de treino (10% das 1800).

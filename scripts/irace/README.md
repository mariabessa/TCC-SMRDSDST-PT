# irace

```bash
PTL_BY_SIZE="25:... 50:... 75:... 100:... 125:... 150:..." \
  irace --scenario scripts/irace/scenario.txt
```

- Uma instancia por vez (`parallel = 1`), 6 replicas e 6 threads.
- `PTL_BY_SIZE`: PTL por numero de jobs para MCL 500, definido pela convergencia
  (`scripts/run_convergence.sh`); escalado por 500/mcl.
- Custo: gap % sobre o melhor do ILS-BS (`data/instances/ILS-BS/ResultsILS-BS.csv`).
- `instances.txt`: 180 instancias de treino (10% das 1800).

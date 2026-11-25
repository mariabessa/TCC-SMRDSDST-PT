# Experiment scripts

The root `Makefile` centralizes the common commands:

```bash
make                 # compile build/mainSMRDSDST
make rebuild         # remove build/ and force a full recompilation
make smoke-test      # run the bundled example instance
make gantt           # create results/SMRDSDST/example.json
make batch           # run all Anand instances and save comparison files
make clean           # remove the build directory
```

## Instancias de Anand

O script procura arquivos com extensao `.dat` no diretorio informado. Para
testar uma instancia `.txt` como `my_example.txt`, use diretamente o binario;
ela nao sera incluida automaticamente no lote.

Execute todas as instancias `.dat` e salve resultados no mesmo formato de
sequencia usado por `ILS-BS/bestSolutions.txt`, alem de um JSON de Gantt por
instancia:

```bash
bash scripts/run_anand_batch.sh ./mainSMRDSDST beam data/instances/Instances results/SMRDSDST 2 8 0.01
```

O diretorio de saida contem:

- `bestSolutions.txt`: `instance,makespan` followed by the sequence, matching Anand's format.
- `ResultsSMRDSDST.csv`: one summary row per instance, with the same columns as Anand's summary (`best c_max`, `avg c_max`, `avg time`). For one run, best and average makespan are equal.
- `*.result`: individual text result files.
- `gantt/*.json`: detailed schedule data for the D3 Gantt viewer.

O segundo argumento pode ser `beam`, `grasp` ou `random`. Os parametros
seguintes sao, respectivamente, `beam_width beam_size gamma` para `beam` e
`rcl_percent` para `grasp`. A pagina Gantt carrega os arquivos de `gantt/` e
permite alternar entre instancias.

## Calibracao do PTL

Para medir o tempo real nas maiores instancias e validar automaticamente cada
sequencia, use:

```bash
bash scripts/run_pt_benchmark.sh build/mainSMRDSDST \
	data/instances/Instances results/SMRDSDST/PT 1000 10
```

Os argumentos finais sao `PTL` e `quantidade_de_instancias`. Por padrao, o
script seleciona somente as maiores instancias, identificadas pelo prefixo
`in18` (`in18*.dat`), e ordena as selecionadas pelo numero de jobs do primeiro
campo do arquivo. O resultado fica em `pt_ptl_1000.csv`, com makespan, tempo em
milissegundos e status do validador.

Para testar outro grupo, use `INSTANCE_PREFIX`, por exemplo
`INSTANCE_PREFIX=in17`. Para incluir todas as instancias, use
`INSTANCE_PREFIX=''`.

## Warm start (Tmax por instancia)

Calcula o Tmax de cada instancia para uma probabilidade de aceitacao (padrao
0,9), usando `NEIGHBOR_MODE=random` por padrao, igual ao baseline:

```bash
make warmstart
# ou
bash scripts/run_warmstart_batch.sh build/mainSMRDSDST \
	data/instances/Instances results/SMRDSDST/WarmStart 0.9 10000
```

Gera `results/SMRDSDST/WarmStart/tmax_p0.9_random.csv` com uma linha por
instancia (`tmax`, numero de pioras amostradas, delta medio/min/max etc.).
Para usar esses valores como `TEMP_MAX` no baseline:

```bash
TMAX_CSV=results/SMRDSDST/WarmStart/tmax_p0.9_random.csv \
	bash scripts/run_baseline_batch.sh build/mainSMRDSDST \
	data/instances/Instances data/instances/ILS-BS/ResultsILS-BS.csv \
	results/SMRDSDST/Baseline 150 0
```

O CSV do baseline passa a ter a coluna `temp_max` com o valor usado.

## Tmax fixo para o baseline

`build/calibrateTmax` (`make calibrate-tmax`) roda o warm start em 1000
instancias sorteadas (seed 42) de `data/instances/Instances` e escolhe um unico
Tmax tal que a aceitacao media de pioras, com peso igual por instancia, seja
0,9. As 800 instancias restantes servem de validacao. Resultado obtido
(`NEIGHBOR_MODE=random`, 10000 vizinhos por execucao):

```text
TMAX_FIXO = 2132.8   (aceitacao na validacao: media 0,900, min 0,858, max 0,939)
```

Esse valor ja e o padrao de `TEMP_MAX` em `scripts/run_baseline_batch.sh`.
O resumo fica em `results/SMRDSDST/WarmStart/tmax_fixed_summary.txt` e os
valores por instancia em `results/SMRDSDST/WarmStart/tmax_fixed.csv`.

## Convergencia e escolha do PTL

O modo `pt` aceita duas variaveis de ambiente (sem mudar a linha de comando):

- `TIME_LIMIT=300`: para o PT apos 300 s (usa `setTimeEnd` da pt-api).
- `CONVERGENCE_CSV=arquivo.csv`: grava `time_ms,ptl,neighbor_calls,makespan`
  a cada melhoria da melhor solucao global. A ultima linha e o fim da execucao.
  O PTL e estimado por `chamadas de neighbor / (REPLICAS * MCL)`.

O log do PT tambem passa a ter `ptl_executed`, `best_ptl`, `best_time_ms` e
`improvements`.

Experimento (PTL enorme, parada por tempo, 5 instancias por tamanho de `in18`):

```bash
bash scripts/run_convergence.sh build/mainSMRDSDST data/instances/Instances \
	results/SMRDSDST/Convergence 300 5
python3 scripts/analyze_convergence.py results/SMRDSDST/Convergence
```

Variaveis: `INSTANCE_PREFIX` (padrao `in18`), `PARALLEL` (execucoes
simultaneas, padrao 6), `TEMP_MAX` (padrao 2133), `MCL`, `REPLICAS` etc.

Saidas em `results/SMRDSDST/Convergence/`: `config.txt`, `curves/*.csv`,
`logs/*.log`, `summary.csv`, `summary_by_size.csv`, `report.txt` e
`plots/*.png`. Leitura: se a ultima melhoria ocorre no fim do tempo, o PTL
esta curto; se a curva estabiliza muito antes, o PTL esta longo. O P90 do
PTL em que a solucao fica a 0,1% do valor final e uma boa referencia.

## Baseline PT

O baseline usa solucao inicial aleatoria, `PTL=150`, `MCL=100`, 10 replicas,
distribuicao de temperatura exponencial (`TEMP_DIST=3`), sem atualizacao de
temperatura (`UPDATE_TYPE=0`) e o operador de vizinhanca sorteado a cada
aplicacao. Os resultados sao comparados com `ILS-BS/ResultsILS-BS.csv`:

```bash
bash scripts/run_baseline_batch.sh \
	build/mainSMRDSDST \
	data/instances/Instances \
	data/instances/ILS-BS/ResultsILS-BS.csv \
	results/SMRDSDST/Baseline 150 0
```

O ultimo argumento `0` significa todas as instancias. O CSV gerado em
`results/SMRDSDST/Baseline/baseline_ptl_150.csv` separa explicitamente
`anand_best_cmax`, `anand_avg_time`, `pt_baseline_cmax`, `pt_time_ms`,
`pt_validation` e o gap do PT em relacao ao melhor Anand. A media de makespan
do Anand nao e incluida.

Para um piloto com 10 instancias, troque o ultimo argumento por `10`. Para
executar apenas as grandes `in18`, use `INSTANCE_PREFIX=in18` antes do comando.

Repita o comando com `PTL=1`, `10`, `100`, `1000` e valores maiores. Escolha o
menor PTL cuja media de `time_ms` nas maiores instancias fique proxima de
90.000 ms. A configuracao pode ser sobrescrita por variaveis de ambiente,
por exemplo `MCL=1000 REPLICAS=10`.

# SMRDSDST Gantt

Visualizador de programacoes de uma maquina (idle, setup e processamento). Usa
D3 via jsDelivr, entao a pagina precisa de internet; se o D3 nao carregar, a
pagina avisa na linha de status.

## 1. Gerar os arquivos JSON

Todos os comandos na raiz do repositorio, depois de `make`.

**Solucao de uma construcao** (random, grasp ou beam):

```bash
build/mainSMRDSDST data/instances/my_example.txt gantt beam 2 4 0.01 > results/SMRDSDST/gantt/exemplo.json
build/mainSMRDSDST data/instances/my_example.txt gantt random > results/SMRDSDST/gantt/exemplo_random.json
```

**Qualquer sequencia dada** (resultado do PT, solucao do Anand, outra):

```bash
build/mainSMRDSDST INSTANCIA gantt-solution JOB_1 ... JOB_N > solucao.json
```

A sequencia precisa ser uma permutacao de 1..n; caso contrario o programa
termina com erro (codigo 2) e nao escreve JSON.

**Em lote: baseline do PT e melhores solucoes do Anand, lado a lado:**

```bash
# PT baseline (PTL 5000) e ILS-BS das mesmas instancias, na mesma pasta
python3 scripts/export_gantt.py --source both --names in18_302 in18_321
python3 scripts/export_gantt.py --source both --prefix in18_30      # 10 instancias
python3 scripts/export_gantt.py --source baseline --ptl 5000 --max 50
```

Gera `results/SMRDSDST/gantt/export/<instancia>__pt5000.json` e
`<instancia>__anand.json`. Os nomes ficam adjacentes na lista, entao basta usar
as setas para alternar entre PT e Anand na mesma instancia. Exportar tudo
(`--source both` sem filtro) gera 3600 arquivos; prefira filtrar.

## 2. Abrir no navegador

Abra `scripts/gantt/index.html` e use **Open result folder** (pasta com os
JSON) ou **Open result files**. Tambem da para arrastar arquivos `.json` para a
pagina.

- A lista tem filtro por nome, botoes e setas do teclado (esquerda/direita).
- **Fit to window** (ligado por padrao) mostra a programacao inteira na largura
  da tela; desligue para ver cada job com largura fixa e rolar na horizontal.
- Roda do mouse / arrastar: zoom e deslocamento; clicar em uma barra destaca o job.
- Arquivos invalidos (JSON quebrado, ou que nao e resultado de Gantt) sao
  ignorados e listados na linha de status, sem impedir os demais.
- O campo "Source" mostra a origem (ex.: `PT baseline (PTL 5000)`,
  `ILS-BS (Anand)`).

## Formato do JSON

```json
{"instance": "in18_302.dat", "source": "PT baseline (PTL 5000)",
 "makespan": 27120, "sequence": [..],
 "jobs": [{"position": 0, "job": 2, "release": 0, "idleStart": 0, "idleEnd": 0,
           "setupStart": 0, "setupEnd": 3, "processingStart": 3, "end": 9,
           "setup": 3, "processing": 6}, ...]}
```

`instance` e `source` sao opcionais; `makespan` e `jobs` sao obrigatorios.

## Problemas comuns

- **"D3 did not load"**: sem acesso a cdn.jsdelivr.net.
- **Nada carrega ao escolher uma pasta**: confira a linha de status; ela diz
  quantos arquivos foram lidos e quais foram ignorados.
- **Escolher a mesma pasta de novo apos regerar os JSON**: agora funciona (o
  campo e limpo apos cada leitura).

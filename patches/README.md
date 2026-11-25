# Patches da pt-api

O submodulo `lib/pt-api` (ALBA-CODES/PTAPI) nao e alterado. O `make` copia
`lib/pt-api/include/*.h` para `build/pt-api/include/` e aplica, em ordem
alfabetica, cada `patches/pt-api-*.patch` nessa copia; os executaveis compilam
contra a copia.

## pt-api-seed.patch

Na pt-api original, o gerador de aleatorios de cada no (`gen` em
`NodeMCMC.h`, usado na aceitacao de pioras, e em `NodeSwap.h`, usado na troca
entre replicas) e um `std::default_random_engine` sem semente: todas as
replicas sorteiam a mesma sequencia, igual em toda execucao, e a variavel
`SEED` nao tinha efeito sobre esses sorteios.

O patch adiciona `nodeSeed()` em `Node.h` e semeia o `gen` de cada no no
construtor. Com `SEED` definida, a semente combina `SEED` e a ordem de criacao
do no (execucao reproduzivel com `THREADS=1`); sem `SEED`, vem de
`std::random_device`.

Resultados gerados antes deste patch (baseline e primeiras rodadas do irace)
usaram os sorteios sem semente.

Para gerar um patch novo: altere a copia em `build/pt-api/include/` ou um clone
da pt-api e salve o `diff` com caminhos `a/include/<arquivo>.h`.

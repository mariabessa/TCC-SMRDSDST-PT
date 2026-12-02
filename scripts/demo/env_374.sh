# Configuracao 374: melhor elite do irace apos a iteracao 7 (27/11/2026, 13:52).
export REPLICAS=6 THREADS=6 PARALLEL=1
export CONSTRUCTION=beam TEMP_DIST=3 UPDATE_TYPE=3 TEMP_MIN=0.2 MCL=500 UPDATE_FREQ=4
export RANDOM_PERCENT=0.5 TMAX_MODE=descent NEIGHBOR_MODE=random NEIGHBOR_CANDIDATES=12
# swap insertion lblock inversion swap_g insertion_g setup_swap setup_ins setup_inv setup_lblock
export NEIGHBOR_OPERATORS=0011000000
export MCL_REF=500
export PTL_BY_SIZE="25:1875 50:10750 75:25500 100:45750 125:65250 150:83000"

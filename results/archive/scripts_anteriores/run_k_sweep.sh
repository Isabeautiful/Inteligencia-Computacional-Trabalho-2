#!/usr/bin/env bash
set -u

# Executar de dentro de code/build_meta depois de compilar.
# Uso: ./run_k_sweep.sh <4|11> <k_min> <k_max> [trials=30] [iterations=100] [base_seed=42]

PROBLEM="${1:-4}"
K_MIN="${2:-2}"
K_MAX="${3:-10}"
TRIALS="${4:-30}"
ITERATIONS="${5:-100}"
BASE_SEED="${6:-42}"

if [[ ! -x ./metaheuristic ]]; then
  echo "Erro: ./metaheuristic nao encontrado. Execute este script em code/build_meta."
  exit 1
fi
if [[ "$PROBLEM" != "4" && "$PROBLEM" != "11" ]]; then
  echo "Problema deve ser 4 ou 11."; exit 1
fi
if (( K_MIN < 1 || K_MAX < K_MIN || TRIALS < 1 || ITERATIONS < 1 )); then
  echo "Parametros invalidos."; exit 1
fi

STAMP="$(date +%Y%m%d_%H%M%S)"
SWEEP_DIR="sweep_GTOC${PROBLEM}_${STAMP}"
mkdir -p "$SWEEP_DIR"
printf 'problem,k,trials,iterations,base_seed,feasible_trials,best_dv_refined_m_s,dp_sequence_evaluations,total_runtime_s,exit_code\n' > "$SWEEP_DIR/sweep_summary.csv"

for ((k=K_MIN; k<=K_MAX; k++)); do
  echo
  echo "===== GTOC${PROBLEM}: k=${k}, ${TRIALS} execucoes, ${ITERATIONS} iteracoes ====="
  LOG="$SWEEP_DIR/k${k}.log"
  ./metaheuristic "$PROBLEM" "$k" "$TRIALS" "$ITERATIONS" "$BASE_SEED" 2>&1 | tee "$LOG"
  EXIT_CODE=${PIPESTATUS[0]}
  RESULT_DIR="results_GTOC${PROBLEM}_k${k}"
  BATCH="$RESULT_DIR/batch_summary.csv"
  if [[ -f "$BATCH" ]]; then
    python3 - "$BATCH" "$SWEEP_DIR/sweep_summary.csv" "$EXIT_CODE" <<'PY'
import csv,sys
batch,summary,code=sys.argv[1:]
with open(batch,newline='',encoding='utf-8') as f: row=next(csv.DictReader(f))
with open(summary,'a',newline='',encoding='utf-8') as f:
    w=csv.writer(f)
    w.writerow([row.get('problem',''),row.get('k',''),row.get('trials',''),row.get('iterations',''),row.get('base_seed',''),row.get('feasible_trials',''),row.get('best_delta_v_refined_m_s',''),row.get('dp_sequence_evaluations_including_refinement',''),row.get('total_runtime_seconds',''),code])
PY
  else
    printf '%s,%s,%s,%s,%s,0,,,,%s\n' "$PROBLEM" "$k" "$TRIALS" "$ITERATIONS" "$BASE_SEED" "$EXIT_CODE" >> "$SWEEP_DIR/sweep_summary.csv"
  fi
done

echo
echo "Varredura concluida. Resumo: $SWEEP_DIR/sweep_summary.csv"

#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build"
RAW="$ROOT/results/raw"

PROBLEM="${1:-4}"
K_MIN="${2:-2}"
K_MAX="${3:-10}"
TRIALS="${4:-30}"
ITERATIONS="${5:-100}"
BASE_SEED="${6:-42}"

if [[ ! -x "$BUILD/metaheuristic" ]]; then
    echo "Executável não encontrado. Compile primeiro:"
    echo "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release"
    echo "  cmake --build build --parallel"
    exit 1
fi
if [[ "$PROBLEM" != "4" && "$PROBLEM" != "11" ]]; then
    echo "Problema deve ser 4 ou 11."
    exit 1
fi
if (( K_MIN < 1 || K_MAX < K_MIN || TRIALS < 1 || ITERATIONS < 1 )); then
    echo "Parâmetros inválidos."
    exit 1
fi

mkdir -p "$RAW/sweeps"
STAMP="$(date +%Y%m%d_%H%M%S)"
SWEEP_DIR="$RAW/sweeps/sweep_GTOC${PROBLEM}_${STAMP}"
mkdir -p "$SWEEP_DIR"
printf 'problem,k,trials,iterations,base_seed,exit_code\n' > "$SWEEP_DIR/sweep_summary.csv"

cd "$ROOT"
for ((k=K_MIN; k<=K_MAX; k++)); do
    echo
    echo "===== GTOC${PROBLEM}: k=${k}, ${TRIALS} execuções, ${ITERATIONS} iterações ====="
    set +e
    "$BUILD/metaheuristic" "$PROBLEM" "$k" "$TRIALS" "$ITERATIONS" "$BASE_SEED" \
        2>&1 | tee "$SWEEP_DIR/k${k}.log"
    EXIT_CODE=${PIPESTATUS[0]}
    set -e
    printf '%s,%s,%s,%s,%s,%s\n' "$PROBLEM" "$k" "$TRIALS" "$ITERATIONS" "$BASE_SEED" "$EXIT_CODE" \
        >> "$SWEEP_DIR/sweep_summary.csv"
done

echo
echo "Varredura concluída. Resumo: $SWEEP_DIR/sweep_summary.csv"
echo "Resultados detalhados em $RAW/hibrido_adaptativa/results_GTOC${PROBLEM}_k*/"

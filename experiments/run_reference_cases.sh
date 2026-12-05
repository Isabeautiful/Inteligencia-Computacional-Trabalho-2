#!/usr/bin/env bash
# Executa os tamanhos de trajetória encontrados no DP de Zhong Zhang.
# Uso: bash experiments/run_reference_cases.sh [execucoes=1] [iteracoes=1] [semente=42]
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build"
RAW="$ROOT/results/raw"
TRIALS="${1:-1}"
ITERATIONS="${2:-1}"
BASE_SEED="${3:-42}"

if [[ ! -x "$BUILD/metaheuristic" ]]; then
    echo "Executável não encontrado. Compile primeiro:"
    echo "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release"
    echo "  cmake --build build --parallel"
    exit 1
fi

if ! [[ "$TRIALS" =~ ^[1-9][0-9]*$ && "$ITERATIONS" =~ ^[1-9][0-9]*$ && "$BASE_SEED" =~ ^[0-9]+$ ]]; then
    echo "Uso: bash experiments/run_reference_cases.sh [execucoes=1] [iteracoes=1] [semente=42]"
    exit 1
fi

mkdir -p "$RAW/reference_cases"
STAMP="$(date +%Y%m%d_%H%M%S)"
LOG_DIR="$RAW/reference_cases/run_${STAMP}"
mkdir -p "$LOG_DIR"
printf 'problem,k,reference_stage_count,trials,iterations,base_seed,exit_code\n' > "$LOG_DIR/summary.csv"

# GTOC4: 50 etapas na referência = corpo inicial + 49 alvos.
# GTOC11: tamanhos únicos encontrados nas 10 trajetórias = k 35,37,38,39,40,41,42.
CASES=("4 49 50" "11 35 36" "11 37 38" "11 38 39" "11 39 40" "11 40 41" "11 41 42" "11 42 43")

cd "$ROOT"
for item in "${CASES[@]}"; do
    read -r problem k stages <<< "$item"
    echo
    echo "===== GTOC${problem}: k=${k} (${stages} etapas incluindo o corpo inicial), ${TRIALS} execução(ões), ${ITERATIONS} iteração(ões) ====="
    set +e
    "$BUILD/metaheuristic" "$problem" "$k" "$TRIALS" "$ITERATIONS" "$BASE_SEED" \
        2>&1 | tee "$LOG_DIR/GTOC${problem}_k${k}.log"
    exit_code=${PIPESTATUS[0]}
    set -e
    printf 'GTOC%s,%s,%s,%s,%s,%s,%s\n' "$problem" "$k" "$stages" "$TRIALS" "$ITERATIONS" "$BASE_SEED" "$exit_code" \
        >> "$LOG_DIR/summary.csv"
done

echo
echo "Execução dos casos de referência finalizada. Resumo: $LOG_DIR/summary.csv"
echo "Logs: $LOG_DIR/"
echo "Dados detalhados das buscas: results/raw/results_GTOC*_k*/"

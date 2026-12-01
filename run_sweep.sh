#!/usr/bin/env bash
set -u

# Uso: run_sweep.sh <4|11> <k_min> <k_max> [execucoes=10] [iteracoes=100] [semente=42]
problem="${1:-4}"
k_min="${2:-3}"
k_max="${3:-8}"
trials="${4:-10}"
iterations="${5:-100}"
seed="${6:-42}"

if [[ "$k_min" -gt "$k_max" ]]; then
  echo "Erro: k_min deve ser menor ou igual a k_max." >&2
  exit 1
fi

summary="sweep_GTOC${problem}_summary.csv"
echo "problem,k,exit_code" > "$summary"

for ((k=k_min; k<=k_max; ++k)); do
  echo "============================================================"
  echo "Executando GTOC${problem} com k=${k}"
  ./metaheuristic "$problem" "$k" "$trials" "$iterations" "$((seed + k))"
  status=$?
  echo "GTOC${problem},${k},${status}" >> "$summary"
  if [[ "$status" -ne 0 && "$status" -ne 2 ]]; then
    echo "Falha inesperada (codigo ${status}) em k=${k}." >&2
    exit "$status"
  fi
done

echo "Varredura finalizada. Resumo: ${summary}"

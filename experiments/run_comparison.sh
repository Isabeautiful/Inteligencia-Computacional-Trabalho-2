#!/usr/bin/env bash
# Roda TODA a comparação (âncora + 3 métodos) e gera tabelas/gráficos.
#
# Uso:  bash experiments/run_comparison.sh [trials=5] [iteracoes=100] [semente=42]
# Opcionais (variáveis de ambiente):
#   CASOS="4:49 11:35 11:40"   casos problema:k
#   PRESET=forte|rapido        forte (padrão): Beam grande, resultados bem melhores, mais lento
#                              rapido: Beam pequeno (configuração antiga), para testar
#
# Métodos (híbrido e aleatório usam o MESMO orçamento de avaliações da DP):
#   hibrido_adaptativa   Beam + Busca Tabu + SA, janela de tempo adaptativa  (método principal)
#   hibrido_fixa         idem, janela de tempo fixa                           (ablação da janela)
#   aleatorio_adaptativa rotas sorteadas, sem otimização                      (baseline)
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD:-$ROOT/build}"
TRIALS="${1:-5}"; ITERS="${2:-100}"; SEED="${3:-42}"
CASOS="${CASOS:-4:49 11:35 11:40}"
PRESET="${PRESET:-forte}"

# params_beam <problema>  ->  "vizinhos_orbitais reinicios largura amostras vizinhos_por_iteracao"
params_beam() {
  if [[ "$PRESET" == "rapido" ]]; then echo "30 3 4 10 8"; return; fi
  if [[ "$1" == "4" ]]; then echo "60 3 16 120 40"; else echo "60 3 8 60 40"; fi
}

for exe in metaheuristic anchor_reference_sequence; do
  [[ -x "$BUILD/$exe" ]] || { echo "Falta $BUILD/$exe. Compile antes:"; \
    echo "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel"; exit 1; }
done
cd "$ROOT"
mkdir -p results/raw/logs

echo "=== 1/3  Âncora: sequência de referência sob cada configuração da DP ==="
"$BUILD/anchor_reference_sequence" 3 2>&1 | tee results/raw/logs/anchor.log

echo; echo "=== 2/3  Experimentos (preset=$PRESET, $TRIALS trials, $ITERS iterações, semente $SEED) ==="
for caso in $CASOS; do
  p="${caso%%:*}"; k="${caso##*:}"
  read -r viz reinicios largura amostras vizi <<< "$(params_beam "$p")"
  for metodo in "adaptativa hibrido" "fixa hibrido" "adaptativa aleatorio"; do
    set -- $metodo; janela="$1"; algo="$2"
    echo "--- GTOC$p k=$k  algoritmo=$algo  janela=$janela  (beam $reinicios/$largura/$amostras, vizinhos orbitais=$viz)"
    log="results/raw/logs/GTOC${p}_k${k}_${algo}_${janela}.log"
    "$BUILD/metaheuristic" "$p" "$k" "$TRIALS" "$ITERS" "$SEED" "$janela" "$algo" 7 \
        "$viz" "$reinicios" "$largura" "$amostras" "$vizi" > "$log" 2>&1 \
      && grep -E "melhor ΔV refinado|viaveis" "$log" || echo "   (falhou; veja $log)"
  done
done

echo; echo "=== 3/3  Tabelas e gráficos ==="
python3 analysis/analyze_results.py
echo "Abra results/analysis/RELATORIO.md"

#!/usr/bin/env bash
# Remove do repositório o que não é necessário. Rode na raiz do projeto.
# Tudo continua no histórico do git (git log), então nada é perdido de verdade.
set -e
git rm -r --cached -q build 2>/dev/null || true      # binários compilados não vão pro git (.gitignore cuida)
rm -rf build
git rm -r -q --ignore-unmatch results/archive         # resultados de versões antigas do algoritmo
git rm -r -q --ignore-unmatch analysis/data           # históricos antigos (o novo script não usa)
git rm -r -q --ignore-unmatch results/raw             # resultados brutos antigos (v3.1, geram-se de novo)
git rm -r -q --ignore-unmatch results/analysis        # saídas antigas da análise (a nova sobrescreve)
git rm -q --ignore-unmatch experiments/run_reference_cases.sh   # substituído por run_comparison.sh
echo "Pronto. Agora: cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel"

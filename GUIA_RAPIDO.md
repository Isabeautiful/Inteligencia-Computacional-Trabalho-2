# Guia rápido

## 1. Como aplicar os arquivos

Copie o conteúdo da pasta `projeto/` por cima do seu repositório (mesmos caminhos). Depois:

```bash
bash limpar_repositorio.sh          # remove o que não precisa (ver seção 2)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build              # 2 testes devem passar
pip install -r analysis/requirements.txt
bash experiments/run_comparison.sh 5 100 42      # trials, iterações, semente
```

O padrão é o preset **forte** (Beam grande, bem melhor, mais lento). Para só testar rápido:
`PRESET=rapido bash experiments/run_comparison.sh 2 20 42`.
Para escolher casos: `CASOS="4:49 11:35" bash experiments/run_comparison.sh 5 100`.
Abra `results/analysis/RELATORIO.md` ao final. Apague `results/raw/` antes de rodar com outros parâmetros.

Execução manual de um caso:
`./build/metaheuristic <4|11> <k> <trials> <iteracoes> <semente> [fixa|adaptativa] [hibrido|aleatorio] [grade=7] [vizinhos_orbitais=30] [beam_reinicios=3] [beam_largura=4] [beam_amostras=10] [vizinhos_por_iteracao=8]`

## 2. Arquivos que você NÃO precisa (o script `limpar_repositorio.sh` remove)

| Remover | Por quê |
|---|---|
| `build/` (147 arquivos versionados) | binários compilados; agora está no `.gitignore` |
| `results/archive/` | resultados de versões antigas do algoritmo |
| `analysis/data/` | históricos que o novo script não lê |
| `results/raw/` e `results/analysis/` antigos | gerados pela v3.1; os novos sobrescrevem |
| `experiments/run_reference_cases.sh` | substituído por `run_comparison.sh` |

Opcional: `dp_engine/src/main_original.cpp` não é compilado pelo CMake (é só o original de Zhong).

## 3. O que mudou

| Arquivo | Mudança |
|---|---|
| `src/main_metaheuristic.cpp` | argumentos novos (janela, algoritmo, grade, vizinhos orbitais, parâmetros do Beam); resultados em `results/raw/<método>/`; **removido o clamp de temperatura 18000**; índice de vizinhança orbital |
| `src/metaheuristic.h/.cpp` | candidatos por vizinhança orbital; baseline aleatório; **SA corrigido**: T0 limitada a 3% do ΔV da solução, reaquecimento volta à melhor solução, movimentos focados no fim da rota |
| `dp_engine/src/DP_flyby_2impulse_user_function.*` | janela de tempo **adaptativa** com poda por prazo (`dp_metaheuristic_adaptive_windows`, `dp_metaheuristic_total_stages`) |
| `experiments/anchor_reference_sequence.cpp` | **novo**: mesma sequência de referência sob várias configurações da DP |
| `experiments/run_comparison.sh` | **novo**: roda tudo |
| `analysis/analyze_results.py` | reescrito: tabela principal, gráficos em escala log, razão vs referência, convergência (corrigida), âncora, distribuição entre trials, ganho do Tabu/SA e tabela de diagnóstico do SA |
| `CMakeLists.txt`, `validate_incremental_dp.cpp` | alvo novo; validador aceita o rótulo do método |

## 4. O que os testes mostram

Com o preset antigo (Beam pequeno), 10 trials, rodado por você: GTOC4 277.808 m/s, GTOC11 k=35 248.378, k=40 273.375 (10 a 18× a referência).

Com o Beam maior, no meu ambiente (5 trials, GTOC4 k=49; 3 trials, GTOC11 k=35), o melhor ΔV refinado cai bastante:

| Caso | Beam (reinícios/largura/amostras) | Melhor ΔV refinado (m/s) |
|---|---|---|
| GTOC4 k=49 | 3/4/10 (antigo) | 277.808 (seus 10 trials) |
| GTOC4 k=49 | 3/8/60 | 174.245 |
| GTOC4 k=49 | 3/16/120 | 108.997 (≈4× a referência de 26.167) |
| GTOC11 k=35 | 3/4/10 (antigo) | 494.383 (3 trials) |
| GTOC11 k=35 | 3/8/60 | 126.407 (≈9× a referência de 13.945) |

1. **O Tabu/SA quase não melhora a solução do Beam**: com 5× mais vizinhos por iteração o ΔV da busca praticamente não mudou. O ganho vem da **qualidade do Beam** (mais amostras e largura). Diga isso no texto; não atribua o resultado ao Tabu/SA.
2. **O Beam maior custa tempo**: GTOC4 ≈ 25 s por trial; GTOC11 ≈ 75 s por trial (híbrido) e mais no baseline aleatório.
3. **A janela adaptativa foi melhor nos 3 casos com 10 trials** (seus resultados).
4. **A âncora continua valendo**: a DP da busca superestima o ΔV da sequência de referência em 100 a 300×, então a distância até a referência é um limite superior.

## 5. Cuidados

- Não consegui reproduzir seus números antigos exatos (mudei a temperatura e a vizinhança), então não misture resultados antigos e novos.
- A referência do GTOC11 só tem alguns tamanhos de rota (k = 35, 37–42). Para outros k, a comparação usa a mediana do problema inteiro (a coluna `ref_mesmo_tamanho` avisa).

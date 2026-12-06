# Multi-Flyby: Beam Search + Busca Tabu + Simulated Annealing

Trabalho de Inteligência Computacional. Aplica uma meta-heurística (Beam Search para a
solução inicial, depois Busca Tabu + Simulated Annealing) ao problema de sequências de
flybys de asteroides (GTOC4 e GTOC11). A programação dinâmica bi-impulsiva (DP) de
[Zhong Zhang](https://github.com/zhong-zh15/Multi_Flyby_Dynamic_Programming) avalia cada
sequência candidata.

## Como rodar (resumo)

```bash
sudo apt install build-essential cmake git python3 python3-pip       # uma vez
pip install -r analysis/requirements.txt

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release                       # compilar
cmake --build build --parallel
ctest --test-dir build                                               # 2 testes

PRESET=rapido CASOS="4:49" bash experiments/run_comparison.sh 2 20 42   # teste rápido (minutos)
bash experiments/run_comparison.sh 5 100 42                          # experimento completo (1 a 2 h)
```

Resultados em `results/analysis/RELATORIO.md`. Passo a passo detalhado em `GUIA_RAPIDO.md`.

## Organização

```text
.
├── src/            meta-heurística (metaheuristic.*), integração com a DP e programa principal
├── dp_engine/      motor de DP original (Lambert, estados, janelas de tempo) e dados dos problemas
├── tests/          testes automatizados
├── experiments/    run_comparison.sh (tudo), âncora, benchmark da sequência do artigo, validação
├── benchmarks/     trajetórias de referência de Zhong (CSV)
├── analysis/       analyze_results.py (tabelas e gráficos)
└── results/
    ├── raw/        saídas geradas pelas execuções (não versionar)
    └── analysis/   tabelas e gráficos finais
```

## O que o experimento compara

`experiments/run_comparison.sh` roda, para GTOC4 k=49 e GTOC11 k=35 e k=40:

| Método | Descrição |
|---|---|
| `hibrido_adaptativa` | Beam + Tabu + SA, janela de tempo adaptativa (método principal) |
| `hibrido_fixa` | idem, janela de tempo fixa |
| `aleatorio_adaptativa` | rotas sorteadas, sem otimização, com o mesmo orçamento de avaliações da DP |

Também roda a **âncora**: a sequência de referência do GTOC4 avaliada em várias configurações
da DP, para mostrar o quanto a DP barata usada na busca superestima o ΔV.

Argumentos do script: `bash experiments/run_comparison.sh [trials=5] [iteracoes=100] [semente=42]`.
Variáveis opcionais: `CASOS="4:49 11:35 11:40"` e `PRESET=forte|rapido` (padrão `forte`: Beam grande).

## Executar um caso manualmente

```text
./build/metaheuristic <problema> <k> <trials> <iteracoes> <semente> \
    [janela=adaptativa|fixa] [algoritmo=hibrido|aleatorio] [grade=7] [vizinhos_orbitais=30] \
    [beam_reinicios=3] [beam_largura=4] [beam_amostras=10] [vizinhos_por_iteracao=8]
```

`problema` é `4` (GTOC4) ou `11` (GTOC11). `k` é o número de alvos depois do corpo inicial,
incluindo o rendezvous final. Exemplo com o preset forte do GTOC4:

```bash
./build/metaheuristic 4 49 5 100 42 adaptativa hibrido 7 60 3 16 120 40
```

As saídas ficam em `results/raw/<algoritmo>_<janela>/results_GTOC<p>_k<k>/`.

## Outros programas

```bash
./build/anchor_reference_sequence 3          # âncora da DP (gera results/raw/anchor_reference_sequence.csv)
./build/article_sequence_benchmark           # reproduz a sequência fixa do artigo (≈ 25.210 m/s no GTOC4)
./build/validate_incremental_dp 4 49 hibrido_adaptativa   # confere a DP incremental (requer uma busca prévia)
bash experiments/run_k_sweep.sh 4 2 10 30 100 42          # varredura de k (usa os parâmetros padrão do Beam)
```

## Gerar só as tabelas e gráficos

```bash
python3 analysis/analyze_results.py
```

Gera em `results/analysis/`: `RELATORIO.md`, `tabela_principal.csv/.md`,
`tabela_diagnostico_sa.csv`, `tabela_ancora.csv` e os gráficos `01_deltav_*`,
`02_razao_referencia`, `03_convergencia_*`, `04_ancora`, `05_distribuicao_*`,
`06_ganho_tabu_sa` e `07_etapas_da_busca`.

## Resultados principais (5 trials, 100 iterações, semente 42, preset forte)

| Caso | Referência Zhong (m/s) | Híbrido adaptativo (melhor ΔV refinado) | Razão | Aleatório (razão) |
|---|---|---|---|---|
| GTOC4 k=49 | 26.167 | 108.997 | 4,2× | ≈ 80× |
| GTOC11 k=35 | 13.945 | 92.352 | 6,6× | ≈ 65× |
| GTOC11 k=40 | 16.497 | 118.735 | 7,2× | ≈ 98× |

- Com o mesmo orçamento de avaliações da DP, o híbrido adaptativo é de 10× a 19× melhor que o sorteio.
- A janela adaptativa foi a melhor nos três casos.
- O Beam faz a maior parte do trabalho. O Tabu/SA melhora cerca de 10% a solução do Beam no GTOC11
  e cerca de 1% no GTOC4 (ver `tabela_diagnostico_sa.csv` e `07_etapas_da_busca.png`).

## Como interpretar a comparação com o artigo

- **As sequências não são as mesmas.** A referência de Zhong vem de uma busca pesada sobre
  todos os asteroides; a razão na tabela mede o quão longe a busca ficou, e não uma comparação
  entre missões equivalentes.
- **A DP da busca é uma aproximação.** A sequência de referência do GTOC4 custa ≈ 25 mil m/s na DP
  original, e entre 2,7 e 7,8 milhões na DP genérica usada na busca (`04_ancora.png`). Portanto,
  a distância até a referência é um limite superior.
- **O melhor ΔV refinado é o mínimo entre os trials.** Com menos trials ele tende a subir; use
  `05_distribuicao_*` para ver a variabilidade.
- **O histórico de convergência do híbrido só registra a fase Tabu/SA.** O Beam já gasta ~95% das
  avaliações antes; por isso `03_convergencia_*` mostra o híbrido só no fim. Prefira o `07_etapas_da_busca.png`.
- **Tempos em computadores diferentes não são comparáveis.**

## Problemas comuns

| Problema | Solução |
|---|---|
| `cmake: command not found` | `sudo apt install cmake` |
| `ModuleNotFoundError` no Python | `pip install -r analysis/requirements.txt` |
| `Falta build/metaheuristic` | compilar de novo (cmake + build) |
| Resultados misturados | `rm -rf results/raw results/analysis` antes de rodar com outros parâmetros |

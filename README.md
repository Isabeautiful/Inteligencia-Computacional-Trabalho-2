# Multi-Flyby — Busca Tabu + Simulated Annealing

Projeto acadêmico para seleção de sequências de asteroides. A busca combina
Beam Search, Busca Tabu e Simulated Annealing (SA). A programação dinâmica
bi-impulsiva (DP) avalia as sequências candidatas.

## Organização

```text
.
├── src/                 # Meta-heurística e integração com a DP
├── dp_engine/            # Motor de programação dinâmica, headers e dados
├── tests/                # Testes automatizados
├── experiments/          # Varredura de k, benchmark e validação da DP
├── benchmarks/           # Valores de referência publicados no artigo
├── analysis/             # Análise Python e dados históricos em CSV
├── results/raw/          # Saídas geradas localmente (não versionadas)
└── results/archive/      # Resultados antigos preservados
```

## Requisitos (Ubuntu)

```bash
sudo apt update
sudo apt install build-essential cmake git python3 python3-venv
```

## Compilar

Na raiz do projeto:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

## Testar

```bash
ctest --test-dir build --output-on-failure
```

## Executar a meta-heurística

Formato:

```text
./build/metaheuristic <problema> <k> [execucoes] [iteracoes] [semente]
```

Exemplos:

```bash
./build/metaheuristic 4 3 30 100 42
./build/metaheuristic 11 3 30 100 42
```

`problema` é `4` (GTOC4) ou `11` (GTOC11). `k` é o número de alvos depois
do corpo inicial, incluindo o rendezvous terminal. Portanto, flybys antes do
rendezvous = `k - 1`. Os dados são localizados a partir do caminho do motor DP,
independentemente da pasta atual do terminal.

Resultados novos são salvos em `results/raw/results_GTOC*_k*/`.

## Varredura de parâmetros

```bash
bash experiments/run_k_sweep.sh 4 2 10 30 100 42
```

A ordem dos argumentos é: problema, k mínimo, k máximo, execuções por k,
iterações e semente-base. Logs da varredura ficam em `results/raw/sweeps/`.

## Benchmark da sequência fixa do artigo

```bash
./build/article_sequence_benchmark
```

Gera CSV e TXT em `results/raw/`. Ter o mesmo número de flybys não prova que
os IDs da sequência sejam os mesmos do artigo; confira a sequência completa
antes de chamar o resultado de reprodução direta.

## Validar a DP incremental

Execute primeiro uma busca bem-sucedida para o problema/k desejado. Depois:

```bash
./build/validate_incremental_dp 4 3
```

O exemplo usa a melhor sequência salva em `results/raw/results_GTOC4_k3/`.

## Gerar tabelas e gráficos

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r analysis/requirements.txt
python analysis/analyze_results.py
```

Os arquivos são gerados em `results/analysis/`: CSVs agregados, gráficos PNG
e `RELATORIO_ANALISE.md`. Os valores históricos antigos ficam separados em
`analysis/data/`, não embutidos no script.

## Comparação com o artigo

O Caso 1 impulsivo do artigo usa uma sequência predefinida de 48 flybys e
1 rendezvous. Uma rota encontrada pela sua meta-heurística pode ter outra
quantidade e ordem de encontros. Portanto, não compare diretamente o ΔV
de missões diferentes como se fossem equivalentes.

Compare a DP diretamente apenas com a mesma sequência de IDs e as mesmas
condições. Para avaliar a meta-heurística, use taxa de viabilidade, distribuição
do ΔV, convergência, avaliações da DP e tempo. Tempos em hardwares diferentes
não são um ranking justo.

## Resultados anteriores

Resultados históricos legíveis foram preservados em `results/archive/`.
Novas execuções ficam em `results/raw/`, ignorada pelo Git para evitar que
arquivos de execução e logs temporários poluam o repositório.

# Guia rápido (para quem for rodar o código)

## 1. Preparar (uma vez)

```bash
git clone --branch Gustavo https://github.com/Isabeautiful/Inteligencia-Computacional-Trabalho-2.git
cd Inteligencia-Computacional-Trabalho-2
sudo apt install build-essential cmake git python3 python3-pip
pip install -r analysis/requirements.txt
```

## 2. Compilar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build          # os 2 testes devem passar
```

## 3. Rodar

**Teste rápido** (alguns minutos, só para ver funcionando):

```bash
PRESET=rapido CASOS="4:49" bash experiments/run_comparison.sh 2 20 42
```

**Experimento completo** (1 a 2 horas, estimativa; varia com o computador):

```bash
rm -rf results/raw results/analysis
bash experiments/run_comparison.sh 5 100 42       # trials, iterações, semente
```

O script roda a âncora, os três métodos (híbrido adaptativo, híbrido de janela fixa e aleatório)
nos casos GTOC4 k=49, GTOC11 k=35 e GTOC11 k=40, e gera tabelas e gráficos no final.

## 4. Ver os resultados

Abra `results/analysis/RELATORIO.md`. Arquivos principais:

| Arquivo | O que mostra |
|---|---|
| `tabela_principal.csv` / `.md` | ΔV de cada método e razão até a referência |
| `tabela_diagnostico_sa.csv` | ganho do Tabu/SA, movimentos aceitos, reaquecimentos |
| `02_razao_referencia.png` | distância até a referência (escala log) |
| `04_ancora.png` | a mesma sequência de referência em cada configuração de DP |
| `05_distribuicao_*.png` | variabilidade entre trials |
| `07_etapas_da_busca.png` | onde o ΔV cai: sorteio, depois do Beam, depois do Tabu/SA |

Para refazer só tabelas e gráficos, sem repetir os experimentos: `python3 analysis/analyze_results.py`.

## 5. Resultados obtidos (5 trials, 100 iterações, semente 42)

| Caso | Referência (m/s) | Híbrido adaptativo (m/s) | Razão | Aleatório |
|---|---|---|---|---|
| GTOC4 k=49 | 26.167 | 108.997 | 4,2× | ≈ 80× |
| GTOC11 k=35 | 13.945 | 92.352 | 6,6× | ≈ 65× |
| GTOC11 k=40 | 16.497 | 118.735 | 7,2× | ≈ 98× |

Leitura dos resultados:

1. O híbrido é de 10× a 19× melhor que sortear rotas com o mesmo orçamento de avaliações.
2. A janela adaptativa foi a melhor nos três casos.
3. O Beam faz a maior parte do trabalho. O Tabu/SA melhora cerca de 10% a solução no GTOC11 e cerca de 1% no GTOC4.
4. A DP usada na busca superestima muito o ΔV (ver `04_ancora.png`), então a distância até a referência é um limite superior.
5. As sequências do trabalho e da referência não são as mesmas; a razão não é uma comparação entre missões equivalentes.

## 6. Problemas comuns

| Problema | Solução |
|---|---|
| `cmake: command not found` | `sudo apt install cmake` |
| `ModuleNotFoundError` | `pip install -r analysis/requirements.txt` |
| `Falta build/metaheuristic` | refazer o passo 2 |
| Resultados misturados | `rm -rf results/raw results/analysis` e rodar de novo |

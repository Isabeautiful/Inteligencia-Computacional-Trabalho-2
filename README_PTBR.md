# Busca Tabu + Simulated Annealing para Multi-Flyby (C++)

Esta pasta contem uma implementacao em C++ da estrategia descrita no PDF e uma integracao com a DP bi-impulsiva do repositorio `zhong-zh15/Multi_Flyby_Dynamic_Programming`.

## O que foi implementado

- Solucao representada por uma sequencia ordenada de IDs. O corpo inicial e fixo (`-3` no GTOC4 e `-2` no GTOC11); os asteroides escolhidos nao se repetem.
- Quantidade de asteroides fixa por execucao. Para comparar a quantidade visitada, execute o programa para varios valores de `k` ou use `run_sweep.sh`.
- Avaliacao de cada sequencia pela funcao `DP_flyby_Lambert_iter` do repositorio. A busca usa uma malha temporal inicial; somente a melhor sequencia e refinada ao final.
- Construcao gulosa: em cada etapa, amostra candidatos ainda nao usados, avalia os prefixos pela DP e escolhe o prefixo viavel de menor ΔV.
- Busca Tabu hibrida com Simulated Annealing: movimentos `swap`, `relocate` e `2-opt`; lista tabu com movimento inverso; criterio de aspiracao; aceitacao `exp(-Δ/T)` e resfriamento.
- Cache de avaliacoes por sequencia, para evitar chamar a DP novamente para a mesma ordem.
- Relatorios CSV da evolucao, resumo por execucao e arquivo com a melhor sequencia, epocas e ΔV por etapa.

## Instalar no repositorio original

No Ubuntu, instale as ferramentas de compilacao (caso ainda nao estejam instaladas):

```bash
sudo apt update
sudo apt install build-essential cmake git
```

1. Clone o repositorio original com os dados:

   ```bash
   git clone --recursive https://github.com/zhong-zh15/Multi_Flyby_Dynamic_Programming
   cd Multi_Flyby_Dynamic_Programming
   ```

2. Copie para a raiz do repositorio os arquivos `CMakeLists.txt`, `apply_integration_patch.cpp`, `run_sweep.sh` e a pasta `src/` desta entrega. Nao substitua a pasta `code/` original.

3. Aplique as pequenas alteracoes de integracao na DP:

   ```bash
   g++ -std=c++17 -O2 apply_integration_patch.cpp -o apply_integration_patch
   ./apply_integration_patch
   ```

   Para desfazer a integracao, restaure os arquivos `*.pre_tabu_sa.bak` criados em `code/src/`.
   O utilitario C++ altera os arquivos `code/src/DP_flyby_2impulse.h`, `code/src/DP_flyby_2impulse.cpp`, `code/src/DP_flyby_2impulse_user_function.h` e `code/src/DP_flyby_2impulse_user_function.cpp`. Ele valida todos os trechos antes de gravar, cria backups `.pre_tabu_sa.bak` e interrompe caso encontre uma versao diferente do repositorio.

4. Compile. O diretorio de build fica dentro de `code/` para que os caminhos relativos de entrada do projeto original (`../input/...`) continuem funcionando:

   ```bash
   cmake -S . -B code/build_meta
   cmake --build code/build_meta -j
   ```

5. Execute a partir do diretorio de build:

   ```bash
   cd code/build_meta
   ./metaheuristic 4 5 10 100 42
   ```

   O exemplo executa GTOC4 com 5 asteroides visitados, 10 execucoes independentes, 100 iteracoes por execucao e semente-base 42.

## Argumentos

```text
./metaheuristic <4|11> <quantidade_ast> [execucoes=10] [iteracoes=100] [semente=42]
```

- `4`: GTOC4; corpo inicial `-3`; conjunto candidato com 1.436 asteroides.
- `11`: GTOC11; corpo inicial `-2`; conjunto candidato com 83.453 asteroides.
- `quantidade_ast`: numero fixo de asteroides que a execucao tentara visitar.
- `execucoes`: numero de reinicios independentes (sementes diferentes).
- `iteracoes`: iteracoes da Busca Tabu/SA por execucao.
- `semente`: semente-base do gerador aleatorio.

Para comparar quantidades diferentes automaticamente, a partir de `code/build_meta` execute, por exemplo:

```bash
../../run_sweep.sh 4 3 8 10 100 42
```

Isso testa `k=3,4,...,8`. Cada quantidade gera sua propria pasta `results_GTOC4_kN`.

## Arquivos gerados

Para cada `k`, o programa cria `results_GTOC4_kN/` ou `results_GTOC11_kN/` com:

- `trial_N_metrics.csv`: temperatura, ΔV atual, melhor ΔV, aceitacao, aspiracao e total acumulado de avaliacoes DP por iteracao.
- `runs_summary.csv`: resultado de cada reinicio, semente, origem temporal, viabilidade, ΔV, contagem de avaliacoes DP, acertos de cache e tempo de execucao em segundos.
- `best_solution.txt`: melhor sequencia encontrada, ΔV refinado e epoca/ΔV de cada etapa.

## Decisoes de integracao e limitacoes importantes

1. **A DP original nao recebia uma sequencia arbitraria no caso GTOC11.** O arquivo `DP_flyby_2impulse_user_function.cpp` procurava a sequencia exata dentro de uma lista de rotas predefinidas. O modo metaheuristico acrescentado usa janelas temporais gerais para permitir que a busca reordene IDs. A DP orbital (Lambert, calculo de ΔV e limites entre encontros) continua sendo chamada para avaliar a rota.
2. **GTOC11 exige validacao cientifica adicional.** As rotas predefinidas do repositorio possuem limites maximos de epoca associados a cada estagio. Para permitir permutacoes arbitrarias, esta primeira integracao usa o horizonte global da missao e o limite de ate dois anos entre encontros; ela nao reproduz todos os limites de epoca especificos das rotas predefinidas. Portanto, resultados GTOC11 deste modo devem ser tratados como experimentais ate que esses limites sejam generalizados por asteroide/estagio conforme a formulacao completa da instancia.
3. Os operadores especificados no PDF mudam a ordem, mas preservam o conjunto de asteroides da solucao. Para explorar subconjuntos diferentes, a implementacao usa construcoes gulosas e reinicios independentes com amostragens aleatorias diferentes.
4. A quantidade de asteroides e fixa dentro de cada execucao. Comparar `k` diferentes permite observar a maior quantidade para a qual a heuristica encontrou uma rota viavel. Como e uma metaheuristica, nao encontrar rota para um `k` nao prova matematicamente que ela seja impossivel.
5. As configuracoes iniciais (12 candidatos gulosos, 6 vizinhos por iteracao, malha temporal inicial de 9 pontos, temperatura 250 m/s, resfriamento 0,97, tenure 12) sao parametros de partida, nao valores otimos. Devem ser calibrados com execucoes preliminares, como o PDF solicita.
6. O codigo da DP do repositorio usa estado global e nao e thread-safe; por isso as avaliacoes sao sequenciais, nao paralelas.

## Nota sobre validacao

O motor C++ da metaheuristica foi compilado e testado com um avaliador substituto para verificar a construcao de sequencias, os movimentos e o fluxo da busca. A compilacao/execucao orbital completa deve ser feita no clone do repositorio original, com os arquivos `code/input/GTOC4_data.txt` e `code/input/Candidate_Asteroids.txt`. A entrega nao afirma ter produzido uma solucao orbital valida sem essa execucao integrada.

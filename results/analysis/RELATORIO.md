# Resultados: Beam + Busca Tabu + SA × DP de Zhong Zhang

## Tabela principal

| Problema | k | Método | Viáveis | ΔV busca (mediana, m/s) | ΔV refinado (melhor, m/s) | ΔV ref. Zhong (mediana, m/s) | Razão vs ref. | Avaliações DP | Tempo (s) |
|---|---|---|---|---|---|---|---|---|---|
| GTOC11 | 35 | Aleatório (mesmo orçamento) | 5/5 | 4,099,670 | 906,290 | 13,945 | 65.0x | 51,248 | 123.4 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 249,603 | 100,527 | 13,945 | 7.2x | 48,632 | 74.5 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 179,914 | 125,692 | 13,945 | 9.0x | 48,788 | 65.9 |
| GTOC11 | 40 | Aleatório (mesmo orçamento) | 5/5 | 4,777,055 | 1,622,121 | 16,497 | 98.3x | 58,433 | 105.1 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 299,812 | 125,897 | 16,497 | 7.6x | 55,636 | 45.3 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 241,688 | 197,428 | 16,497 | 12.0x | 55,517 | 61.9 |
| GTOC4 | 49 | Aleatório (mesmo orçamento) | 5/5 | 5,746,999 | 2,099,930 | 26,167 | 80.2x | 283,085 | 9.9 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 289,541 | 108,997 | 26,167 | 4.2x | 266,784 | 12.7 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 334,471 | 237,765 | 26,167 | 9.1x | 268,246 | 78.5 |

**Como ler:** *ΔV busca* é o custo na DP barata usada durante a busca; *ΔV refinado* é o melhor lote depois do refinamento final; *Razão vs ref.* divide o ΔV refinado pela mediana da DP de Zhong para trajetórias do mesmo tamanho. As sequências **não são as mesmas**: a razão mede o quão longe a busca ficou da referência, não uma comparação direta entre missões equivalentes.

## O híbrido ganha do sorteio?

- GTOC11 k=35: Híbrido Beam+Tabu+SA (janela adaptativa) é 9.0x melhor que Aleatório (mesmo orçamento) (100,527 vs 906,290 m/s; ~48,632 vs ~51,248 avaliações da DP).
- GTOC11 k=35: Híbrido Beam+Tabu+SA (janela fixa) é 7.2x melhor que Aleatório (mesmo orçamento) (125,692 vs 906,290 m/s; ~48,788 vs ~51,248 avaliações da DP).
- GTOC11 k=40: Híbrido Beam+Tabu+SA (janela adaptativa) é 12.9x melhor que Aleatório (mesmo orçamento) (125,897 vs 1,622,121 m/s; ~55,636 vs ~58,433 avaliações da DP).
- GTOC11 k=40: Híbrido Beam+Tabu+SA (janela fixa) é 8.2x melhor que Aleatório (mesmo orçamento) (197,428 vs 1,622,121 m/s; ~55,517 vs ~58,433 avaliações da DP).
- GTOC4 k=49: Híbrido Beam+Tabu+SA (janela adaptativa) é 19.3x melhor que Aleatório (mesmo orçamento) (108,997 vs 2,099,930 m/s; ~266,784 vs ~283,085 avaliações da DP).
- GTOC4 k=49: Híbrido Beam+Tabu+SA (janela fixa) é 8.8x melhor que Aleatório (mesmo orçamento) (237,765 vs 2,099,930 m/s; ~268,246 vs ~283,085 avaliações da DP).

## Diagnóstico do Tabu/SA

| Problema | k | Método | Ganho do Tabu/SA (%) | Piores aceitos | Reaquecimentos | T0 (m/s) | Vizinhos viáveis (%) |
|---|---|---|---|---|---|---|---|
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela adaptativa) | 0.0 | 50.0 | 8.0 | 810,343 | 100 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela fixa) | 0.0 | 47.6 | 8.0 | 220,196 | 100 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela adaptativa) | 0.0 | 45.4 | 8.0 | 420,162 | 100 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela fixa) | 0.0 | 52.4 | 8.0 | 257,450 | 100 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela adaptativa) | 0.0 | 50.0 | 8.0 | 485,500 | 100 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela fixa) | 0.0 | 53.2 | 8.0 | 572,846 | 100 |

*Ganho do Tabu/SA* = quanto o melhor ΔV da busca cai desde a 1ª iteração (solução do Beam) até o fim. Valores baixos mostram que quem faz o trabalho é o Beam.

## Âncora da DP

A mesma sequência de referência (GTOC4, 50 etapas) em cada configuração:

| Configuração | Pontos de tempo | Melhor ΔV (m/s) |
|---|---|---|
| original_dp | 31 | 25,210 |
| original_dp_sem_refino | 31 | 228,370 |
| fixa_origem_ref | 7 | 7,785,539 |
| fixa_origem_ref | 15 | 7,785,539 |
| fixa_origem_ref | 31 | 7,785,539 |
| adaptativa_origem_ref | 7 | 4,631,496 |
| adaptativa_origem_ref | 15 | 4,533,429 |
| adaptativa_origem_ref | 31 | 4,351,357 |
| janela_fixa | 7 | 6,967,511 |
| janela_fixa | 15 | 4,826,866 |
| janela_fixa | 21 | 3,956,496 |
| janela_fixa | 31 | 2,724,895 |
| janela_adaptativa | 7 | 7,765,754 |
| janela_adaptativa | 15 | 7,009,059 |
| janela_adaptativa | 21 | 6,219,646 |
| janela_adaptativa | 31 | 6,485,958 |

Se a DP de busca dá ΔV muito maior que a DP original para a mesma sequência, a diferença vem da avaliação (janela de tempo e grade), não da meta-heurística.

## Arquivos
- `tabela_principal.csv`, `tabela_ancora.csv`
- `01_deltav_*.png`, `02_razao_referencia.png`, `03_convergencia_*.png`, `04_ancora.png`, `05_distribuicao_*.png`, `06_ganho_tabu_sa.png`
- `tabela_diagnostico_sa.csv`

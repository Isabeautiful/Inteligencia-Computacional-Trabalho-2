# Resultados: Beam + Busca Tabu + SA × DP de Zhong Zhang

## Tabela principal

| Problema | k | Método | Viáveis | ΔV busca (mediana, m/s) | ΔV refinado (melhor, m/s) | ΔV ref. Zhong (mediana, m/s) | Razão vs ref. | Avaliações DP | Tempo (s) |
|---|---|---|---|---|---|---|---|---|---|
| GTOC11 | 35 | Aleatório (mesmo orçamento) | 5/5 | 4,099,670 | 906,290 | 13,945 | 65.0x | 54,533 | 113.3 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 242,594 | 92,352 | 13,945 | 6.6x | 51,463 | 79.6 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 173,265 | 123,311 | 13,945 | 8.8x | 51,677 | 76.1 |
| GTOC11 | 40 | Aleatório (mesmo orçamento) | 5/5 | 4,777,055 | 1,622,121 | 16,497 | 98.3x | 61,737 | 104.1 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 255,784 | 118,735 | 16,497 | 7.2x | 58,636 | 46.5 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 238,525 | 185,436 | 16,497 | 11.2x | 58,447 | 73.9 |
| GTOC4 | 49 | Aleatório (mesmo orçamento) | 5/5 | 5,746,999 | 2,099,930 | 26,167 | 80.2x | 286,387 | 9.4 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela adaptativa) | 5/5 | 289,541 | 108,997 | 26,167 | 4.2x | 269,268 | 11.5 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela fixa) | 5/5 | 334,471 | 237,765 | 26,167 | 9.1x | 270,825 | 82.3 |

**Como ler:** *ΔV busca* é o custo na DP barata usada durante a busca; *ΔV refinado* é o melhor lote depois do refinamento final; *Razão vs ref.* divide o ΔV refinado pela mediana da DP de Zhong para trajetórias do mesmo tamanho. As sequências **não são as mesmas**: a razão mede o quão longe a busca ficou da referência, não uma comparação direta entre missões equivalentes.

## O híbrido ganha do sorteio?

- GTOC11 k=35: Híbrido Beam+Tabu+SA (janela adaptativa) é 9.8x melhor que Aleatório (mesmo orçamento) (92,352 vs 906,290 m/s; ~51,463 vs ~54,533 avaliações da DP).
- GTOC11 k=35: Híbrido Beam+Tabu+SA (janela fixa) é 7.3x melhor que Aleatório (mesmo orçamento) (123,311 vs 906,290 m/s; ~51,677 vs ~54,533 avaliações da DP).
- GTOC11 k=40: Híbrido Beam+Tabu+SA (janela adaptativa) é 13.7x melhor que Aleatório (mesmo orçamento) (118,735 vs 1,622,121 m/s; ~58,636 vs ~61,737 avaliações da DP).
- GTOC11 k=40: Híbrido Beam+Tabu+SA (janela fixa) é 8.7x melhor que Aleatório (mesmo orçamento) (185,436 vs 1,622,121 m/s; ~58,447 vs ~61,737 avaliações da DP).
- GTOC4 k=49: Híbrido Beam+Tabu+SA (janela adaptativa) é 19.3x melhor que Aleatório (mesmo orçamento) (108,997 vs 2,099,930 m/s; ~269,268 vs ~286,387 avaliações da DP).
- GTOC4 k=49: Híbrido Beam+Tabu+SA (janela fixa) é 8.8x melhor que Aleatório (mesmo orçamento) (237,765 vs 2,099,930 m/s; ~270,825 vs ~286,387 avaliações da DP).

## Diagnóstico do Tabu/SA

| Problema | k | Método | Ganho do Tabu/SA (%) | Piores aceitos | Reaquecimentos | T0 (m/s) | Vizinhos viáveis (%) |
|---|---|---|---|---|---|---|---|
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela adaptativa) | 9.9 | 10.4 | 5.2 | 6,548 | 100 |
| GTOC11 | 35 | Híbrido Beam+Tabu+SA (janela fixa) | 3.8 | 13.6 | 6.2 | 5,293 | 100 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela adaptativa) | 10.4 | 15.2 | 5.8 | 8,312 | 100 |
| GTOC11 | 40 | Híbrido Beam+Tabu+SA (janela fixa) | 4.7 | 13.6 | 5.6 | 7,328 | 100 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela adaptativa) | 1.1 | 4.0 | 7.6 | 8,203 | 99 |
| GTOC4 | 49 | Híbrido Beam+Tabu+SA (janela fixa) | 0.7 | 4.8 | 7.8 | 10,119 | 99 |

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
- `01_deltav_*.png`, `02_razao_referencia.png`, `03_convergencia_*.png`, `04_ancora.png`, `05_distribuicao_*.png`, `06_ganho_tabu_sa.png`, `07_etapas_da_busca.png`
- `tabela_diagnostico_sa.csv`

# Referência DP — Zhong Zhang

Arquivo de dados: `zhong_zh15_reference_dp.csv`.

Fonte: [zhong-zh15/Multi_Flyby_Dynamic_Programming](https://github.com/zhong-zh15/Multi_Flyby_Dynamic_Programming), arquivo `code/bin/DP_result.txt` na árvore `main` consultada em 05/12/2026.

## Conteúdo extraído

- **GTOC11:** 11 registros de saída DP que correspondem a 10 sequências distintas. A sequência `GTOC11-M01` aparece duas vezes no TXT, com ΔV de 13.944,823 m/s e 14.261,473 m/s. Os dois registros são mantidos para rastreabilidade; as estatísticas por trajetória usam o menor valor para M01.
- **GTOC4:** a mesma sequência e o mesmo ΔV (26.167,447 m/s) aparecem quatro vezes no TXT. O CSV guarda um único registro para a trajetória e informa `identical_output_copies=4`.

As sequências são mantidas como IDs separados por `;`. `stage_count` inclui o corpo inicial. `target_count_after_initial` é `stage_count - 1`.

## Cuidados metodológicos

Esses valores são referências de programação dinâmica para sequências específicas, não resultados de uma busca feita com a mesma meta-heurística. Uma rota encontrada pela meta-heurística pode ter outra sequência ou quantidade de etapas. Nesse caso, comparar somente o ΔV é contextual, não uma comparação de qualidade entre missões equivalentes.

Mesmo quando os IDs da sequência coincidem, uma comparação direta exige verificar também épocas, janelas temporais, malha, condições terminais e demais configurações da DP. Por isso, o relatório não marca nenhuma comparação direta como válida automaticamente.

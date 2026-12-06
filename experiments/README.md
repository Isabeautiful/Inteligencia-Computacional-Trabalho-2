# Experimentos

- `run_comparison.sh`: roda TUDO (âncora + híbrido adaptativo + híbrido janela fixa + baseline aleatório) e chama a análise.
- `anchor_reference_sequence.cpp`: avalia a MESMA sequência de referência (GTOC4) em várias configurações da DP.
- `run_k_sweep.sh`: varre uma faixa de k só com o método principal.
- `benchmark_article_sequence.cpp`: reproduz a sequência GTOC4 fixa com a DP original (25.210 m/s).
- `validate_incremental_dp.cpp`: confere a DP incremental contra a DP completa
  (`validate_incremental_dp <problema> <k> [rotulo]`, rótulo padrão `hibrido_adaptativa`).

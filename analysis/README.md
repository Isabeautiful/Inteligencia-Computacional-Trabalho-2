# Análise dos resultados

Depois de rodar os experimentos (`experiments/run_comparison.sh`):

```bash
pip install -r analysis/requirements.txt
python analysis/analyze_results.py
```

Lê `results/raw/<método>/results_GTOC*_k*/` e `benchmarks/zhong_zh15_reference_dp.csv`.
Gera em `results/analysis/`: `RELATORIO.md`, `tabela_principal.csv/.md`, `tabela_ancora.csv`,
`01_deltav_*.png`, `02_razao_referencia.png`, `03_convergencia_*.png`, `04_ancora.png`.
Todos os ΔV nos gráficos usam escala logarítmica.

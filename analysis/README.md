# Análise dos resultados atuais

`analyze_results.py` lê os arquivos gerados em `results/raw/`, filtra a versão declarada em `src/main_metaheuristic.cpp` e compara os lotes com `benchmarks/zhong_zh15_reference_dp.csv`.

Não carrega `analysis/data/historical_*.csv`, não percorre `results/archive/` e não usa referências de artigos. Os dados antigos continuam preservados, mas ficam fora das estatísticas e gráficos. As métricas por iteração só entram quando o respectivo `trial` aparece no `runs_summary.csv` da versão atual.

Execute na raiz do projeto:

```bash
python analysis/analyze_results.py
```

Os relatórios, CSVs e gráficos são salvos em `results/analysis/`. Consulte `RELATORIO_ANALISE.md` para os cuidados ao comparar trajetórias diferentes.

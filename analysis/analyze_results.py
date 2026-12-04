#!/usr/bin/env python3
# Lê os CSVs experimentais e gera estatísticas, tabelas, gráficos e relatório.
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd


def read_csvs(paths: list[Path]) -> pd.DataFrame:
    frames = []
    for path in paths:
        try:
            df = pd.read_csv(path)
            df["source_file"] = str(path)
            frames.append(df)
        except Exception as exc:
            print(f"Aviso: não consegui ler {path}: {exc}", file=sys.stderr)
    return pd.concat(frames, ignore_index=True, sort=False) if frames else pd.DataFrame()


def load_runs(root: Path, historical_file: Path) -> pd.DataFrame:
    current = read_csvs(sorted(root.glob("results_GTOC*_k*/runs_summary.csv")))
    historical = pd.read_csv(historical_file) if historical_file.exists() else pd.DataFrame()
    frames = [x for x in (historical, current) if not x.empty]
    if not frames:
        return pd.DataFrame()
    df = pd.concat(frames, ignore_index=True, sort=False)
    for col in ["k", "feasible", "search_delta_v_m_s", "runtime_seconds",
                "dp_evaluations", "cache_hits", "dp_transition_evaluations"]:
        if col in df:
            df[col] = pd.to_numeric(df[col], errors="coerce")
    return df


def summarize_runs(runs: pd.DataFrame) -> pd.DataFrame:
    if runs.empty:
        return pd.DataFrame()
    rows = []
    keys = [c for c in ["problem", "algorithm_version", "k"] if c in runs.columns]
    for group_key, group in runs.groupby(keys, dropna=False):
        if not isinstance(group_key, tuple):
            group_key = (group_key,)
        row = dict(zip(keys, group_key))
        feasible_col = group["feasible"] if "feasible" in group else pd.Series(0, index=group.index)
        feasible = group[feasible_col.fillna(0).astype(float) == 1]
        dv = pd.to_numeric(feasible.get("search_delta_v_m_s", pd.Series(dtype=float)),
                           errors="coerce").dropna()
        n = len(group)
        row.update({
            "trials": n,
            "feasible_trials": int(len(feasible)),
            "feasibility_rate": float(len(feasible) / n) if n else float("nan"),
            "dv_mean_search_m_s": float(dv.mean()) if len(dv) else float("nan"),
            "dv_median_search_m_s": float(dv.median()) if len(dv) else float("nan"),
            "dv_std_search_m_s": float(dv.std(ddof=1)) if len(dv) > 1 else float("nan"),
            "dv_min_search_m_s": float(dv.min()) if len(dv) else float("nan"),
            "dv_max_search_m_s": float(dv.max()) if len(dv) else float("nan"),
        })
        for col in ["runtime_seconds", "dp_evaluations", "cache_hits", "dp_transition_evaluations"]:
            if col in group:
                row[col + "_mean"] = pd.to_numeric(group[col], errors="coerce").mean()
        rows.append(row)
    return pd.DataFrame(rows)


def load_batches(root: Path, historical_file: Path) -> pd.DataFrame:
    current = read_csvs(sorted(root.glob("results_GTOC*_k*/batch_summary.csv")))
    historical = pd.read_csv(historical_file) if historical_file.exists() else pd.DataFrame()
    frames = [x for x in (historical, current) if not x.empty]
    return pd.concat(frames, ignore_index=True, sort=False) if frames else pd.DataFrame()


def load_iteration_metrics(root: Path) -> pd.DataFrame:
    frames = []
    for path in sorted(root.glob("results_GTOC*_k*/trial_*_metrics.csv")):
        try:
            df = pd.read_csv(path)
            match = re.match(r"results_(GTOC\d+)_k(\d+)", path.parent.name)
            if match:
                df["problem"] = match.group(1)
                df["k"] = int(match.group(2))
                trial_match = re.search(r"trial_(\d+)", path.stem)
                df["trial"] = int(trial_match.group(1)) if trial_match else None
                frames.append(df)
        except Exception as exc:
            print(f"Aviso: não consegui ler {path}: {exc}", file=sys.stderr)
    return pd.concat(frames, ignore_index=True, sort=False) if frames else pd.DataFrame()


def save_plot(path: Path) -> None:
    plt.tight_layout()
    plt.savefig(path, dpi=170, bbox_inches="tight")
    plt.close()


def create_plots(runs: pd.DataFrame, summary: pd.DataFrame, batches: pd.DataFrame,
                 metrics: pd.DataFrame, article_table: pd.DataFrame, out: Path) -> None:
    plots = out / "graficos"
    plots.mkdir(parents=True, exist_ok=True)

    if not runs.empty and {"algorithm_version", "k", "search_delta_v_m_s"} <= set(runs.columns):
        means = (runs.dropna(subset=["search_delta_v_m_s"])
                 .groupby(["algorithm_version", "k"])["search_delta_v_m_s"].mean().reset_index())
        fig, ax = plt.subplots(figsize=(9, 5))
        for version, group in means.groupby("algorithm_version"):
            ax.plot(group["k"], group["search_delta_v_m_s"], marker="o", label=version)
        ax.set(xlabel="k (alvos incluindo rendezvous; flybys = k − 1)",
               ylabel="ΔV médio na busca (m/s)", title="Qualidade média por versão e configuração")
        ax.legend()
        save_plot(plots / "01_dv_medio_por_versao.png")

        for k, group in runs.groupby("k"):
            data, labels = [], []
            for version, vg in group.groupby("algorithm_version"):
                values = pd.to_numeric(vg["search_delta_v_m_s"], errors="coerce").dropna().to_numpy()
                if len(values):
                    data.append(values)
                    labels.append(str(version))
            if data:
                fig, ax = plt.subplots(figsize=(max(7, len(labels) * 1.4), 5))
                ax.boxplot(data, tick_labels=labels, showmeans=True)
                ax.set(ylabel="ΔV por execução na busca (m/s)",
                       title=f"Distribuição do ΔV — k={int(k)}")
                ax.tick_params(axis="x", rotation=15)
                save_plot(plots / f"02_boxplot_k{int(k)}.png")

        if "feasibility_rate" in summary:
            fig, ax = plt.subplots(figsize=(9, 5))
            for version, group in summary.groupby("algorithm_version"):
                ax.plot(group["k"], group["feasibility_rate"] * 100,
                        marker="o", label=version)
            ax.set(xlabel="k", ylabel="Execuções viáveis (%)",
                   title="Taxa de viabilidade por versão")
            ax.set_ylim(0, 100)
            ax.legend()
            save_plot(plots / "03_taxa_viabilidade.png")

    if not batches.empty and {"algorithm_version", "k"} <= set(batches.columns):
        for column, ylabel, title, filename in [
            ("best_delta_v_refined_m_s", "Melhor ΔV refinado (m/s)",
             "Melhor solução refinada por lote", "04_melhor_dv_refinado.png"),
            ("total_runtime_seconds", "Tempo do lote (s)",
             "Tempo total por lote", "05_tempo_por_lote.png"),
            ("dp_sequence_evaluations_including_refinement", "Avaliações da DP",
             "Avaliações da DP por lote", "06_avaliacoes_dp.png"),
        ]:
            if column not in batches:
                continue
            fig, ax = plt.subplots(figsize=(9, 5))
            for version, group in batches.groupby("algorithm_version"):
                values = pd.to_numeric(group[column], errors="coerce")
                ax.plot(group["k"], values, marker="o", label=version)
            ax.set(xlabel="k (alvos incluindo rendezvous; flybys = k − 1)",
                   ylabel=ylabel, title=title)
            ax.legend()
            save_plot(plots / filename)

    if not metrics.empty and {"iteration", "best_delta_v_m_s"} <= set(metrics.columns):
        metrics["iteration"] = pd.to_numeric(metrics["iteration"], errors="coerce")
        metrics["best_delta_v_m_s"] = pd.to_numeric(metrics["best_delta_v_m_s"], errors="coerce")
        convergence = (metrics.dropna(subset=["iteration", "best_delta_v_m_s"])
                       .groupby(["problem", "k", "iteration"])["best_delta_v_m_s"]
                       .agg(["mean", "std", "count"]).reset_index())
        convergence.to_csv(out / "convergencia_por_iteracao.csv", index=False)
        for (problem, k), group in convergence.groupby(["problem", "k"]):
            fig, ax = plt.subplots(figsize=(8, 5))
            ax.plot(group["iteration"], group["mean"], label="Média do melhor ΔV")
            spread = group["std"].fillna(0)
            ax.fill_between(group["iteration"], group["mean"] - spread,
                            group["mean"] + spread, alpha=0.2, label="±1 desvio-padrão")
            ax.set(xlabel="Iteração", ylabel="Melhor ΔV acumulado (m/s)",
                   title=f"Convergência — {problem}, k={int(k)}")
            ax.legend()
            save_plot(plots / f"07_convergencia_{problem}_k{int(k)}.png")

    if not article_table.empty:
        needed = {"step_size_days", "fixed_step_delta_v_m_s", "adaptive_delta_v_m_s"}
        if needed <= set(article_table.columns):
            fig, ax = plt.subplots(figsize=(8, 5))
            ax.plot(article_table["step_size_days"], article_table["fixed_step_delta_v_m_s"],
                    marker="o", label="Artigo: passo fixo")
            ax.plot(article_table["step_size_days"], article_table["adaptive_delta_v_m_s"],
                    marker="s", label="Artigo: refinamento adaptativo")
            ax.set_xscale("log", base=2)
            ax.invert_xaxis()
            ax.set(xlabel="Passo temporal inicial (dias)", ylabel="ΔV (m/s)",
                   title="Artigo — sensibilidade ao passo temporal")
            ax.legend()
            save_plot(plots / "08_artigo_sensibilidade_passo.png")


def make_report(out: Path, summary: pd.DataFrame, batches: pd.DataFrame) -> None:
    lines = [
        "# Relatório de análise — Multi-Flyby",
        "",
        "## Como interpretar os resultados",
        "",
        "O parâmetro `k` representa o número de alvos depois do corpo inicial, incluindo o rendezvous. "
        "Assim, flybys antes do rendezvous = `k - 1`.",
        "",
        "O ΔV em `runs_summary.csv` é medido durante a busca; `batch_summary.csv` registra o "
        "melhor resultado depois do refinamento final.",
        "",
        "## Estatísticas por versão e k",
        "",
    ]
    lines.append("Nenhum `runs_summary.csv` foi encontrado." if summary.empty
                 else summary.to_string(index=False))
    lines += ["", "## Melhor resultado refinado por lote", ""]
    if batches.empty:
        lines.append("Nenhum `batch_summary.csv` foi encontrado.")
    else:
        cols = [c for c in ["algorithm_version", "problem", "k", "flybys_before_rendezvous",
                            "trials", "feasible_trials", "best_delta_v_refined_m_s",
                            "dp_sequence_evaluations_including_refinement", "total_runtime_seconds"]
                if c in batches.columns]
        lines.append(batches[cols].to_string(index=False))
    lines += [
        "",
        "## Comparação com o artigo",
        "",
        "O Caso 1 do artigo usa uma sequência impulsiva fixa com 48 flybys e 1 rendezvous. "
        "O ΔV de outra rota, com outra quantidade ou ordem de encontros, não é uma comparação "
        "direta. Para validar a DP, confira a mesma sequência de IDs, condições temporais, "
        "modelo e refinamento. Tempos de computadores diferentes também não são diretamente comparáveis.",
        "",
        "Os resultados históricos anteriores foram separados em `analysis/data/` e identificados "
        "como valores transcritos de logs antigos; não são novas execuções.",
    ]
    (out / "RELATORIO_ANALISE.md").write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Analisa experimentos Multi-Flyby.")
    parser.add_argument("--root", default="results/raw",
                        help="Pasta que contém results_GTOC*_k*/")
    parser.add_argument("--out", default="results/analysis",
                        help="Pasta de saída dos relatórios e gráficos")
    args = parser.parse_args()

    project_root = Path(__file__).resolve().parents[1]
    root_arg = Path(args.root)
    out_arg = Path(args.out)
    root = root_arg.resolve() if root_arg.is_absolute() else (project_root / root_arg).resolve()
    out = out_arg.resolve() if out_arg.is_absolute() else (project_root / out_arg).resolve()
    out.mkdir(parents=True, exist_ok=True)

    data_dir = Path(__file__).resolve().parent / "data"
    runs = load_runs(root, data_dir / "historical_runs.csv")
    summary = summarize_runs(runs)
    batches = load_batches(root, data_dir / "historical_batches.csv")
    metrics = load_iteration_metrics(root)

    if not runs.empty:
        runs.to_csv(out / "todas_as_execucoes.csv", index=False)
    if not summary.empty:
        summary.to_csv(out / "summary_by_version_and_k.csv", index=False)
    if not batches.empty:
        batches.to_csv(out / "batch_comparison.csv", index=False)
    if not metrics.empty:
        metrics.to_csv(out / "metricas_por_iteracao.csv", index=False)

    article_path = project_root / "benchmarks" / "article_zhang_2026_case1_table1.csv"
    article_table = pd.read_csv(article_path) if article_path.exists() else pd.DataFrame()
    article_summary_path = project_root / "benchmarks" / "article_zhang_2026_summary.csv"
    article_summary = pd.read_csv(article_summary_path) if article_summary_path.exists() else pd.DataFrame()

    if not batches.empty and not article_summary.empty:
        case1 = article_summary[
            article_summary["case"].astype(str).str.contains("Case 1", case=False, na=False)
        ]
        if not case1.empty:
            reference = case1.iloc[0]
            comparison = batches.copy()
            comparison["our_flybys_before_rendezvous"] = pd.to_numeric(
                comparison["k"], errors="coerce"
            ) - 1
            comparison["article_case1_flybys"] = int(reference["flybys"])
            comparison["article_case1_delta_v_m_s"] = float(reference["delta_v_m_s"])
            comparison["same_number_of_flybys"] = (
                comparison["our_flybys_before_rendezvous"] == int(reference["flybys"])
            )
            comparison["direct_delta_v_comparison_valid"] = False
            comparison["comparison_note"] = (
                "Comparação contextual. A sequência de IDs e as condições do artigo "
                "não são demonstradas como idênticas neste lote."
            )
            comparison.to_csv(out / "comparacao_contextual_com_artigo.csv", index=False)
        article_summary.to_csv(out / "referencias_artigo.csv", index=False)

    create_plots(runs, summary, batches, metrics, article_table, out)
    make_report(out, summary, batches)

    print(f"Análise concluída: {out}")
    print(f"Execuções encontradas (incluindo histórico): {len(runs)}")
    print(f"Gráficos: {out / 'graficos'}")
    print(f"Relatório: {out / 'RELATORIO_ANALISE.md'}")


if __name__ == "__main__":
    main()

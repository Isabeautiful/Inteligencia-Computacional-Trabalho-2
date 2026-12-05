#!/usr/bin/env python3
"""Analisa somente as execuções atuais e compara com a DP de Zhong Zhang.

Os arquivos históricos em analysis/data/ e results/archive/ não são carregados.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

# A versão ativa é lida automaticamente de ALGORITHM_VERSION no código C++.
DEFAULT_ALGORITHM_VERSION = "3.1-incremental-prefix-dp-beam-tabu-sa"


def detect_algorithm_version(project_root: Path) -> str:
    """Lê a versão diretamente do executável-fonte para evitar manter dois valores."""
    source = project_root / "src" / "main_metaheuristic.cpp"
    try:
        content = source.read_text(encoding="utf-8")
    except OSError:
        return DEFAULT_ALGORITHM_VERSION
    match = re.search(r'ALGORITHM_VERSION\s*=\s*"([^"]+)"', content)
    return match.group(1) if match else DEFAULT_ALGORITHM_VERSION


def read_csvs(paths: list[Path]) -> pd.DataFrame:
    frames: list[pd.DataFrame] = []
    for path in paths:
        try:
            frame = pd.read_csv(path)
            frame["source_file"] = str(path)
            frames.append(frame)
        except Exception as exc:  # arquivo incompleto ou CSV danificado não interrompe a análise toda
            print(f"Aviso: não consegui ler {path}: {exc}", file=sys.stderr)
    return pd.concat(frames, ignore_index=True, sort=False) if frames else pd.DataFrame()


def filter_current_version(frame: pd.DataFrame, label: str, current_version: str) -> pd.DataFrame:
    if frame.empty or "algorithm_version" not in frame.columns:
        return frame
    before = len(frame)
    filtered = frame[frame["algorithm_version"].astype(str) == current_version].copy()
    excluded = before - len(filtered)
    if excluded:
        print(f"{label}: {excluded} linha(s) de versões antigas ignoradas.")
    return filtered


def load_runs(root: Path, current_version: str) -> pd.DataFrame:
    runs = read_csvs(sorted(root.glob("results_GTOC*_k*/runs_summary.csv")))
    runs = filter_current_version(runs, "Execuções", current_version)
    numeric_columns = [
        "k", "feasible", "search_delta_v_m_s", "runtime_seconds", "dp_evaluations",
        "cache_hits", "dp_transition_evaluations", "flybys_before_rendezvous",
    ]
    for column in numeric_columns:
        if column in runs.columns:
            runs[column] = pd.to_numeric(runs[column], errors="coerce")
    return runs


def load_batches(root: Path, current_version: str) -> pd.DataFrame:
    batches = read_csvs(sorted(root.glob("results_GTOC*_k*/batch_summary.csv")))
    batches = filter_current_version(batches, "Lotes", current_version)
    for column in ["k", "feasible_trials", "trials", "best_delta_v_refined_m_s", "total_runtime_seconds"]:
        if column in batches.columns:
            batches[column] = pd.to_numeric(batches[column], errors="coerce")
    return batches


def load_iteration_metrics(root: Path, current_version: str) -> pd.DataFrame:
    """Carrega métricas somente dos trials identificados como versão atual no resumo."""
    frames: list[pd.DataFrame] = []
    for folder in sorted(root.glob("results_GTOC*_k*")):
        match = re.match(r"results_(GTOC\d+)_k(\d+)$", folder.name)
        summary_path = folder / "runs_summary.csv"
        if not match or not summary_path.exists():
            continue
        try:
            run_index = pd.read_csv(summary_path)
            if not {"algorithm_version", "trial"}.issubset(run_index.columns):
                continue
            run_index = run_index[run_index["algorithm_version"].astype(str) == current_version]
            valid_trials = set(pd.to_numeric(run_index["trial"], errors="coerce").dropna().astype(int))
            for path in sorted(folder.glob("trial_*_metrics.csv")):
                trial_match = re.search(r"trial_(\d+)", path.stem)
                if not trial_match or int(trial_match.group(1)) not in valid_trials:
                    continue
                frame = pd.read_csv(path)
                frame["problem"] = match.group(1)
                frame["k"] = int(match.group(2))
                frame["trial"] = int(trial_match.group(1))
                frame["algorithm_version"] = current_version
                frames.append(frame)
        except Exception as exc:
            print(f"Aviso: não consegui ler métricas em {folder}: {exc}", file=sys.stderr)
    return pd.concat(frames, ignore_index=True, sort=False) if frames else pd.DataFrame()


def load_reference(path: Path) -> pd.DataFrame:
    if not path.exists():
        raise FileNotFoundError(
            f"Referência não encontrada: {path}\n"
            "Coloque benchmarks/zhong_zh15_reference_dp.csv no projeto."
        )
    reference = pd.read_csv(path, dtype={"route_ids": "string"})
    required = {"problem", "mission_id", "delta_v_m_s", "stage_count", "route_ids"}
    missing = required - set(reference.columns)
    if missing:
        raise ValueError(f"CSV de referência sem colunas obrigatórias: {sorted(missing)}")
    for column in ["delta_v_m_s", "stage_count", "target_count_after_initial"]:
        if column in reference.columns:
            reference[column] = pd.to_numeric(reference[column], errors="coerce")
    return reference


def unique_reference_missions(reference: pd.DataFrame) -> pd.DataFrame:
    """Uma linha por sequência/mission_id; repetições de execução não viram novas missões."""
    ordered = reference.sort_values("delta_v_m_s", ascending=True)
    unique = ordered.drop_duplicates(subset=["problem", "mission_id"], keep="first").copy()
    return unique.sort_values(["problem", "mission_id"]).reset_index(drop=True)


def summarize_reference(unique_reference: pd.DataFrame) -> pd.DataFrame:
    if unique_reference.empty:
        return pd.DataFrame()
    summary = unique_reference.groupby("problem").agg(
        reference_unique_missions=("mission_id", "nunique"),
        reference_best_delta_v_m_s=("delta_v_m_s", "min"),
        reference_median_delta_v_m_s=("delta_v_m_s", "median"),
        reference_mean_delta_v_m_s=("delta_v_m_s", "mean"),
        reference_worst_delta_v_m_s=("delta_v_m_s", "max"),
        reference_min_stages=("stage_count", "min"),
        reference_median_stages=("stage_count", "median"),
        reference_max_stages=("stage_count", "max"),
    ).reset_index()
    return summary


def parse_sequence_from_solution(path: Path) -> list[int]:
    if not path.exists():
        return []
    try:
        content = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return []
    match = re.search(r"^Sequence:\s*(.*)$", content, flags=re.MULTILINE)
    if not match:
        return []
    return [int(value) for value in re.findall(r"-?\d+", match.group(1))]


def build_comparison(batches: pd.DataFrame, unique_reference: pd.DataFrame,
                     reference_summary: pd.DataFrame, raw_root: Path) -> pd.DataFrame:
    if batches.empty:
        return pd.DataFrame()
    ref_by_problem = {key: group for key, group in unique_reference.groupby("problem")}
    summary_by_problem = {
        row["problem"]: row for _, row in reference_summary.iterrows()
    } if not reference_summary.empty else {}
    rows: list[dict] = []

    for _, batch in batches.iterrows():
        problem = str(batch.get("problem", ""))
        k = int(batch["k"]) if pd.notna(batch.get("k")) else None
        folder = f"results_{problem}_k{k}" if k is not None else ""
        solution_path = raw_root / folder / "best_solution.txt"
        sequence = parse_sequence_from_solution(solution_path)
        sequence_text = ";".join(map(str, sequence))
        candidates = ref_by_problem.get(problem, pd.DataFrame())
        same_route = False
        matching_mission = ""
        if not candidates.empty and sequence:
            matches = candidates[candidates["route_ids"].astype(str) == sequence_text]
            if not matches.empty:
                same_route = True
                matching_mission = str(matches.iloc[0]["mission_id"])

        ref_stats = summary_by_problem.get(problem)
        our_stage_count = len(sequence) if sequence else (k + 1 if k is not None else None)
        same_stage_refs = candidates[
            pd.to_numeric(candidates.get("stage_count", pd.Series(dtype=float)), errors="coerce")
            == our_stage_count
        ] if our_stage_count is not None and not candidates.empty else pd.DataFrame()
        same_stage_dv = pd.to_numeric(
            same_stage_refs.get("delta_v_m_s", pd.Series(dtype=float)), errors="coerce"
        ).dropna()
        same_stage_ids = (
            ";".join(same_stage_refs["mission_id"].astype(str).tolist())
            if not same_stage_refs.empty else ""
        )
        row = {
            "problem": problem,
            "k_targets_after_initial_including_terminal_if_applicable": k,
            "our_stage_count": our_stage_count,
            "same_stage_count_as_reference": not same_stage_refs.empty,
            "reference_missions_same_stage_count": same_stage_ids,
            "reference_best_delta_v_same_stage_m_s": same_stage_dv.min() if len(same_stage_dv) else float("nan"),
            "reference_median_delta_v_same_stage_m_s": same_stage_dv.median() if len(same_stage_dv) else float("nan"),
            "reference_mean_delta_v_same_stage_m_s": same_stage_dv.mean() if len(same_stage_dv) else float("nan"),
            "reference_worst_delta_v_same_stage_m_s": same_stage_dv.max() if len(same_stage_dv) else float("nan"),
            "trials": batch.get("trials"),
            "feasible_trials": batch.get("feasible_trials"),
            "feasibility_rate": (
                float(batch["feasible_trials"] / batch["trials"])
                if pd.notna(batch.get("feasible_trials")) and pd.notna(batch.get("trials"))
                and float(batch["trials"]) > 0 else float("nan")
            ),
            "our_best_delta_v_refined_m_s": batch.get("best_delta_v_refined_m_s"),
            "our_total_runtime_seconds": batch.get("total_runtime_seconds"),
            "our_route_ids": sequence_text,
            "same_asteroid_sequence_as_reference": same_route,
            "matching_reference_mission_id": matching_mission,
            "direct_delta_v_comparison_valid": False,
            "comparison_note": (
                "Sequência de IDs igual à referência; confirme também épocas, janelas, malha, "
                "modelo e configuração da DP antes de tratar os ΔV como comparação direta."
                if same_route else
                (
                    "Mesmo número de etapas de uma ou mais trajetórias de referência, mas sequência "
                    "de IDs diferente. Use os ΔV apenas como comparação contextual, não como superioridade direta."
                    if not same_stage_refs.empty else
                    "Número de etapas e sequência de IDs diferentes das trajetórias de referência; "
                    "use os ΔV apenas como comparação contextual."
                )
            ),
        }
        if ref_stats is not None:
            for column in [
                "reference_unique_missions", "reference_best_delta_v_m_s",
                "reference_median_delta_v_m_s", "reference_mean_delta_v_m_s",
                "reference_worst_delta_v_m_s", "reference_min_stages",
                "reference_median_stages", "reference_max_stages",
            ]:
                row[column] = ref_stats.get(column)
        rows.append(row)
    return pd.DataFrame(rows)


def summarize_runs(runs: pd.DataFrame, current_version: str) -> pd.DataFrame:
    if runs.empty:
        return pd.DataFrame()
    rows: list[dict] = []
    for (problem, k), group in runs.groupby(["problem", "k"], dropna=False):
        feasible = group[group["feasible"].fillna(0).astype(float) == 1]
        dv = pd.to_numeric(feasible.get("search_delta_v_m_s", pd.Series(dtype=float)), errors="coerce").dropna()
        row = {
            "problem": problem,
            "k": k,
            "algorithm_version": current_version,
            "trials": len(group),
            "feasible_trials": len(feasible),
            "feasibility_rate": len(feasible) / len(group) if len(group) else float("nan"),
            "search_delta_v_mean_m_s": dv.mean() if len(dv) else float("nan"),
            "search_delta_v_median_m_s": dv.median() if len(dv) else float("nan"),
            "search_delta_v_std_m_s": dv.std(ddof=1) if len(dv) > 1 else float("nan"),
            "search_delta_v_best_m_s": dv.min() if len(dv) else float("nan"),
            "search_delta_v_worst_m_s": dv.max() if len(dv) else float("nan"),
            "mean_search_runtime_seconds": pd.to_numeric(group.get("runtime_seconds", pd.Series(dtype=float)), errors="coerce").mean(),
            "mean_dp_evaluations": pd.to_numeric(group.get("dp_evaluations", pd.Series(dtype=float)), errors="coerce").mean(),
        }
        rows.append(row)
    return pd.DataFrame(rows)


def save_plot(path: Path) -> None:
    plt.tight_layout()
    plt.savefig(path, dpi=170, bbox_inches="tight")
    plt.close()


def create_plots(runs: pd.DataFrame, batches: pd.DataFrame, metrics: pd.DataFrame,
                 unique_reference: pd.DataFrame, out: Path) -> None:
    plots = out / "graficos"
    plots.mkdir(parents=True, exist_ok=True)

    # Comparação por tamanho: cada ponto da DP é posicionado em k = etapas - 1.
    # Assim, cada caso da meta-heurística é confrontado com referências do mesmo tamanho,
    # sem sugerir que as sequências de asteroides sejam idênticas.
    if not batches.empty:
        for problem, group in batches.groupby("problem"):
            refs = unique_reference[unique_reference["problem"] == problem].copy()
            if refs.empty:
                continue
            group = group.sort_values("k")
            fig, ax = plt.subplots(figsize=(9, 5))
            ax.plot(group["k"], group["best_delta_v_refined_m_s"], marker="o",
                    label="Meta-heurística — melhor ΔV refinado por lote")
            refs["k_equivalente_por_etapas"] = pd.to_numeric(refs["stage_count"], errors="coerce") - 1
            ax.scatter(refs["k_equivalente_por_etapas"], refs["delta_v_m_s"], marker="x", s=65,
                       label="DP Zhong — trajetórias de mesmo número de etapas")
            ax.set(
                xlabel="k (alvos depois do corpo inicial; etapas totais = k + 1)",
                ylabel="ΔV (m/s)",
                title=f"{problem} — comparação contextual por tamanho da trajetória",
            )
            ax.text(0.01, 0.02,
                    "Mesmo número de etapas não significa mesma sequência de asteroides; ΔV não é comparação direta.",
                    transform=ax.transAxes, fontsize=8)
            ax.legend(fontsize=8)
            save_plot(plots / f"01_comparacao_contextual_{problem}.png")

    if not runs.empty:
        for problem, group in runs.groupby("problem"):
            grouped = group.groupby("k")["feasible"].apply(
                lambda values: (values.fillna(0).astype(float) == 1).mean()
            )
            fig, ax = plt.subplots(figsize=(8, 4.5))
            ax.plot(grouped.index, grouped.values * 100, marker="o")
            ax.set(xlabel="k", ylabel="Execuções viáveis (%)", ylim=(0, 100),
                   title=f"{problem} — taxa de viabilidade (somente versão atual)")
            save_plot(plots / f"02_taxa_viabilidade_{problem}.png")

    if not metrics.empty and {"iteration", "best_delta_v_m_s", "problem", "k"} <= set(metrics.columns):
        metrics["iteration"] = pd.to_numeric(metrics["iteration"], errors="coerce")
        metrics["best_delta_v_m_s"] = pd.to_numeric(metrics["best_delta_v_m_s"], errors="coerce")
        convergence = (metrics.dropna(subset=["iteration", "best_delta_v_m_s"])
                      .groupby(["problem", "k", "iteration"])["best_delta_v_m_s"]
                      .agg(["mean", "std", "count"]).reset_index())
        convergence.to_csv(out / "convergencia_por_iteracao.csv", index=False)
        for (problem, k), group in convergence.groupby(["problem", "k"]):
            fig, ax = plt.subplots(figsize=(8, 4.8))
            ax.plot(group["iteration"], group["mean"], label="Média do melhor ΔV")
            spread = group["std"].fillna(0)
            ax.fill_between(group["iteration"], group["mean"] - spread,
                            group["mean"] + spread, alpha=0.2, label="±1 desvio-padrão")
            ax.set(xlabel="Iteração", ylabel="Melhor ΔV acumulado (m/s)",
                   title=f"Convergência — {problem}, k={int(k)} (versão atual)")
            ax.legend()
            save_plot(plots / f"03_convergencia_{problem}_k{int(k)}.png")


def make_report(out: Path, run_summary: pd.DataFrame, reference_raw: pd.DataFrame,
                reference_unique: pd.DataFrame, reference_summary: pd.DataFrame,
                comparison: pd.DataFrame, current_version: str) -> None:
    lines = [
        "# Relatório de comparação — Meta-heurística × DP de Zhong Zhang",
        "",
        f"Versão analisada: `{current_version}`.",
        "",
        "## Escopo dos dados",
        "",
        "Foram carregados apenas os CSVs atuais em `results/raw/` correspondentes à versão acima. "
        "Os dados de `analysis/data/`, `results/archive/` e referências de artigos não entram nesta análise.",
        "",
        "## Resultados da meta-heurística",
        "",
        "Nenhuma execução atual foi encontrada." if run_summary.empty else run_summary.to_string(index=False),
        "",
        "## Referência do repositório Multi_Flyby_Dynamic_Programming",
        "",
        f"Registros de saída DP preservados: {len(reference_raw)}.",
        f"Trajetórias únicas: {len(reference_unique)}.",
        "",
        "Resumo por problema (trajetórias únicas):",
        "",
        "Nenhuma referência encontrada." if reference_summary.empty else reference_summary.to_string(index=False),
        "",
        "### Observações sobre duplicações",
        "",
        "O arquivo `code/bin/DP_result.txt` contém 11 registros GTOC11 associados a 10 sequências. "
        "A missão GTOC11-M01 aparece duas vezes com ΔV diferente; ambas as avaliações foram preservadas, "
        "mas o resumo por trajetória única usa o menor ΔV registrado para essa sequência.",
        "O bloco GTOC4 aparece repetido quatro vezes com a mesma sequência e o mesmo ΔV; foi contado "
        "uma única vez no resumo por trajetória, e a quantidade de cópias consta no CSV de referência.",
        "",
        "## Comparação por lote",
        "",
        "Nenhum `batch_summary.csv` atual foi encontrado." if comparison.empty else comparison.to_string(index=False),
        "",
        "## Como interpretar a comparação",
        "",
        "Os valores de k foram escolhidos para que a quantidade total de etapas (incluindo o corpo inicial) "
        "coincida com os tamanhos das trajetórias de referência disponíveis. Isso permite comparar casos "
        "com o mesmo número de etapas, mas não torna as missões equivalentes: a sequência de asteroides "
        "encontrada pela meta-heurística normalmente é diferente da sequência de Zhong Zhang. Por isso, "
        "os ΔV continuam sendo uma comparação contextual, não uma prova de superioridade.",
        "A tabela `comparacao_com_zhong.csv` informa quais missões de referência têm o mesmo número de etapas "
        "e apresenta as estatísticas de ΔV somente desse grupo de tamanho equivalente.",
        "A coluna `mean_search_runtime_seconds` mede o tempo médio da busca de cada trial, sem o refinamento "
        "final. Já `our_total_runtime_seconds`, na comparação por lote, inclui o lote completo e o refinamento.",
        "Uma sequência de IDs idêntica é marcada no CSV, mas ainda não basta para uma comparação direta: "
        "também é necessário confirmar épocas, janelas temporais, malha, critérios terminais e demais "
        "configurações da DP. O relatório mantém `direct_delta_v_comparison_valid=False` até essa validação.",
        "Tempos de execução também não são usados como ranking porque os computadores e condições de execução "
        "podem ser diferentes.",
        "",
        "## Arquivos gerados",
        "",
        "- `todas_as_execucoes.csv`: trials da versão atual, sem histórico.",
        "- `summary_metaheuristica.csv`: estatísticas por problema e k.",
        "- `referencia_zhong_registros.csv`: registros originais extraídos do arquivo DP.",
        "- `referencia_zhong_trajetorias_unicas.csv`: referência sem duplicar trajetórias.",
        "- `resumo_referencia_zhong.csv`: estatísticas da referência por problema.",
        "- `comparacao_com_zhong.csv`: comparação contextual por lote e detecção de sequência idêntica.",
        "- `graficos/`: gráficos de ΔV contextual, viabilidade e convergência.",
    ]
    (out / "RELATORIO_ANALISE.md").write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Analisa execuções atuais e compara com a DP de Zhong Zhang.")
    parser.add_argument("--root", default="results/raw", help="Pasta dos resultados novos")
    parser.add_argument("--out", default="results/analysis", help="Pasta dos relatórios e gráficos")
    parser.add_argument("--reference", default="benchmarks/zhong_zh15_reference_dp.csv",
                        help="CSV de referência extraído do repositório de Zhong Zhang")
    args = parser.parse_args()

    project_root = Path(__file__).resolve().parents[1]
    def resolve_path(value: str) -> Path:
        path = Path(value)
        return path.resolve() if path.is_absolute() else (project_root / path).resolve()

    current_version = detect_algorithm_version(project_root)
    root = resolve_path(args.root)
    out = resolve_path(args.out)
    reference_path = resolve_path(args.reference)
    out.mkdir(parents=True, exist_ok=True)

    runs = load_runs(root, current_version)
    batches = load_batches(root, current_version)
    metrics = load_iteration_metrics(root, current_version)
    reference_raw = load_reference(reference_path)
    reference_unique = unique_reference_missions(reference_raw)
    reference_summary = summarize_reference(reference_unique)
    run_summary = summarize_runs(runs, current_version)
    comparison = build_comparison(batches, reference_unique, reference_summary, root)

    if not runs.empty:
        runs.to_csv(out / "todas_as_execucoes.csv", index=False)
    if not run_summary.empty:
        run_summary.to_csv(out / "summary_metaheuristica.csv", index=False)
    if not batches.empty:
        batches.to_csv(out / "lotes_versao_atual.csv", index=False)
    reference_raw.to_csv(out / "referencia_zhong_registros.csv", index=False)
    reference_unique.to_csv(out / "referencia_zhong_trajetorias_unicas.csv", index=False)
    reference_summary.to_csv(out / "resumo_referencia_zhong.csv", index=False)
    if not comparison.empty:
        comparison.to_csv(out / "comparacao_com_zhong.csv", index=False)
    if not metrics.empty:
        metrics.to_csv(out / "metricas_por_iteracao.csv", index=False)

    create_plots(runs, batches, metrics, reference_unique, out)
    make_report(out, run_summary, reference_raw, reference_unique, reference_summary, comparison, current_version)

    print(f"Análise concluída: {out}")
    print(f"Trials atuais da versão {current_version}: {len(runs)}")
    print(f"Lotes atuais: {len(batches)}")
    print(f"Referências DP: {len(reference_raw)} registros / {len(reference_unique)} trajetórias únicas")
    print(f"Gráficos: {out / 'graficos'}")
    print(f"Relatório: {out / 'RELATORIO_ANALISE.md'}")


if __name__ == "__main__":
    main()

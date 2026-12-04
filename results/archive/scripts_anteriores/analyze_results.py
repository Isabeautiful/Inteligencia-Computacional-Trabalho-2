#!/usr/bin/env python3
"""Analisa resultados do Multi-Flyby v3.1 e compara com dados historicos e artigo."""
from __future__ import annotations
import argparse
import csv
import math
from pathlib import Path
import sys

import numpy as np
import pandas as pd
import matplotlib.pyplot as plt

G0 = 9.80665
ISP = 3000.0
M0 = 1500.0


def find_batches(root: Path) -> pd.DataFrame:
    frames = []
    for path in sorted(root.glob("results_GTOC*_k*/runs_summary.csv")):
        try:
            df = pd.read_csv(path)
            df["source_dir"] = str(path.parent)
            if "algorithm_version" not in df:
                df["algorithm_version"] = "version_unknown"
            frames.append(df)
        except Exception as exc:
            print(f"Aviso: nao consegui ler {path}: {exc}", file=sys.stderr)
    return pd.concat(frames, ignore_index=True) if frames else pd.DataFrame()


def load_historical(path: Path) -> pd.DataFrame:
    if not path.exists():
        return pd.DataFrame()
    return pd.read_csv(path)


def confidence_interval(values: pd.Series) -> tuple[float, float]:
    x = pd.to_numeric(values, errors="coerce").dropna().to_numpy(dtype=float)
    if len(x) < 2:
        return (float("nan"), float("nan"))
    mean = float(x.mean())
    sd = float(x.std(ddof=1))
    # 1.96 * SE e aproximacao normal; o relatorio identifica como IC aproximado.
    half = 1.96 * sd / math.sqrt(len(x))
    return mean - half, mean + half


def summarize_runs(df: pd.DataFrame) -> pd.DataFrame:
    if df.empty:
        return pd.DataFrame()
    for col in ["k", "feasible", "search_delta_v_m_s", "dp_evaluations", "cache_hits",
                "prefix_bound_prunes", "dp_stage_layers_computed", "dp_transition_evaluations",
                "dp_prefix_layers_reused", "dp_prefix_cache_hits", "dp_prefix_cache_entries", "dp_prefix_cache_evictions",
                "runtime_seconds", "accepted_worse_moves", "reheating_events",
                "raw_temperature_m_s", "used_temperature_m_s", "temperature_calibration_samples",
                "temperature_positive_delta_samples", "temperature_was_clamped", "successful_beam_restarts",
                "generated_neighbors", "feasible_neighbors", "duplicate_neighbors_skipped"]:
        if col in df:
            df[col] = pd.to_numeric(df[col], errors="coerce")
    group_cols = [c for c in ["problem", "algorithm_version", "k"] if c in df]
    rows = []
    for keys, g in df.groupby(group_cols, dropna=False):
        if not isinstance(keys, tuple): keys = (keys,)
        row = dict(zip(group_cols, keys))
        dv = g["search_delta_v_m_s"].dropna() if "search_delta_v_m_s" in g else pd.Series(dtype=float)
        lo, hi = confidence_interval(dv)
        n = len(g)
        feasible = int(g["feasible"].fillna(0).sum()) if "feasible" in g else 0
        row.update({
            "trials": n,
            "feasible_trials": feasible,
            "feasibility_rate": feasible/n if n else np.nan,
            "dv_mean_search_m_s": float(dv.mean()) if len(dv) else np.nan,
            "dv_median_search_m_s": float(dv.median()) if len(dv) else np.nan,
            "dv_std_search_m_s": float(dv.std(ddof=1)) if len(dv)>1 else np.nan,
            "dv_min_search_m_s": float(dv.min()) if len(dv) else np.nan,
            "dv_max_search_m_s": float(dv.max()) if len(dv) else np.nan,
            "dv_cv_percent": float(dv.std(ddof=1)/dv.mean()*100) if len(dv)>1 and dv.mean()!=0 else np.nan,
            "dv_ci95_approx_low": lo,
            "dv_ci95_approx_high": hi,
        })
        for col in ["dp_evaluations", "cache_hits", "prefix_bound_prunes", "dp_stage_layers_computed",
                    "dp_transition_evaluations", "dp_prefix_layers_reused", "dp_prefix_cache_hits",
                    "dp_prefix_cache_entries", "dp_prefix_cache_evictions", "runtime_seconds", "accepted_worse_moves",
                    "reheating_events", "raw_temperature_m_s", "used_temperature_m_s",
                    "temperature_calibration_samples", "temperature_positive_delta_samples",
                    "temperature_was_clamped", "successful_beam_restarts", "generated_neighbors",
                    "feasible_neighbors", "duplicate_neighbors_skipped"]:
            if col in g:
                row[col+"_mean"] = float(pd.to_numeric(g[col], errors="coerce").mean())
        rows.append(row)
    return pd.DataFrame(rows)


def load_metrics(root: Path) -> pd.DataFrame:
    frames=[]
    for path in sorted(root.glob("results_GTOC*_k*/trial_*_metrics.csv")):
        try:
            df=pd.read_csv(path)
            df["metric_file"] = str(path)
            parent=path.parent.name
            # results_GTOC4_k3 -> problem=GTOC4, k=3
            parts=parent.split("_")
            df["problem"] = parts[1] if len(parts)>1 else "unknown"
            df["k"] = int(parts[-1].replace("k", "")) if parts[-1].startswith("k") else np.nan
            df["trial"] = int(path.stem.split("_")[1])
            frames.append(df)
        except Exception as exc:
            print(f"Aviso: nao consegui ler metricas {path}: {exc}", file=sys.stderr)
    return pd.concat(frames,ignore_index=True) if frames else pd.DataFrame()


def pairwise_statistical_tests(runs: pd.DataFrame) -> pd.DataFrame:
    if runs.empty:
        return pd.DataFrame()
    try:
        from scipy import stats
    except Exception:
        return pd.DataFrame()
    rows=[]
    for (problem,k), g in runs.groupby(["problem","k"],dropna=False):
        versions=sorted(g.algorithm_version.dropna().unique())
        for i in range(len(versions)):
            for j in range(i+1,len(versions)):
                va,vb=versions[i],versions[j]
                a=pd.to_numeric(g[g.algorithm_version==va].search_delta_v_m_s,errors="coerce").dropna().to_numpy()
                b=pd.to_numeric(g[g.algorithm_version==vb].search_delta_v_m_s,errors="coerce").dropna().to_numpy()
                if len(a)<2 or len(b)<2: continue
                welch=stats.ttest_ind(a,b,equal_var=False)
                mw=stats.mannwhitneyu(a,b,alternative="two-sided")
                rows.append({"problem":problem,"k":k,"version_a":va,"version_b":vb,
                             "n_a":len(a),"n_b":len(b),"mean_a_m_s":float(a.mean()),"mean_b_m_s":float(b.mean()),
                             "mean_difference_a_minus_b_m_s":float(a.mean()-b.mean()),
                             "welch_t_pvalue":float(welch.pvalue),"mann_whitney_pvalue":float(mw.pvalue),
                             "note":"Testes exploratorios; grupos independentes; confirmar sementes e condicoes equivalentes."})
    return pd.DataFrame(rows)

def write_historical_and_article_outputs(out: Path, script_dir: Path) -> None:
    # Logs antigos fornecidos no chat. Values are per-run search ΔV in m/s.
    old = {
      2:[10656,9572.21,12346.9,15916.5,11770.2,7060.64,7661.96,10373.1,9088.43,10176.5],
      3:[15928.7,22335.3,15307.3,11006.6,12711.1,13719.1,15842.8,9864.89,20451.6,14749.6],
      4:[28057.3,19840.1,17941.3,20993.7,16170.5,14244.9,22972,24353.4,13910.3,18653.3],
    }
    v2 = {
      2:[5732.69,5078.69,6050.77,3531.38,4276.25,6391.71,4206.69,3207.99,5388.98,4875.0],
      3:[6899.32,7399.26,11638.0,8640.56,8573.07,5629.61,6357.44,8840.7,6935.25,8536.74],
      4:[11212.0,6945.94,11503.2,9854.45,8333.05,10169.1,8755.12,10010.3,9982.93,10694.3],
    }
    historic=[]
    for ver, source in [("v1_tabu_sa",old),("v2_replace_autotemp",v2)]:
      for k, vals in source.items():
        for i,dv in enumerate(vals,1):
          historic.append({"problem":"GTOC4","algorithm_version":ver,"k":k,"flybys_before_rendezvous":k-1,
                           "trial":i,"feasible":1,"search_delta_v_m_s":dv,"trials_source":"logs transcritos da conversa"})
    pd.DataFrame(historic).to_csv(out/"historical_runs_from_chat.csv",index=False)

    # Resumos de lote das versoes antigas, transcritos dos terminais compartilhados.
    # Estes dados preservam a metrica refinada global, avaliacoes DP e tempo, que nao
    # podem ser reconstruidos apenas dos valores individuais de ΔV.
    old_batches = {
      "v1_tabu_sa": {
        2:(5852.29,251,1.61786),
        3:(8574.85,411,2.72276),
        4:(11543.20,629,4.36819),
      },
      "v2_replace_autotemp": {
        2:(3010.75,4393,9.69147),
        3:(5308.58,6295,23.1587),
        4:(5322.68,8502,42.3267),
      },
    }
    batch_rows=[]
    for version, by_k in old_batches.items():
        for k, (best_dv, dp_count, runtime) in by_k.items():
            batch_rows.append({
                "algorithm_version":version,"problem":"GTOC4","k":k,
                "flybys_before_rendezvous":k-1,"trials":10,"iterations":30,
                "base_seed":42,"feasible_trials":10,
                "best_delta_v_refined_m_s":best_dv,
                "dp_sequence_evaluations_including_refinement":dp_count,
                "cache_hits":np.nan,"prefix_bound_prunes":np.nan,
                "total_runtime_seconds":runtime,
                "data_source":"logs transcritos da conversa; versoes anteriores"
            })
    pd.DataFrame(batch_rows).to_csv(out/"historical_batch_summaries.csv",index=False)

    # Article Zhang et al. (2026), Case 1 Table 1 (48 flybys + 1 rendezvous; fixed sequence).
    step_rows=[
      (32,0.311,228369.5,0.6,12.428,25210.4,636.7),
      (16,2.212,120761.0,24.7,13.817,25210.4,636.7),
      (8,17.148,67588.0,150.8,28.249,25210.4,636.7),
      (4,133.492,39620.2,390.1,145.330,25210.4,636.7),
      (2,1045.323,31350.8,516.8,1057.501,25210.4,636.7),
      (1,8396.453,27002.8,599.1,8411.756,25210.4,636.7),
    ]
    cols=["step_days","fixed_cpu_s","fixed_dv_m_s","fixed_final_mass_kg","adaptive_cpu_s","adaptive_dv_m_s","adaptive_final_mass_kg"]
    pd.DataFrame(step_rows,columns=cols).assign(case="GTOC4 impulsive; fixed 48-flyby sequence").to_csv(out/"article_case1_impulsive_table1.csv",index=False)
    other=pd.DataFrame([
      {"case":"GTOC4 impulsive Case 1","flybys":48,"rendezvous":1,"dv_m_s":25210.4,"final_mass_kg":636.7,
       "runtime_s_adaptive_step_32d":12.428,"propulsion":"impulsivo bi-impulso","sequence":"predefinida da busca vencedora"},
      {"case":"GTOC4 low-thrust Case 3 (Jena reference)","flybys":49,"rendezvous":1,"dv_m_s":np.nan,"final_mass_kg":519.9,
       "runtime_s_adaptive_step_32d":35.9*3600,"propulsion":"baixo empuxo; otimizacao indireta apos previsao","sequence":"sequencia University of Jena"},
      {"case":"GTOC4 final winning low-thrust solution","flybys":44,"rendezvous":1,"dv_m_s":np.nan,"final_mass_kg":np.nan,
       "runtime_s_adaptive_step_32d":np.nan,"propulsion":"baixo empuxo; resultado final da equipe vencedora","sequence":"sequencia final reportada no artigo; massa/Delta-V nao usados nesta tabela"},
    ])
    other.to_csv(out/"article_benchmarks.csv",index=False)


def load_batch_summaries(root: Path) -> pd.DataFrame:
    frames=[]
    for path in sorted(root.glob("results_GTOC*_k*/batch_summary.csv")):
        try:
            df=pd.read_csv(path)
            df["source_dir"] = str(path.parent)
            frames.append(df)
        except Exception as exc:
            print(f"Aviso: nao consegui ler {path}: {exc}",file=sys.stderr)
    return pd.concat(frames,ignore_index=True) if frames else pd.DataFrame()


def create_article_comparison(batch: pd.DataFrame, out: Path) -> pd.DataFrame:
    if batch.empty:
        return pd.DataFrame()
    rows=[]
    impulsive_dv=25210.4
    impulsive_mass=636.7
    low_thrust_mass=519.9
    for _,r in batch.iterrows():
        try:
            k=int(r.get("k",0))
            dv=float(r.get("best_delta_v_refined_m_s",float("nan")))
            our_mass=M0*math.exp(-dv/(G0*ISP)) if math.isfinite(dv) else float("nan")
            rows.append({
              "problem":r.get("problem","GTOC4"),
              "algorithm_version":r.get("algorithm_version","unknown"),
              "k_targets_including_rendezvous":k,
              "our_flybys_before_rendezvous":max(0,k-1),
              "our_best_refined_dv_m_s":dv,
              "our_rocket_equation_mass_kg_isp3000":our_mass,
              "article_case1_flybys":48,
              "article_case1_targets_including_rendezvous":49,
              "article_case1_dv_m_s":impulsive_dv,
              "article_case1_final_mass_kg":impulsive_mass,
              "article_case3_low_thrust_flybys":49,
              "article_case3_low_thrust_final_mass_kg":low_thrust_mass,
              "article_final_winner_flybys":44,
              "direct_dv_comparison_valid":False,
              "comparison_note":"Rotas têm quantidades diferentes de encontros; artigo Case 1 usa sequência impulsiva fixa de 48 flybys; Case 3 é low-thrust.",
            })
        except Exception:
            continue
    result=pd.DataFrame(rows)
    result.to_csv(out/"comparison_with_article.csv",index=False)
    return result

def load_article_sequence_reproduction(root: Path, out: Path) -> pd.DataFrame:
    path = root / "article_sequence_reproduction.csv"
    if not path.exists():
        return pd.DataFrame()
    try:
        df = pd.read_csv(path)
        df.to_csv(out / "article_sequence_reproduction.csv", index=False)
        return df
    except Exception as exc:
        print(f"Aviso: nao consegui ler benchmark da sequencia fixa: {exc}", file=sys.stderr)
        return pd.DataFrame()


def write_article_sequence_comparison(reproduction: pd.DataFrame, out: Path) -> pd.DataFrame:
    if reproduction.empty:
        return pd.DataFrame()
    row = reproduction.iloc[0]
    comparison = pd.DataFrame([{
        "repository_sequence_targets_including_rendezvous": row.get("asteroid_targets_including_rendezvous"),
        "repository_sequence_flybys": row.get("flybys"),
        "local_dp_delta_v_m_s": row.get("total_dv_m_s"),
        "article_case1_delta_v_m_s": row.get("article_case1_dv_m_s"),
        "delta_v_difference_m_s": row.get("dv_difference_from_article_m_s"),
        "local_dp_final_mass_kg": row.get("final_mass_kg"),
        "article_case1_final_mass_kg": row.get("article_case1_mass_kg"),
        "mass_difference_kg": row.get("mass_difference_from_article_kg"),
        "route_length_matches_article_case1": row.get("route_length_matches_article_case1"),
        "local_runtime_seconds": row.get("runtime_seconds"),
        "article_runtime_seconds_step32_days": 12.428,
        "same_hardware": False,
        "interpretation": "Comparacao de reproducao com a sequencia fixa cadastrada no repositorio; validar se a rota/parametros correspondem exatamente ao Caso 1 do artigo. Tempos nao comparaveis entre hardwares."
    }])
    comparison.to_csv(out / "article_sequence_dp_reproduction_comparison.csv", index=False)
    return comparison


def plot_all(runs: pd.DataFrame, metrics: pd.DataFrame, summary: pd.DataFrame,
             article: pd.DataFrame, batch: pd.DataFrame, out: Path,
             article_sequence: pd.DataFrame | None = None) -> None:
    if article_sequence is None:
        article_sequence = pd.DataFrame()
    plots=out/"graficos"; plots.mkdir(exist_ok=True)
    if runs.empty:
        return
    # Merge historical runs so plots tell the v1/v2/v3 story.
    hist=pd.read_csv(out/"historical_runs_from_chat.csv")
    allruns=pd.concat([hist,runs],ignore_index=True,sort=False)
    allruns["k"]=pd.to_numeric(allruns["k"],errors="coerce")
    allruns["search_delta_v_m_s"]=pd.to_numeric(allruns["search_delta_v_m_s"],errors="coerce")
    versions=list(allruns["algorithm_version"].dropna().unique())

    # Mean DV by version and k.
    means=allruns.groupby(["algorithm_version","k"])["search_delta_v_m_s"].mean().reset_index()
    plt.figure(figsize=(10,6))
    for v in versions:
        g=means[means.algorithm_version==v]
        if len(g): plt.plot(g.k,g.search_delta_v_m_s,marker="o",label=v)
    plt.xlabel("k: alvos incluindo rendezvous (flybys = k-1)")
    plt.ylabel("ΔV médio por execução durante busca (m/s)")
    plt.title("Qualidade média da busca por versão")
    plt.legend(); plt.tight_layout(); plt.savefig(plots/"01_dv_medio_por_versao.png",dpi=170); plt.close()

    # Boxplots for every k with >= one version.
    for k, gk in allruns.groupby("k"):
        data=[]; labels=[]
        for v in versions:
            x=gk[gk.algorithm_version==v]["search_delta_v_m_s"].dropna().to_numpy()
            if len(x): data.append(x); labels.append(v)
        if data:
            plt.figure(figsize=(max(7,1.3*len(labels)),5))
            plt.boxplot(data,tick_labels=labels,showmeans=True)
            plt.ylabel("ΔV por execução antes do refinamento (m/s)")
            plt.title(f"Distribuição do ΔV — GTOC4, k={int(k)}")
            plt.xticks(rotation=15,ha="right"); plt.tight_layout()
            plt.savefig(plots/f"02_boxplot_k{int(k)}.png",dpi=170); plt.close()

    # Melhor ΔV refinado, avaliações DP e runtime por lote (inclui resumos historicos).
    if not batch.empty:
        b = batch.copy()
        b["k"] = pd.to_numeric(b["k"], errors="coerce")
        for col in ["best_delta_v_refined_m_s", "dp_sequence_evaluations_including_refinement", "total_runtime_seconds"]:
            if col in b: b[col] = pd.to_numeric(b[col], errors="coerce")
        b = b.sort_values(["algorithm_version", "k"])
        for col, ylabel, title, filename in [
            ("best_delta_v_refined_m_s", "Melhor ΔV refinado global (m/s)", "Melhor resultado refinado por lote", "03_melhor_dv_refinado_por_versao.png"),
            ("dp_sequence_evaluations_including_refinement", "Chamadas DP por sequência (inclui refinamento)", "Custo: chamadas da DP por lote", "04_chamadas_dp_por_versao.png"),
            ("total_runtime_seconds", "Tempo total do lote (s)", "Custo: tempo total por lote", "05_tempo_por_versao.png"),
            ("dp_transition_evaluations_search", "Transições orbitais DP calculadas na busca", "DP incremental: transições realmente calculadas", "06_transicoes_dp_incremental.png"),
            ("dp_prefix_layers_reused_search", "Camadas DP de prefixo reutilizadas", "DP incremental: camadas reutilizadas entre sequências", "07_camadas_dp_reutilizadas.png"),
        ]:
            if col not in b: continue
            plt.figure(figsize=(10,5))
            for version, group in b.groupby("algorithm_version"):
                plt.plot(group.k, group[col], marker="o", label=version)
            plt.xlabel("k (alvos incluindo rendezvous; flybys = k−1)")
            plt.ylabel(ylabel); plt.title(title); plt.legend(); plt.tight_layout()
            plt.savefig(plots/filename,dpi=170); plt.close()

    # Operator mix: generated and accepted Replace/Insert movements show whether
    # the search is actually changing asteroid identities, not only permuting them.
    operator_cols = ["swap_generated", "relocate_generated", "two_opt_generated", "replace_generated", "insert_generated"]
    if not metrics.empty and all(c in metrics.columns for c in operator_cols):
        op = metrics[operator_cols].apply(pd.to_numeric, errors="coerce").sum().rename(index={
            "swap_generated":"Swap", "relocate_generated":"Relocate", "two_opt_generated":"2-opt",
            "replace_generated":"Replace", "insert_generated":"Insert"}).reset_index()
        op.columns=["operador","movimentos_gerados"]
        op.to_csv(out/"move_operator_counts.csv",index=False)
        plt.figure(figsize=(8,5)); plt.bar(op.operador,op.movimentos_gerados)
        plt.ylabel("Movimentos gerados e avaliados"); plt.title("Diversificação da vizinhança por operador")
        plt.tight_layout(); plt.savefig(plots/"13_operadores_movimentos.png",dpi=170); plt.close()
        if "accepted_move_type" in metrics.columns:
            accepted=pd.to_numeric(metrics.accepted_move_type,errors="coerce").dropna().astype(int)
            accepted=accepted[accepted>=0]
            labels={0:"Swap",1:"Relocate",2:"2-opt",3:"Replace",4:"Insert"}
            counts=accepted.map(labels).value_counts().reindex(list(labels.values()),fill_value=0)
            plt.figure(figsize=(8,5)); plt.bar(counts.index,counts.values)
            plt.ylabel("Movimentos aceitos"); plt.title("Operadores efetivamente aceitos pela busca")
            plt.tight_layout(); plt.savefig(plots/"14_operadores_aceitos.png",dpi=170); plt.close()

    # Real convergence curves: read trial metric histories, not fabricated.
    if not metrics.empty and "best_delta_v_m_s" in metrics:
        metrics["best_delta_v_m_s"]=pd.to_numeric(metrics["best_delta_v_m_s"],errors="coerce")
        metrics["iteration"]=pd.to_numeric(metrics["iteration"],errors="coerce")
        grp=metrics.groupby(["problem","k","iteration"])["best_delta_v_m_s"].agg(["mean","std","count"]).reset_index()
        grp.to_csv(out/"convergence_by_k.csv",index=False)
        for (problem,k),g in grp.groupby(["problem","k"]):
            plt.figure(figsize=(8,5)); plt.plot(g.iteration,g["mean"],label="Média do melhor ΔV")
            plt.fill_between(g.iteration,g["mean"]-g["std"].fillna(0),g["mean"]+g["std"].fillna(0),alpha=.2,label="±1 desvio-padrão")
            plt.xlabel("Iteração"); plt.ylabel("Melhor ΔV acumulado (m/s)")
            plt.title(f"Convergência observada — {problem}, k={int(k)}"); plt.legend(); plt.tight_layout()
            plt.savefig(plots/f"07_convergencia_{problem}_k{int(k)}.png",dpi=170); plt.close()

    # Article contextual comparisons: number of flybys and closest same propulsion case.
    if not summary.empty:
        v3=summary[summary.algorithm_version.astype(str).str.contains("3.1",na=False)]
        if not v3.empty:
            plt.figure(figsize=(9,5))
            plt.plot(v3.k-1,v3.k-1,marker="o",label="Nossa v3: flybys (k-1)")
            plt.axhline(48,label="Artigo: 48 flybys (impulsivo, sequência fixa)")
            plt.axhline(49,linestyle="--",label="Artigo: 49 flybys (baixo empuxo/Jena)")
            plt.axhline(44,linestyle=":",label="Artigo: 44 flybys (solução final vencedora)")
            plt.xlabel("Flybys antes do rendezvous"); plt.ylabel("Número de flybys")
            plt.title("Escala das rotas: comparação contextual com o artigo")
            plt.legend(); plt.tight_layout(); plt.savefig(plots/"08_flybys_vs_artigo.png",dpi=170); plt.close()

    # Reproduction of the fixed repository sequence: compare only the DP result
    # for that fixed route with the article's Case 1 value (after verifying route identity).
    if not article_sequence.empty:
        r = article_sequence.iloc[0]
        vals = [float(r["total_dv_m_s"]), float(r["article_case1_dv_m_s"])]
        plt.figure(figsize=(7,5)); plt.bar(["DP local: sequência do repo", "Artigo: Caso 1"], vals)
        plt.ylabel("ΔV (m/s)"); plt.title("Reprodução da sequência fixa GTOC4 — verificação da DP")
        plt.xticks(rotation=10, ha="right"); plt.tight_layout()
        plt.savefig(plots/"15_reproducao_sequencia_artigo.png", dpi=170); plt.close()

    # Temperatura SA e aceitação/re-aquecimento a partir das métricas reais.
    if not summary.empty:
        v3=summary[summary.algorithm_version.astype(str).str.contains("3.1",na=False)]
        if not v3.empty and "raw_temperature_m_s_mean" in v3 and "used_temperature_m_s_mean" in v3:
            plt.figure(figsize=(8,5))
            plt.plot(v3.k,v3.raw_temperature_m_s_mean,marker="o",label="T0 calculada (antes do limite)")
            plt.plot(v3.k,v3.used_temperature_m_s_mean,marker="s",label="T0 aplicada")
            plt.xlabel("k (alvos incluindo rendezvous)"); plt.ylabel("Temperatura inicial (m/s)")
            plt.title("Calibração da temperatura SA")
            plt.legend(); plt.tight_layout(); plt.savefig(plots/"09_temperatura_sa.png",dpi=170); plt.close()

    if not metrics.empty and "accepted" in metrics:
        metrics["accepted"] = pd.to_numeric(metrics["accepted"],errors="coerce")
        if "accepted_worse" in metrics:
            metrics["accepted_worse"] = pd.to_numeric(metrics["accepted_worse"],errors="coerce")
        if "reheated" in metrics:
            metrics["reheated"] = pd.to_numeric(metrics["reheated"],errors="coerce")
        rate=metrics.groupby(["problem","k"])["accepted"].mean().reset_index()
        plt.figure(figsize=(8,5))
        for problem,g in rate.groupby("problem"):
            plt.plot(g.k,g.accepted*100,marker="o",label=problem)
        plt.xlabel("k"); plt.ylabel("Iterações com movimento aceito (%)")
        plt.title("Taxa de aceitação observada do Tabu-SA"); plt.legend(); plt.tight_layout()
        plt.savefig(plots/"10_taxa_aceitacao_sa.png",dpi=170); plt.close()

        if "reheated" in metrics:
            reheat=metrics.groupby(["problem","k"])["reheated"].sum().reset_index()
            plt.figure(figsize=(8,5))
            for problem,g in reheat.groupby("problem"):
                plt.plot(g.k,g.reheated,marker="o",label=problem)
            plt.xlabel("k"); plt.ylabel("Eventos de reaquecimento acumulados")
            plt.title("Reaquecimentos do SA por configuração"); plt.legend(); plt.tight_layout()
            plt.savefig(plots/"11_reaquecimentos_sa.png",dpi=170); plt.close()

    # Article Table 1: fixed vs adaptive ΔV, showing why refinement matters.
    if not article.empty:
        plt.figure(figsize=(8,5))
        plt.plot(article.step_days,article.fixed_dv_m_s,marker="o",label="DP artigo: passo fixo")
        plt.plot(article.step_days,article.adaptive_dv_m_s,marker="s",label="DP artigo: passo fixo + refinamento adaptativo")
        plt.xscale("log",base=2); plt.gca().invert_xaxis()
        plt.xlabel("Passo temporal inicial (dias; eixo invertido)"); plt.ylabel("ΔV (m/s)")
        plt.title("Artigo Zhang et al. — sensibilidade ao passo temporal")
        plt.legend(); plt.tight_layout(); plt.savefig(plots/"12_artigo_dv_refinamento.png",dpi=170); plt.close()


def make_report(root: Path, out: Path, runs: pd.DataFrame, summary: pd.DataFrame, article: pd.DataFrame, batch: pd.DataFrame, article_comparison: pd.DataFrame, tests: pd.DataFrame, article_sequence_comparison_global: pd.DataFrame) -> None:
    md=[]
    md.append("# Análise experimental Multi-Flyby — versão 3.1")
    md.append("")
    md.append("## Escopo")
    md.append("Esta análise lê os arquivos reais `runs_summary.csv`, `trial_*_metrics.csv` e `batch_summary.csv` gerados pelo executável v3.1. Também incorpora os logs antigos transcritos nesta conversa e os valores de referência do artigo de Zhang et al. (2026).")
    md.append("")
    md.append("## Definição de k")
    md.append("Neste programa, k é o número de alvos asteroides depois do corpo inicial, incluindo o alvo final de rendezvous. Portanto, flybys antes do rendezvous = k − 1.")
    md.append("")
    md.append("## Referência do artigo — comparação adequada")
    md.append("O Caso 1 do artigo é a variante impulsiva GTOC4 com uma sequência previamente escolhida de 48 flybys e um rendezvous. Com DP bi-impulsiva e refinamento adaptativo, o artigo reporta ΔV = 25.210,4 m/s, massa final = 636,7 kg e 12,428 s para o caso de passo inicial de 32 dias. A contribuição principal da DP é otimizar a trajetória para uma sequência dada; a busca global da ordem dos asteroides é uma etapa externa.")
    md.append("")
    md.append("O Caso 3 low-thrust usa a referência de Jena com 49 flybys + rendezvous, massa final 519,9 kg e runtime total reportado de 35,9 h. O artigo também informa 44 flybys + rendezvous para a solução final vencedora. Esses resultados low-thrust servem como referência de escala, não como comparação direta de ΔV com nossa DP bi-impulsiva.")
    md.append("")
    if not summary.empty:
        md.append("## Estatísticas observadas por versão e k")
        cols=[c for c in ["problem","algorithm_version","k","trials","feasible_trials","feasibility_rate","dv_mean_search_m_s","dv_std_search_m_s","dv_min_search_m_s","dv_max_search_m_s","dp_evaluations_mean","dp_stage_layers_computed_mean","dp_transition_evaluations_mean","dp_prefix_layers_reused_mean","dp_prefix_cache_hits_mean","dp_prefix_cache_evictions_mean","cache_hits_mean","prefix_bound_prunes_mean","runtime_seconds_mean"] if c in summary]
        md.append(summary[cols].to_markdown(index=False,floatfmt=".3f"))
        md.append("")
    if not batch.empty:
        md.append("## Melhor ΔV refinado e custo total por versão")
        batch_cols=[c for c in ["algorithm_version","problem","k","flybys_before_rendezvous","trials","iterations",
                                "feasible_trials","best_delta_v_refined_m_s","dp_sequence_evaluations_including_refinement",
                                "dp_transition_evaluations_search","dp_prefix_layers_reused_search","dp_prefix_cache_evictions_search","total_runtime_seconds"] if c in batch]
        md.append(batch[batch_cols].to_markdown(index=False,floatfmt=".3f"))
        md.append("")
    if not article_comparison.empty:
        md.append("## Comparacao com a referencia do artigo por lote")
        cols2=[c for c in ["algorithm_version","k_targets_including_rendezvous","our_flybys_before_rendezvous","our_best_refined_dv_m_s","our_rocket_equation_mass_kg_isp3000","article_case1_flybys","article_case1_dv_m_s","article_case1_final_mass_kg","article_case3_low_thrust_flybys","article_case3_low_thrust_final_mass_kg","article_final_winner_flybys"] if c in article_comparison]
        md.append(article_comparison[cols2].to_markdown(index=False,floatfmt=".2f"))
        md.append("")
    else:
        md.append("## Estatísticas v3\nAinda não há `runs_summary.csv` v3 nos diretórios encontrados. Execute os experimentos e rode novamente este analisador.\n")
    if not article_sequence_comparison_global.empty:
        md.append("## Reprodução local da sequência fixa GTOC4")
        md.append(article_sequence_comparison_global.to_markdown(index=False,floatfmt=".3f"))
        md.append("A reprodução executa a DP local na sequência fixa cadastrada no repositório. Confirme que a lista de IDs e os 48 flybys correspondem exatamente ao Caso 1 do artigo antes de tratar a diferença como reprodução direta. Os tempos são apresentados apenas como contexto, pois o hardware pode ser diferente.")
        md.append("")
    if not tests.empty:
        md.append("## Testes estatisticos entre versoes")
        md.append(tests.to_markdown(index=False,floatfmt=".4g"))
        md.append("")
        md.append("Os testes Welch e Mann–Whitney são exploratórios e pressupõem grupos de execuções independentes. Para inferência mais robusta, aumente o número de sementes e controle origem temporal/hardware.")
        md.append("")
    md.append("## Limites da comparação com o artigo")
    md.append("Não se deve comparar o ΔV de uma rota curta com 1–3 flybys diretamente ao ΔV de uma rota com 48 flybys como se fossem trajetórias com as mesmas condições. Menor ΔV em uma rota muito mais curta não significa algoritmo superior. A comparação honesta, neste estágio, é: (a) quantidade de flybys, (b) qualidade/custo da DP em uma sequência fixa quando essa sequência estiver disponível para reprodução, e (c) comportamento da metaheurística na seleção de sequências curtas.")
    md.append("")
    md.append("Os tempos de CPU do artigo foram medidos em hardware e cargas diferentes; não use a diferença absoluta de segundos como ranking de velocidade. O Caso 1 artigo usa a rota predefinida do vencedor, enquanto nosso método faz busca externa de sequência + avaliações repetidas da DP.")
    md.append("")
    md.append("## Limitações e próximos passos")
    md.append("- O Beam Search constrói uma população curta de prefixos; não prova otimalidade global da sequência.")
    md.append("- A poda por prefixo só é aplicada quando o custo de um prefixo já foi calculado e está no cache. O custo do prefixo é usado como cota inferior porque os ΔV adicionais são não negativos.")
    md.append("- A v3.1 reutiliza camadas internas da DP para prefixos exatos em uma mesma execução, preservando os ponteiros `pre_state`; o refinamento adaptativo final continua usando a DP original sem cache incremental.")
    md.append("- Os novos CSVs registram transições DP calculadas, camadas de prefixo reutilizadas, calibração T0 e frequências dos operadores Swap/Relocate/2-opt/Replace/Insert.")
    md.append("- A ferramenta só desenha convergência se os CSVs `trial_*_metrics.csv` estiverem presentes.")
    md.append("- Para relatório final, use 20–30 sementes por k, guarde os CSVs, registre o hardware e repita a comparação com a mesma sequência fixa do artigo para isolar o desempenho da DP.")
    (out/"RELATORIO_ANALISE.md").write_text("\n".join(md),encoding="utf-8")

    html=["<!doctype html><html lang='pt-BR'><head><meta charset='utf-8'><title>Multi-Flyby v3 — análise</title><style>body{font-family:Arial;max-width:1100px;margin:30px auto;padding:0 20px;line-height:1.5;color:#222}table{border-collapse:collapse;width:100%;font-size:13px}th,td{border:1px solid #ddd;padding:6px}th{background:#eef}img{max-width:100%;height:auto;margin:12px 0 25px}.note{background:#f4f4f4;padding:12px;border-radius:8px}</style></head><body>"]
    html.append("<h1>Análise experimental Multi-Flyby — versão 3.1</h1>")
    html.append("<h2>Referências do artigo</h2><p><b>Caso impulsivo:</b> 48 flybys + rendezvous, ΔV=25.210,4 m/s, massa final=636,7 kg, com refinamento adaptativo. <b>Referências low-thrust:</b> 49 flybys (Jena) ou 44 flybys (solução final vencedora). Os casos low-thrust não são diretamente comparáveis ao nosso modelo bi-impulsivo.</p>")
    if not summary.empty:
        html.append("<h2>Estatísticas por versão e k</h2>")
        html.append(summary.to_html(index=False,border=0,float_format=lambda x:f"{x:.3f}"))
    if not article_comparison.empty:
        html.append("<h2>Comparacao por lote com o artigo (contextual)</h2>")
        html.append(article_comparison.to_html(index=False,border=0,float_format=lambda x:f"{x:.3f}"))
    if not article_sequence_comparison_global.empty:
        html.append("<h2>Reproducao da sequencia fixa do repositorio versus artigo</h2>")
        html.append(article_sequence_comparison_global.to_html(index=False,border=0,float_format=lambda x:f"{x:.3f}"))
    if not tests.empty:
        html.append("<h2>Testes estatísticos entre versões</h2>")
        html.append(tests.to_html(index=False,border=0,float_format=lambda x:f"{x:.4g}"))
    html.append("<h2>Gráficos</h2>")
    for img in sorted((out/"graficos").glob("*.png")):
        html.append(f"<h3>{img.name}</h3><img src='graficos/{img.name}'>")
    html.append("<p class='note'>Comparações de ΔV entre rotas com números diferentes de flybys não são comparações equivalentes. O Caso 1 do artigo é a melhor referência física para o nosso modo impulsivo, mas foi executado numa sequência predefinida de 48 flybys. A reprodução local só é direta quando route_length_matches_article_case1=1 e a sequência de IDs/condições coincide.</p>")
    html.append("<p>Fonte: Zhang et al., <i>Global Optimality in Multi-Flyby Asteroid Trajectory Optimization: Theory and Application Techniques</i>, Journal of Guidance, Control, and Dynamics, 2026, DOI: 10.2514/1.G009335; preprint arXiv:2508.02904.</p>")
    html.append("</body></html>")
    (out/"RELATORIO_ANALISE.html").write_text("\n".join(html),encoding="utf-8")


def main():
    parser=argparse.ArgumentParser(description="Analisa lotes Multi-Flyby e compara com o artigo Zhang et al. (2026).")
    parser.add_argument("--root",default=".",help="Pasta code/build_meta com results_GTOC*_k*/")
    parser.add_argument("--out",default="analysis_results_v3",help="Pasta de saida")
    args=parser.parse_args()
    root=Path(args.root).resolve(); out=Path(args.out).resolve(); out.mkdir(parents=True,exist_ok=True)

    write_historical_and_article_outputs(out,Path(__file__).resolve().parent)
    runs=find_batches(root)
    if not runs.empty:
        runs.to_csv(out/"v3_and_current_runs.csv",index=False)
    historical=pd.read_csv(out/"historical_runs_from_chat.csv")
    if not runs.empty:
        run_cols=[c for c in historical.columns if c in runs.columns]
        combined=pd.concat([historical[run_cols],runs[run_cols]],ignore_index=True,sort=False)
    else:
        combined=historical
    combined.to_csv(out/"all_runs_with_history.csv",index=False)
    summary=summarize_runs(combined.copy())
    summary.to_csv(out/"summary_by_version_and_k.csv",index=False)
    article=pd.read_csv(out/"article_case1_impulsive_table1.csv")
    metrics=load_metrics(root)
    if not metrics.empty:
        metrics.to_csv(out/"all_iteration_metrics.csv",index=False)
    current_batch=load_batch_summaries(root)
    historical_batch=pd.read_csv(out/"historical_batch_summaries.csv")
    batch=pd.concat([historical_batch,current_batch],ignore_index=True,sort=False)
    if not batch.empty:
        batch.to_csv(out/"batch_summaries.csv",index=False)
    article_comparison=create_article_comparison(batch,out)
    article_sequence = load_article_sequence_reproduction(root, out)
    article_sequence_comparison_global = write_article_sequence_comparison(article_sequence, out)
    tests=pairwise_statistical_tests(combined)
    if not tests.empty:
        tests.to_csv(out/"statistical_tests.csv",index=False)
    plot_all(combined,metrics,summary,article,batch,out,article_sequence)
    make_report(root,out,combined,summary,article,batch,article_comparison,tests,article_sequence_comparison_global)
    print(f"Analise concluida: {out}")
    print(f"Execucoes historicas + arquivos locais: {len(combined)} linhas")
    print(f"Relatorios: {out/'RELATORIO_ANALISE.html'} e {out/'RELATORIO_ANALISE.md'}")

if __name__=="__main__": main()

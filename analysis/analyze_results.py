#!/usr/bin/env python3
"""Tabelas e gráficos da comparação  Meta-heurística (Beam+Tabu+SA)  x  DP de Zhong Zhang.

Lê:
  results/raw/<rotulo>/results_GTOC<p>_k<k>/{runs_summary,batch_summary}.csv e trial_*_metrics.csv
      <rotulo> = <algoritmo>_<janela>[_semvizinhos]   ex.: hibrido_adaptativa, aleatorio_adaptativa
  benchmarks/zhong_zh15_reference_dp.csv                (trajetórias de referência)
  results/raw/anchor_reference_sequence.csv             (opcional: âncora da DP)

Escreve em results/analysis/:
  tabela_principal.csv / .md   uma linha por (problema, k, método)
  tabela_ancora.csv            a mesma sequência de referência sob cada configuração de DP
  01_deltav_<problema>.png     melhor ΔV (escala log) por k e método, com a referência
  02_razao_referencia.png      ΔV da meta-heurística / ΔV da referência (escala log)
  03_convergencia_*.png        melhor ΔV x avaliações da DP (média ± desvio entre trials)
  04_ancora.png                efeito da configuração da DP sobre a sequência de referência
  RELATORIO.md                 resumo legível

Uso (na raiz do projeto):   python analysis/analyze_results.py
"""
from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

NOMES = {
    "hibrido_adaptativa": "Híbrido Beam+Tabu+SA (janela adaptativa)",
    "hibrido_fixa": "Híbrido Beam+Tabu+SA (janela fixa)",
    "aleatorio_adaptativa": "Aleatório (mesmo orçamento)",
    "aleatorio_fixa": "Aleatório (janela fixa)",
}
CORES = {
    "hibrido_adaptativa": "#1f77b4",
    "hibrido_fixa": "#17becf",
    "aleatorio_adaptativa": "#d62728",
    "aleatorio_fixa": "#ff9896",
}


def nome(label: str) -> str:
    base = label.replace("_semvizinhos", "")
    suf = " [sem filtro de vizinhos]" if label.endswith("_semvizinhos") else ""
    return NOMES.get(base, base) + suf


def cor(label: str) -> str:
    return CORES.get(label.replace("_semvizinhos", ""), "#7f7f7f")


# ----------------------------------------------------------------------------- leitura
def carregar(raw: Path):
    runs, batches, metricas = [], [], {}
    for pasta in sorted(raw.glob("*/results_GTOC*_k*")):
        label = pasta.parent.name
        if not (pasta / "runs_summary.csv").exists():
            continue
        r = pd.read_csv(pasta / "runs_summary.csv")
        r["label"] = label
        runs.append(r)
        if (pasta / "batch_summary.csv").exists():
            b = pd.read_csv(pasta / "batch_summary.csv")
            b["label"] = label
            batches.append(b)
        for trial in r["trial"]:
            arq = pasta / f"trial_{int(trial)}_metrics.csv"
            if arq.exists():
                m = pd.read_csv(arq)
                if len(m):
                    metricas[(label, str(r["problem"].iloc[0]), int(r["k"].iloc[0]), int(trial))] = m
    if not runs:
        raise SystemExit(f"Nenhum resultado em {raw}/<rotulo>/results_GTOC*_k*/ . "
                         "Rode experiments/run_comparison.sh antes.")
    return pd.concat(runs, ignore_index=True), pd.concat(batches, ignore_index=True), metricas


def carregar_referencia(caminho: Path) -> pd.DataFrame:
    ref = pd.read_csv(caminho)
    ref = ref.sort_values("delta_v_m_s").drop_duplicates(["problem", "mission_id"], keep="first")
    return ref[["problem", "mission_id", "delta_v_m_s", "stage_count"]]


# ----------------------------------------------------------------------------- tabela
def tabela_principal(runs, batches, ref) -> pd.DataFrame:
    linhas = []
    for (prob, k, label), g in runs.groupby(["problem", "k", "label"]):
        viaveis = g[g["feasible"] == 1]
        b = batches[(batches["problem"] == prob) & (batches["k"] == k) & (batches["label"] == label)]
        melhor_ref = float(b["best_delta_v_refined_m_s"].iloc[0]) if len(b) else np.nan
        mesmos = ref[(ref["problem"] == prob) & (ref["stage_count"] == k + 1)]
        base = mesmos if len(mesmos) else ref[ref["problem"] == prob]
        linhas.append({
            "problema": prob, "k": int(k), "metodo": nome(label), "rotulo": label,
            "trials": len(g), "viaveis": len(viaveis),
            "dv_busca_melhor": viaveis["search_delta_v_m_s"].min(),
            "dv_busca_mediana": viaveis["search_delta_v_m_s"].median(),
            "dv_busca_desvio": viaveis["search_delta_v_m_s"].std(ddof=0),
            "dv_refinado_melhor": melhor_ref,
            "avaliacoes_dp_media": g["dp_evaluations"].mean(),
            "tempo_medio_s": g["runtime_seconds"].mean(),
            "ref_mesmo_tamanho": "sim" if len(mesmos) else "não (usa o problema todo)",
            "ref_dv_mediana": base["delta_v_m_s"].median(),
            "razao_refinado_sobre_ref": melhor_ref / base["delta_v_m_s"].median(),
        })
    return pd.DataFrame(linhas).sort_values(["problema", "k", "rotulo"]).reset_index(drop=True)


def para_markdown(df: pd.DataFrame) -> str:
    cols = ["problema", "k", "metodo", "viaveis", "dv_busca_mediana", "dv_refinado_melhor",
            "ref_dv_mediana", "razao_refinado_sobre_ref", "avaliacoes_dp_media", "tempo_medio_s"]
    t = df[cols].copy()
    t["viaveis"] = df["viaveis"].astype(str) + "/" + df["trials"].astype(str)
    for c in ["dv_busca_mediana", "dv_refinado_melhor", "ref_dv_mediana", "avaliacoes_dp_media"]:
        t[c] = t[c].map(lambda v: f"{v:,.0f}")
    t["razao_refinado_sobre_ref"] = t["razao_refinado_sobre_ref"].map(lambda v: f"{v:.1f}x")
    t["tempo_medio_s"] = t["tempo_medio_s"].map(lambda v: f"{v:.1f}")
    cab = ["Problema", "k", "Método", "Viáveis", "ΔV busca (mediana, m/s)", "ΔV refinado (melhor, m/s)",
           "ΔV ref. Zhong (mediana, m/s)", "Razão vs ref.", "Avaliações DP", "Tempo (s)"]
    linhas = ["| " + " | ".join(cab) + " |", "|" + "---|" * len(cab)]
    linhas += ["| " + " | ".join(map(str, r)) + " |" for r in t.values]
    return "\n".join(linhas)


# ----------------------------------------------------------------------------- gráficos
def salvar(caminho: Path) -> None:
    plt.tight_layout()
    plt.savefig(caminho, dpi=160, bbox_inches="tight")
    plt.close()


def grafico_deltav(tab, ref, saida: Path) -> None:
    for prob, g in tab.groupby("problema"):
        ks = sorted(g["k"].unique())
        rotulos = list(dict.fromkeys(g["rotulo"]))
        larg = 0.8 / max(1, len(rotulos))
        fig, ax = plt.subplots(figsize=(1.6 * len(ks) + 5, 4.6))
        for i, rot in enumerate(rotulos):
            sub = g[g["rotulo"] == rot].set_index("k")
            xs = [ks.index(k) + (i - (len(rotulos) - 1) / 2) * larg for k in sub.index]
            ax.bar(xs, sub["dv_refinado_melhor"], larg, label=nome(rot), color=cor(rot))
        primeiro = True
        for j, k in enumerate(ks):
            r = ref[(ref["problem"] == prob) & (ref["stage_count"] == k + 1)]["delta_v_m_s"]
            if len(r):
                ax.hlines(r.median(), j - 0.45, j + 0.45, colors="black", linestyles="--",
                          label="Referência Zhong (DP original)" if primeiro else None)
                primeiro = False
        ax.set_yscale("log")
        ax.set_xticks(range(len(ks)))
        ax.set_xticklabels([f"k={k}" for k in ks])
        ax.set_ylabel("ΔV total (m/s, escala log)")
        ax.set_title(f"{prob}: melhor ΔV refinado por método")
        ax.legend(fontsize=8, loc="upper center", bbox_to_anchor=(0.5, -0.18), ncol=2, frameon=False)
        ax.grid(axis="y", alpha=0.3, which="both")
        salvar(saida / f"01_deltav_{prob}.png")


def grafico_razao(tab, saida: Path) -> None:
    t = tab.copy()
    t["caso"] = t["problema"] + " k=" + t["k"].astype(str)
    casos = list(dict.fromkeys(t["caso"]))
    rotulos = list(dict.fromkeys(t["rotulo"]))
    larg = 0.8 / max(1, len(rotulos))
    fig, ax = plt.subplots(figsize=(1.5 * len(casos) + 5, 4.6))
    for i, rot in enumerate(rotulos):
        sub = t[t["rotulo"] == rot].set_index("caso")
        xs = [casos.index(c) + (i - (len(rotulos) - 1) / 2) * larg for c in sub.index]
        ax.bar(xs, sub["razao_refinado_sobre_ref"], larg, label=nome(rot), color=cor(rot))
    ax.axhline(1.0, color="black", linestyle="--", linewidth=1, label="igual à referência")
    ax.set_yscale("log")
    ax.set_xticks(range(len(casos)))
    ax.set_xticklabels(casos)
    ax.set_ylabel("ΔV meta-heurística / ΔV referência (log)")
    ax.set_title("Distância até a referência (menor é melhor; 1 = igual)")
    ax.legend(fontsize=8, loc="upper center", bbox_to_anchor=(0.5, -0.18), ncol=2, frameon=False)
    ax.grid(axis="y", alpha=0.3, which="both")
    salvar(saida / "02_razao_referencia.png")


def melhor_acumulado(m: pd.DataFrame, grade: np.ndarray) -> np.ndarray:
    x = m["dp_evaluations"].to_numpy(float)
    y = np.minimum.accumulate(m["best_delta_v_m_s"].to_numpy(float))
    idx = np.searchsorted(x, grade, side="right") - 1
    return np.where(idx >= 0, y[np.clip(idx, 0, len(y) - 1)], np.nan)


def grafico_convergencia(metricas: dict, saida: Path) -> None:
    for prob, k in sorted({(p, kk) for (_, p, kk, _) in metricas}):
        fig, ax = plt.subplots(figsize=(7.5, 4.4))
        for label in sorted({l for (l, p, kk, _) in metricas if (p, kk) == (prob, k)}):
            series = [m for (l, p, kk, _), m in metricas.items() if (l, p, kk) == (label, prob, k)]
            # Janela comum: começa quando TODOS os trials já têm dado; depois do fim de um trial,
            # mantém o último valor (o melhor encontrado continua valendo).
            ini = max(m["dp_evaluations"].min() for m in series)
            fim = max(m["dp_evaluations"].max() for m in series)
            grade = np.linspace(ini, fim, 80)
            curvas = np.array([melhor_acumulado(m, grade) for m in series])
            media, desvio = np.nanmean(curvas, axis=0), np.nanstd(curvas, axis=0)
            ax.plot(grade, media, label=nome(label), color=cor(label))
            ax.fill_between(grade, media - desvio, media + desvio, color=cor(label), alpha=0.15)
        ax.set_yscale("log")
        ax.set_xlabel("Avaliações de sequência na DP")
        ax.set_ylabel("Melhor ΔV da busca (m/s, log)")
        ax.set_title(f"Convergência — {prob}, k={k}\n(híbrido: só a fase Tabu/SA aparece; o Beam já gastou ~95% do orçamento antes)", fontsize=9)
        ax.legend(fontsize=8)
        ax.grid(alpha=0.3, which="both")
        salvar(saida / f"03_convergencia_{prob}_k{k}.png")


def grafico_distribuicao(runs: pd.DataFrame, saida: Path) -> None:
    """Boxplot do ΔV da busca por trial: mostra a variabilidade entre execuções."""
    for prob, g in runs[runs["feasible"] == 1].groupby("problem"):
        casos = sorted(g["k"].unique())
        rotulos = list(dict.fromkeys(g["label"]))
        fig, axes = plt.subplots(1, len(casos), figsize=(4.2 * len(casos) + 1, 4.4), squeeze=False)
        for ax, k in zip(axes[0], casos):
            dados = [g[(g["k"] == k) & (g["label"] == r)]["search_delta_v_m_s"].to_numpy() for r in rotulos]
            bp = ax.boxplot(dados, patch_artist=True, showmeans=True)
            for patch, r in zip(bp["boxes"], rotulos):
                patch.set_facecolor(cor(r))
                patch.set_alpha(0.7)
            for i, d in enumerate(dados, start=1):
                ax.scatter(np.full(len(d), i) + np.random.default_rng(0).uniform(-0.08, 0.08, len(d)), d,
                           s=10, color="black", alpha=0.5, zorder=3)
            ax.set_yscale("log")
            ax.set_xticks(range(1, len(rotulos) + 1))
            ax.set_xticklabels(["Híbrido\nadapt." if "hibrido_adaptativa" in r else "Híbrido\nfixa" if "hibrido_fixa" in r
                                else "Aleatório" for r in rotulos], fontsize=8)
            ax.set_title(f"{prob}, k={k}")
            ax.grid(axis="y", alpha=0.3, which="both")
        axes[0][0].set_ylabel("ΔV da busca por trial (m/s, log)")
        fig.suptitle("Variabilidade entre trials (caixa = quartis, ▲ = média, pontos = trials)")
        salvar(saida / f"05_distribuicao_{prob}.png")


def ganho_tabu_sa(runs: pd.DataFrame, metricas: dict) -> pd.DataFrame:
    """Quanto o laço Tabu/SA melhora a solução com que ele começa (a do Beam)."""
    linhas = []
    for (label, prob, k, trial), m in metricas.items():
        if not label.startswith("hibrido") or len(m) < 2:
            continue
        inicio, fim = float(m["best_delta_v_m_s"].iloc[0]), float(m["best_delta_v_m_s"].min())
        linhas.append({"rotulo": label, "problema": prob, "k": k, "trial": trial,
                       "dv_inicio_tabu": inicio, "dv_final": fim, "ganho_pct": 100.0 * (1 - fim / inicio)})
    return pd.DataFrame(linhas)


def grafico_ganho(ganho: pd.DataFrame, saida: Path) -> None:
    if ganho.empty:
        return
    ganho = ganho.copy()
    ganho["caso"] = ganho["problema"] + " k=" + ganho["k"].astype(str)
    casos = list(dict.fromkeys(ganho["caso"]))
    rotulos = list(dict.fromkeys(ganho["rotulo"]))
    larg = 0.8 / max(1, len(rotulos))
    fig, ax = plt.subplots(figsize=(1.8 * len(casos) + 4, 4.2))
    for i, r in enumerate(rotulos):
        sub = ganho[ganho["rotulo"] == r].groupby("caso")["ganho_pct"].agg(["mean", "std"]).reindex(casos)
        xs = np.arange(len(casos)) + (i - (len(rotulos) - 1) / 2) * larg
        ax.bar(xs, sub["mean"], larg, yerr=sub["std"].fillna(0), capsize=3, label=nome(r), color=cor(r))
        for x, v in zip(xs, sub["mean"]):
            ax.text(x, (0 if np.isnan(v) else v) + 0.2, f"{v:.1f}%", ha="center", fontsize=8)
    topo = float(ganho.groupby(["caso", "rotulo"])["ganho_pct"].mean().max())
    ax.set_ylim(0, max(2.0, topo * 1.35))
    ax.set_xticks(range(len(casos)))
    ax.set_xticklabels(casos)
    ax.set_ylabel("Melhora do ΔV da busca (%)")
    ax.set_title("O que o laço Tabu/SA acrescenta à solução inicial do Beam (média ± desvio)")
    ax.legend(fontsize=8, loc="upper center", bbox_to_anchor=(0.5, -0.12), ncol=2, frameon=False)
    ax.grid(axis="y", alpha=0.3)
    salvar(saida / "06_ganho_tabu_sa.png")


def tabela_sa(runs: pd.DataFrame, ganho: pd.DataFrame) -> pd.DataFrame:
    h = runs[runs["label"].str.startswith("hibrido")].copy()
    if h.empty:
        return pd.DataFrame()
    h["pct_vizinhos_viaveis"] = 100.0 * h["feasible_neighbors"] / h["generated_neighbors"].replace(0, np.nan)
    t = h.groupby(["problem", "k", "label"]).agg(
        piores_aceitos=("accepted_worse_moves", "mean"), reaquecimentos=("reheating_events", "mean"),
        T0_m_s=("used_temperature_m_s", "mean"), vizinhos_viaveis_pct=("pct_vizinhos_viaveis", "mean")).reset_index()
    if not ganho.empty:
        g = ganho.groupby(["problema", "k", "rotulo"])["ganho_pct"].mean().reset_index()
        g.columns = ["problem", "k", "label", "ganho_tabu_sa_pct"]
        t = t.merge(g, on=["problem", "k", "label"], how="left")
    t["metodo"] = t["label"].map(nome)
    return t.round(2)


def grafico_etapas(runs: pd.DataFrame, metricas: dict, saida: Path) -> None:
    """Versão simples da convergência: ΔV da busca no fim de cada fase (média entre trials)."""
    casos = sorted({(p, k) for (_, p, k, _) in metricas})
    if not casos:
        return
    fig, axes = plt.subplots(1, len(casos), figsize=(3.6 * len(casos) + 1, 4.6), squeeze=False)
    for ax, (prob, k) in zip(axes[0], casos):
        barras, rotulos, cores = [], [], []
        ale = runs[(runs["problem"] == prob) & (runs["k"] == k) & runs["label"].str.startswith("aleatorio") & (runs["feasible"] == 1)]
        if len(ale):
            barras.append(ale["search_delta_v_m_s"].mean()); rotulos.append("Aleatório\n(final)"); cores.append(cor("aleatorio_adaptativa"))
        for lab, curto in (("hibrido_fixa", "fixa"), ("hibrido_adaptativa", "adapt.")):
            ms = [m for (l, p, kk, _), m in metricas.items() if (l, p, kk) == (lab, prob, k)]
            if not ms:
                continue
            barras.append(np.mean([m["best_delta_v_m_s"].iloc[0] for m in ms])); rotulos.append(f"Híbrido {curto}\napós Beam"); cores.append(cor(lab))
            barras.append(np.mean([m["best_delta_v_m_s"].min() for m in ms])); rotulos.append(f"Híbrido {curto}\napós Tabu/SA"); cores.append(cor(lab))
        bars = ax.bar(range(len(barras)), barras, color=cores)
        for b, v in zip(bars, barras):
            ax.text(b.get_x() + b.get_width() / 2, v * 1.05, f"{v / 1e3:,.0f} mil", ha="center", fontsize=7)
        for i in range(len(barras)):
            if "Tabu/SA" in rotulos[i]:
                bars[i].set_hatch("//")
        ax.set_yscale("log")
        ax.set_xticks(range(len(barras)))
        ax.set_xticklabels(rotulos, fontsize=7, rotation=45, ha="right")
        ax.set_title(f"{prob}, k={k}")
        ax.grid(axis="y", alpha=0.3, which="both")
    axes[0][0].set_ylabel("ΔV da busca (m/s, log; média dos trials)")
    fig.suptitle("Onde o ΔV cai: sorteio × Beam × Tabu/SA (hachurado = depois do Tabu/SA)")
    salvar(saida / "07_etapas_da_busca.png")


def ancora(arquivo: Path, saida: Path):
    if not arquivo.exists():
        return None
    a = pd.read_csv(arquivo)
    resumo = a.groupby(["config", "grid_points"], sort=False)["delta_v_m_s"].min().reset_index()
    resumo.columns = ["configuracao", "pontos_de_tempo", "melhor_dv_m_s"]
    resumo = resumo[np.isfinite(resumo["melhor_dv_m_s"])].reset_index(drop=True)  # descarta "sem solução"
    resumo.to_csv(saida / "tabela_ancora.csv", index=False)
    rot = {"original_dp": "DP original\n(com refinamento)", "original_dp_sem_refino": "DP original\n(sem refinamento)"}
    nomes = [rot.get(c, f"{c.replace('_', ' ')}\n{g} pts") for c, g in zip(resumo["configuracao"], resumo["pontos_de_tempo"])]
    fig, ax = plt.subplots(figsize=(max(7, 0.9 * len(nomes)), 4.8))
    cores = ["#2ca02c" if c.startswith("original") else "#ff7f0e" for c in resumo["configuracao"]]
    ax.bar(range(len(nomes)), resumo["melhor_dv_m_s"], color=cores)
    ax.set_yscale("log")
    ax.set_xticks(range(len(nomes)))
    ax.set_xticklabels(nomes, fontsize=7, rotation=45, ha="right")
    ax.set_ylabel("ΔV da MESMA sequência (m/s, log)")
    ax.set_title("Âncora: sequência de referência GTOC4 sob cada configuração de DP")
    ax.grid(axis="y", alpha=0.3, which="both")
    salvar(saida / "04_ancora.png")
    return resumo


# ----------------------------------------------------------------------------- relatório
def relatorio(tab, anc, saida: Path, sa=None) -> None:
    txt = ["# Resultados: Beam + Busca Tabu + SA × DP de Zhong Zhang\n", "## Tabela principal\n",
           para_markdown(tab), ""]
    txt.append("**Como ler:** *ΔV busca* é o custo na DP barata usada durante a busca; *ΔV refinado* é o melhor "
               "lote depois do refinamento final; *Razão vs ref.* divide o ΔV refinado pela mediana da DP de Zhong "
               "para trajetórias do mesmo tamanho. As sequências **não são as mesmas**: a razão mede o quão longe "
               "a busca ficou da referência, não uma comparação direta entre missões equivalentes.\n")
    hib, ale = tab[tab["rotulo"].str.startswith("hibrido")], tab[tab["rotulo"].str.startswith("aleatorio")]
    if len(hib) and len(ale):
        m = hib.merge(ale, on=["problema", "k"], suffixes=("_h", "_a"))
        if len(m):
            txt.append("## O híbrido ganha do sorteio?\n")
            for _, r in m.iterrows():
                f = r["dv_refinado_melhor_a"] / r["dv_refinado_melhor_h"]
                txt.append(f"- {r['problema']} k={r['k']}: {r['metodo_h']} é {f:.1f}x melhor que {r['metodo_a']} "
                           f"({r['dv_refinado_melhor_h']:,.0f} vs {r['dv_refinado_melhor_a']:,.0f} m/s; "
                           f"~{r['avaliacoes_dp_media_h']:,.0f} vs ~{r['avaliacoes_dp_media_a']:,.0f} avaliações da DP).")
            txt.append("")
    if sa is not None and len(sa):
        txt += ["## Diagnóstico do Tabu/SA\n",
                "| Problema | k | Método | Ganho do Tabu/SA (%) | Piores aceitos | Reaquecimentos | T0 (m/s) | Vizinhos viáveis (%) |",
                "|---|---|---|---|---|---|---|---|"]
        for _, r in sa.iterrows():
            txt.append(f"| {r['problem']} | {r['k']} | {r['metodo']} | {r.get('ganho_tabu_sa_pct', float('nan')):.1f} | "
                       f"{r['piores_aceitos']:.1f} | {r['reaquecimentos']:.1f} | {r['T0_m_s']:,.0f} | {r['vizinhos_viaveis_pct']:.0f} |")
        txt.append("\n*Ganho do Tabu/SA* = quanto o melhor ΔV da busca cai desde a 1ª iteração (solução do Beam) até o fim. "
                   "Valores baixos mostram que quem faz o trabalho é o Beam.\n")
    if anc is not None:
        txt += ["## Âncora da DP\n", "A mesma sequência de referência (GTOC4, 50 etapas) em cada configuração:\n",
                "| Configuração | Pontos de tempo | Melhor ΔV (m/s) |", "|---|---|---|"]
        txt += [f"| {r['configuracao']} | {r['pontos_de_tempo']} | {r['melhor_dv_m_s']:,.0f} |" for _, r in anc.iterrows()]
        txt.append("\nSe a DP de busca dá ΔV muito maior que a DP original para a mesma sequência, a diferença "
                   "vem da avaliação (janela de tempo e grade), não da meta-heurística.\n")
    txt.append("## Arquivos\n- `tabela_principal.csv`, `tabela_ancora.csv`\n- `01_deltav_*.png`, "
               "`02_razao_referencia.png`, `03_convergencia_*.png`, `04_ancora.png`, `05_distribuicao_*.png`, `06_ganho_tabu_sa.png`, `07_etapas_da_busca.png`\n- `tabela_diagnostico_sa.csv`\n")
    (saida / "RELATORIO.md").write_text("\n".join(txt), encoding="utf-8")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--raw", default="results/raw")
    ap.add_argument("--reference", default="benchmarks/zhong_zh15_reference_dp.csv")
    ap.add_argument("--out", default="results/analysis")
    args = ap.parse_args()
    raw, saida = Path(args.raw), Path(args.out)
    saida.mkdir(parents=True, exist_ok=True)
    for velho in list(saida.glob("*")):     # não mistura com saídas de versões antigas
        if velho.is_file():
            velho.unlink()
        elif velho.name == "graficos":
            for f in velho.glob("*"):
                f.unlink()
            velho.rmdir()

    runs, batches, metricas = carregar(raw)
    ref = carregar_referencia(Path(args.reference))
    tab = tabela_principal(runs, batches, ref)
    tab.to_csv(saida / "tabela_principal.csv", index=False)
    (saida / "tabela_principal.md").write_text(para_markdown(tab), encoding="utf-8")
    grafico_deltav(tab, ref, saida)
    grafico_razao(tab, saida)
    grafico_convergencia(metricas, saida)
    grafico_distribuicao(runs, saida)
    grafico_etapas(runs, metricas, saida)
    ganho = ganho_tabu_sa(runs, metricas)
    grafico_ganho(ganho, saida)
    sa = tabela_sa(runs, ganho)
    if not sa.empty:
        sa.to_csv(saida / "tabela_diagnostico_sa.csv", index=False)
    anc = ancora(raw / "anchor_reference_sequence.csv", saida)
    relatorio(tab, anc, saida, sa)
    print(f"Pronto. Veja {saida}/RELATORIO.md")


if __name__ == "__main__":
    main()
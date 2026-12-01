"""
Matriz de correlação das 21 features + alvo (NEWS2 >= 5 em 6h).

Usa o MESMO conjunto de treino do main.py (splitByPatient, random_state=42),
não treina nenhum modelo. Gera em ./resultados/:
  - correlacao_spearman.csv      matriz completa (features + alvo)
  - correlacao_com_alvo.csv      correlação de cada feature com o alvo
  - matriz_correlacao.png        heatmap (requer matplotlib)

Executar:  python correlacao.py
"""
import os

import numpy as np
import pandas as pd

from preProcessingData.preProcessingData import PreProcessing

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "resultados")
os.makedirs(OUT_DIR, exist_ok=True)

TARGET = "alvo_news2_6h"

data = PreProcessing()
X_train, X_val, X_test, y_train, y_val, y_test = data.splitByPatient()

df = X_train.copy()
df[TARGET] = np.asarray(y_train)

# Spearman: robusto a não-linearidades monotônicas e outliers dos sinais vitais.
# NaN (ex.: lag/delta no início da internação) são tratados par a par.
spearman = df.corr(method="spearman")
spearman.to_csv(os.path.join(OUT_DIR, "correlacao_spearman.csv"), float_format="%.4f")

# Correlação de cada feature com o alvo binário:
#   pearson  = correlação ponto-bisserial
#   spearman = correlação de postos
alvo = pd.DataFrame({
    "spearman": spearman[TARGET].drop(TARGET),
    "pearson_pb": df.corr(method="pearson")[TARGET].drop(TARGET),
    "faltantes_%": df.drop(columns=TARGET).isna().mean() * 100,
})
alvo["abs_spearman"] = alvo["spearman"].abs()
alvo = alvo.sort_values("abs_spearman", ascending=False).drop(columns="abs_spearman")
alvo.to_csv(os.path.join(OUT_DIR, "correlacao_com_alvo.csv"), float_format="%.4f")

pd.set_option("display.width", 200)
print(f"\nLinhas usadas (treino): {len(df)}")
print("\n=== Correlação de cada feature com o alvo (ordenado por |spearman|) ===")
print(alvo.round(4).to_string())

# Pares de features muito correlacionados entre si (redundância)
feats = spearman.drop(index=TARGET, columns=TARGET)
mask = np.triu(np.ones(feats.shape, dtype=bool), k=1)
pares = (feats.where(mask).stack().rename("spearman").reset_index()
         .rename(columns={"level_0": "feature_a", "level_1": "feature_b"}))
pares = pares[pares["spearman"].abs() >= 0.7].sort_values("spearman", key=np.abs, ascending=False)
print("\n=== Pares de features com |spearman| >= 0.7 ===")
print(pares.round(4).to_string(index=False) if len(pares) else "(nenhum)")

# Heatmap
try:
    import matplotlib.pyplot as plt
    from matplotlib.colors import LinearSegmentedColormap
except ImportError:
    print("\n(matplotlib não instalado: rode 'pip install matplotlib' para gerar o heatmap)")
else:
    # divergente: azul (negativo) <-> cinza neutro (0) <-> vermelho (positivo)
    cmap = LinearSegmentedColormap.from_list("div", ["#257de0", "#efefef", "#ec4647"])
    labels = list(spearman.columns)
    n = len(labels)
    fig, ax = plt.subplots(figsize=(13, 11))
    im = ax.imshow(spearman.values, cmap=cmap, vmin=-1, vmax=1)
    ax.set_xticks(range(n), labels, rotation=60, ha="right", fontsize=8)
    ax.set_yticks(range(n), labels, fontsize=8)
    for i in range(n):
        for j in range(n):
            v = spearman.values[i, j]
            ax.text(j, i, f"{v:.2f}", ha="center", va="center", fontsize=6,
                    color="white" if abs(v) > 0.6 else "#1a1a1a")
    # destaca a linha/coluna do alvo
    for k in (n - 1,):
        ax.axhline(k - 0.5, color="#1a1a1a", lw=1)
        ax.axvline(k - 0.5, color="#1a1a1a", lw=1)
    ax.set_title("Correlação de Spearman — features do XGBoost e alvo (NEWS2 ≥ 5 em 6h), conjunto de treino",
                 fontsize=11, loc="left")
    for s in ax.spines.values():
        s.set_visible(False)
    fig.colorbar(im, ax=ax, fraction=0.035, pad=0.02, label="ρ de Spearman")
    fig.tight_layout()
    path = os.path.join(OUT_DIR, "matriz_correlacao.png")
    fig.savefig(path, dpi=200)
    print(f"\nHeatmap salvo em: {path}")

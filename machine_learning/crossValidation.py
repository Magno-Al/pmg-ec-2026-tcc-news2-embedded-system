"""
Validação cruzada por paciente (StratifiedGroupKFold, 5 folds) dos três modelos
e geração de uma tabela LaTeX para cada um.

Saída: imprime as tabelas e salva em ./resultados/validacao_cruzada.tex

Executar:  python crossValidation.py            (os três modelos)
           python crossValidation.py xgboost    (só o XGBoost; aceita random_forest, svm)
"""
import os
import sys

import numpy as np

from preProcessingData.preProcessingData import PreProcessing
from machineLearningModels.XgBoost import TrainModel as XgBoost
from machineLearningModels.RandomForest import TrainModel as RandomForest
from machineLearningModels.SVM import TrainModel as SVM

N_SPLITS = 5
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "resultados")
os.makedirs(OUT_DIR, exist_ok=True)


def fmt(v, casas=4):
    """Número com vírgula decimal (padrão pt-BR)."""
    return f"{v:.{casas}f}".replace(".", ",")


def latex_table(nome, label, auprc, auroc, n_pacientes, prevalencia):
    linhas = "\n".join(
        f"{i} & {fmt(ap)} & {fmt(roc)} \\\\" for i, (ap, roc) in enumerate(zip(auprc, auroc), start=1)
    )
    media_ap = f"{fmt(np.mean(auprc))} $\\pm$ {fmt(np.std(auprc))}"
    media_roc = f"{fmt(np.mean(auroc))} $\\pm$ {fmt(np.std(auroc))}"
    n_pac = f"{n_pacientes:,}".replace(",", ".")
    return rf"""\begin{{table}}[htbp]
\centering
\caption{{Validação cruzada por paciente ({N_SPLITS} \textit{{folds}}) -- {nome}}}
\label{{tab:cv_{label}}}
\begin{{tabular}}{{ccc}}
\toprule
\textbf{{\textit{{Fold}}}} & \textbf{{AUPRC}} & \textbf{{AUROC}} \\
\midrule
{linhas}
\midrule
\textbf{{Média $\pm$ DP}} & \textbf{{{media_ap}}} & \textbf{{{media_roc}}} \\
\bottomrule
\end{{tabular}}

\vspace{{2pt}}
\begin{{minipage}}{{0.8\linewidth}}
\footnotesize
\textit{{StratifiedGroupKFold}} agrupado por paciente ({n_pac} pacientes; nenhum paciente aparece
em mais de um \textit{{fold}}). Prevalência do alvo: {fmt(prevalencia * 100, 2)}\% (AUPRC de um classificador aleatório).
\end{{minipage}}
\end{{table}}
"""


data = PreProcessing()
X_train, X_val, X_test, y_train, y_val, y_test = data.splitByPatient()
X, y, groups = data.getTrainingMatrix()
n_pacientes = groups.nunique()
prevalencia = float(np.mean(y))

modelos = [
    ("XGBoost", "xgboost", XgBoost),
    ("Random Forest", "random_forest", RandomForest),
    ("SVM", "svm", SVM),
]
# opcional: rodar só alguns modelos, ex.: python crossValidation.py xgboost
if len(sys.argv) > 1:
    escolhidos = {a.lower() for a in sys.argv[1:]}
    modelos = [m for m in modelos if m[1] in escolhidos]

tabelas = []
for nome, label, Modelo in modelos:
    print(f"\n##### {nome} #####")
    trainer = Modelo(X_train, X_val, X_test, y_train, y_val, y_test)
    auprc, auroc = trainer.cross_validate_by_patient(X, y, groups, n_splits=N_SPLITS)
    tabelas.append(latex_table(nome, label, auprc, auroc, n_pacientes, prevalencia))

tex = "% Requer \\usepackage{booktabs}\n\n" + "\n".join(tabelas)
path = os.path.join(OUT_DIR, "validacao_cruzada.tex")
with open(path, "w", encoding="utf-8") as f:
    f.write(tex)

print("\n\n" + tex)
print(f"Tabelas salvas em: {path}")

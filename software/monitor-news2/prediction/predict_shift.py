"""Uma execução da predição para o monitor-news2: lê as horas do plantão, roda o preditor do
machine_learning (edge/news2Predictor.py, sem alterações) e encerra.

Entrada (stdin, JSON): {"horas": [{"Resp": 18, "O2Sat": 96, "SBP": null, "HR": 88,
"Temp": 37.2, "FiO2": 0.21}, ...]}, em ordem, uma leitura por hora do plantão, com null para o
sinal vital não medido na hora.

Saída (stdout, JSON): o dicionário do News2Predictor.predict para a última hora
(probabilidade, alerta, limiar, news2_atual, horizonte_horas), ou {"probabilidade": null,
"faltando": [...]} enquanto não há t e t-1 completas. Erro: mensagem no stderr e código 1.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "edge"))

from news2Predictor import StreamingNews2Predictor, VITALS  # noqa: E402


def never_measured(hours, ranges):
    """Sinais vitais sem nenhuma leitura plausível no plantão (FiO2 ausente é ar ambiente)."""
    missing = []
    for name in VITALS:
        if name == "FiO2":
            continue
        low, high = ranges[name]
        if not any(hour.get(name) is not None and low <= hour[name] <= high for hour in hours):
            missing.append(name)
    return missing


def main():
    hours = json.load(sys.stdin)["horas"]
    predictor = StreamingNews2Predictor()
    result = None
    for hour in hours:
        result = predictor.update(hour)
    if result is None:
        result = {"probabilidade": None, "faltando": never_measured(hours, predictor.ranges)}
    json.dump(result, sys.stdout)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print(f"{type(error).__name__}: {error}", file=sys.stderr)
        sys.exit(1)

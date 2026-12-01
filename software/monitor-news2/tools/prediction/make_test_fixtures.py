"""Valores de referência dos testes da predição (tests/data), calculados pelo próprio XGBoost.

Uso, a partir de software/monitor-news2, com o news2Predictor.py do machine_learning ao lado:
    PYTHONPATH=../../machine_learning/edge python tools/prediction/make_test_fixtures.py
Precisa de numpy e da mesma versão do xgboost do treino (model/metadata.json).
"""
import csv
import random
import sys
from pathlib import Path

from news2Predictor import News2Predictor, StreamingNews2Predictor, VITALS

APP_DIR = Path(__file__).resolve().parents[2]
MODEL_DIR = APP_DIR / "model"
OUTPUT_DIR = Path(sys.argv[1]) if len(sys.argv) > 1 else APP_DIR / "tests" / "data"

random.seed(2026)
predictor = News2Predictor(MODEL_DIR)
ranges = predictor.ranges


def random_reading():
    reading = {}
    for name in VITALS:
        low, high = ranges[name]
        if name == "FiO2":
            reading[name] = 0.21 if random.random() < 0.7 else round(random.uniform(0.24, 0.6), 2)
        elif name == "Temp":
            reading[name] = round(random.uniform(34.0, 40.5), 1)
        else:
            centre = {"Resp": 18, "O2Sat": 95, "SBP": 120, "HR": 85}[name]
            spread = {"Resp": 7, "O2Sat": 4, "SBP": 25, "HR": 22}[name]
            reading[name] = float(round(min(high, max(low, random.gauss(centre, spread)))))
    return reading


with open(OUTPUT_DIR / "xgb_parity.csv", "w", newline="") as file:
    writer = csv.writer(file)
    writer.writerow(predictor.feature_names + ["probability"])
    for _ in range(1000):
        x, _ = predictor.buildFeatures(random_reading(), random_reading())
        probability = float(predictor.booster.inplace_predict(x)[0])
        writer.writerow([f"{float(v):.9g}" for v in x[0]] + [f"{probability:.9g}"])

stream = StreamingNews2Predictor(MODEL_DIR)
with open(OUTPUT_DIR / "hourly_stream.csv", "w", newline="") as file:
    writer = csv.writer(file)
    writer.writerow(list(VITALS) + ["probability"])
    for hour in range(60):
        reading = random_reading()
        for name in VITALS:
            if random.random() < (0.5 if name in ("SBP", "FiO2") else 0.12):
                reading[name] = None
        if hour in (20, 21):
            reading["HR"] = 400.0
        result = stream.update(reading)
        writer.writerow(
            ["" if reading[name] is None else f"{reading[name]:.9g}" for name in VITALS]
            + ["" if result is None else f"{result['probabilidade']:.9g}"]
        )

# Dados dos testes da predição

Valores de referência calculados pelo próprio XGBoost 3.3.0 (a versão do treino) e pelo
`news2Predictor.py` do `machine_learning`, sobre leituras sintéticas (nenhum dado de paciente):

| Arquivo | Conteúdo | Teste |
|---|---|---|
| `xgb_parity.csv` | 1000 vetores de features e a probabilidade do modelo para cada um | `tst_xgboostpredictor` |
| `hourly_stream.csv` | 60 horas de sinais vitais, com valores ausentes e FC implausível, e a probabilidade do `StreamingNews2Predictor` (vazia sem t e t-1) | `tst_predictionfeaturebuilder` |

Para gerar de novo (por exemplo, depois de trocar o modelo em `model/`), a partir de
`software/monitor-news2`, com Python 3.11 ou mais novo:

```sh
pip install xgboost==3.3.0 numpy
PYTHONPATH=../../machine_learning/edge python tools/prediction/make_test_fixtures.py
```

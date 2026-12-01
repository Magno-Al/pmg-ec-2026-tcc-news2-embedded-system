# Modelo de predição

Cópia do XGBoost exportado pelo `machine_learning` (`machine_learning/edge/model/`, commit
`c3fb8c1` da `master`, "exportação do XGBoost e inferência na borda"):

| Arquivo | Conteúdo |
|---|---|
| `xgb_news2.json` | o modelo no formato nativo do XGBoost 3.3.0 (756 árvores, profundidade 4) |
| `metadata.json` | ordem das features, limiar de alerta, faixas plausíveis, horizonte e métricas |

O app embute os dois arquivos no executável (recurso Qt `:/model/`) e faz a inferência em C++
(`src/infra/prediction/XgboostJsonPredictor`), sem Python. Para usar outro modelo sem recompilar,
`MONITOR_NEWS2_MODEL_DIR=<pasta com os dois arquivos>`.

Ao exportar um modelo novo no `machine_learning`, copie os dois arquivos para cá e gere de novo
os valores de referência dos testes (`tests/data/xgb_parity.csv` e `hourly_stream.csv`), que
vêm do próprio XGBoost e do `news2Predictor.py`. `tests/data/README.md` diz como.

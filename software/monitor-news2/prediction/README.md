# Preditor de deterioração

O app roda a predição com o código Python do `machine_learning`, sem tradução: a cada bloco de
5 min fechado, a partir de 1 h de plantão, ele inicia `python3 predict_shift.py`, manda as horas
pelo stdin, lê o resultado no stdout e o processo encerra
(`src/infra/prediction/PythonProcessPredictor`).

| Arquivo | Origem |
|---|---|
| `edge/news2Predictor.py`, `edge/model/`, `edge/requirements.txt` | cópia sem alterações de `machine_learning/edge/` (commit `c3fb8c1` da `master`, Pedro Caillaux) |
| `predict_shift.py` | entrada do app: lê as horas, alimenta o `StreamingNews2Predictor` e imprime o resultado |

Entrada e saída do `predict_shift.py`:

```sh
echo '{"horas": [
  {"Resp": 18, "O2Sat": 96, "SBP": 125, "HR": 88, "Temp": 37.2, "FiO2": 0.21},
  {"Resp": 23, "O2Sat": 93, "SBP": 108, "HR": 104, "Temp": 38.1, "FiO2": 0.21}
]}' | python3 predict_shift.py
# {"probabilidade": 0.8708950281143188, "alerta": true, "limiar": 0.45851194858551025, ...}
```

Uma leitura por hora, em ordem, com `null` para o sinal vital não medido na hora (o
`StreamingNews2Predictor` repete o último valor, como no treino). As horas são corridas: a
última termina no instante da execução, e cada uma vale a mediana dos blocos de 5 min dela. Sem as horas t e t-1
completas, a saída é `{"probabilidade": null, "faltando": [...]}`; em erro, mensagem no stderr e
código 1.

Dependências: Python 3.12 (ou mais novo) com numpy, scipy e xgboost 3.3.0, a versão do treino.
Na imagem do Buildroot elas vêm do pacote `python-prediction-wheels`. Ao exportar um modelo novo
no `machine_learning`, copie de novo a pasta `edge/` para cá.

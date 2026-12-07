# Machine Learning - Predição de deterioração pelo NEWS2

Modelos que preveem se o paciente vai atingir NEWS2 ≥ 5 em alguma das próximas 6 horas, a partir dos sinais vitais da hora atual e da anterior (Resp, O2Sat, SBP, HR, Temp, FiO2), medidos de 1 em 1 hora. São treinados XGBoost, Random Forest e SVM, com divisão de treino, validação e teste por paciente. O XGBoost é o modelo exportado para a Raspberry Pi.

As 21 features usadas (valor atual, valor 1 h atrás e variação na última hora de cada sinal vital e do NEWS2) estão descritas em `features.json`. Além das métricas gerais, a avaliação compara o modelo com o próprio NEWS2 atual, separando os pacientes que já estão em risco (NEWS2 ≥ 5) dos que ainda não estão (NEWS2 < 5). Os resultados estão no [README principal](../README.md#resultados).

## Estrutura

```
machine_learning/
├── main.py                       # pré-processa, treina e avalia os modelos
├── crossValidation.py            # validação cruzada por paciente (5 folds)
├── correlacao.py                 # correlação entre as features e o alvo
├── exportModel.py                # treina o XGBoost final e exporta para edge/model/
├── features.json                 # lista e descrição das features usadas
├── preProcessingData/            # limpeza, cálculo do NEWS2, alvo e features
├── machineLearningModels/
│   ├── XgBoost.py
│   ├── RandomForest.py
│   ├── SVM.py                    # kernel RBF aproximado (Nyström), com 30% do treino
│   ├── evaluation.py             # limiar, matriz de confusão e comparação com o NEWS2 atual
│   ├── results/                  # matrizes de confusão
│   └── FineTuning/               # random search de hiperparâmetros e resultados
├── edge/                         # inferência na Raspberry Pi
│   ├── news2Predictor.py
│   ├── requirements.txt
│   └── model/                    # modelo exportado e metadados (limiar, features, faixas)
├── dataSetDistribution/          # distribuição da base (anterior à correção da temperatura)
└── data/
    ├── raw/                      # dados brutos da PhysioNet (não versionados)
    └── formatedData/main.py      # junta os .psv em patientsData.csv
```

Os números de `dataSetDistribution/` que dependem do NEWS2 foram gerados antes da correção da pontuação de temperatura e ainda precisam ser atualizados.

## Dados

Os dados vêm da base pública [PhysioNet/CinC Challenge 2019](https://physionet.org/content/challenge-2019/1.0.0/) e não estão no repositório: são cerca de 1,8 GB, e o CSV consolidado tem 155 MB, acima do limite do GitHub.

1. Baixe `training_setA` e `training_setB` e coloque em `data/raw/training/`.
2. Com o ambiente da próxima seção instalado, gere o CSV consolidado:

```
python data/formatedData/main.py
```

Isso cria `data/formatedData/patientsData.csv`, que é lido pelo pré-processamento.

## Como rodar

```
python -m venv .venv
.venv\Scripts\activate        # Windows (no Linux: source .venv/bin/activate)
pip install -r requirements.txt
pip install matplotlib        # opcional, para gerar as figuras
python main.py
```

Outros scripts:

```
python crossValidation.py           # os três modelos; para só um: xgboost, random_forest ou svm
python correlacao.py
python exportModel.py
```

`crossValidation.py` e `correlacao.py` salvam as saídas em `resultados/`.

O ajuste de hiperparâmetros (random search) está comentado no fim do `main.py`, e os resultados ficam em `machineLearningModels/FineTuning/results/`.

## Inferência na borda

A pasta `edge/` é independente do resto do projeto e não precisa da base de dados. Basta copiá-la para a Raspberry Pi, com sistema de 64 bits, e instalar o `edge/requirements.txt`.

```python
from news2Predictor import News2Predictor

predictor = News2Predictor()
previous = {"Resp": 18, "O2Sat": 96, "SBP": 125, "HR": 88, "Temp": 37.2, "FiO2": 0.21}
current = {"Resp": 23, "O2Sat": 93, "SBP": 108, "HR": 104, "Temp": 38.1, "FiO2": 0.21}
predictor.predict(current, previous)
```

O retorno traz a probabilidade, o alerta, o limiar, o NEWS2 atual e o horizonte em horas. Para receber uma leitura por hora e tratar sinais ausentes, use `StreamingNews2Predictor`.

As regras do NEWS2 estão em `preProcessingData.py` e em `edge/news2Predictor.py`. Ao mudar uma, mude a outra e rode `exportModel.py`, que verifica se a borda reproduz as probabilidades do modelo treinado.

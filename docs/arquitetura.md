# Arquitetura do app monitor-news2

O app (`software/monitor-news2`) segue a arquitetura limpa em quatro camadas. A dependência
aponta sempre para dentro: `presentation` e `infra` dependem de `application` e `domain`;
`domain` não depende de nenhuma outra. O `domain` declara as interfaces de que precisa
(sensores, modelo, persistência, LED/buzzer) e a `infra` as implementa, o que permite testar
toda a regra de negócio no PC, com implementações falsas, e trocar o hardware sem mexer nos
cálculos.

## Camadas

```mermaid
flowchart LR
    subgraph presentation
        QML["QML (telas)"]
        VM["MonitorController<br/>(view-model)"]
    end
    subgraph application
        SESSION["MonitoringSession"]
        ACQ["PpgAcquisition"]
        UC["VitalSignsMonitor · News2Assessment<br/>ShiftRecord · DeteriorationForecast"]
    end
    subgraph domain
        PPG["PPG: contato, onda de pulso,<br/>estimadores de FC, SpO₂, FR"]
        NEWS["NEWS2 · AlarmPolicy"]
        PRED["HourlyVitals · PredictionFeatureBuilder"]
        PORTS["interfaces: PpgSensor, VitalSignsSource,<br/>AlarmIndicator, DeteriorationPredictor,<br/>ForecastRepository"]
    end
    subgraph infra
        MAX["Max30102 (i2c-dev)"]
        DS["Ds18b20Thermometer (1-Wire)"]
        XGB["XgboostJsonPredictor"]
        SQL["SqliteForecastRepository"]
        LED["ConsoleAlarmIndicator"]
    end
    QML --> VM --> SESSION --> UC --> NEWS
    UC --> PRED
    ACQ --> PPG
    UC --> PORTS
    ACQ --> PORTS
    MAX -. implementa .-> PORTS
    DS -. implementa .-> PORTS
    XGB -. implementa .-> PORTS
    SQL -. implementa .-> PORTS
    LED -. implementa .-> PORTS
```

| Camada | O que tem | Regra |
|---|---|---|
| `domain` | cálculos e regras: PPG, NEWS2, alarme, features do modelo; interfaces | só C++ e Qt Core, sem I/O |
| `application` | casos de uso: aquisição, avaliação do NEWS2, plantão, predição, sessão | usa o `domain`; fala com o mundo só pelas interfaces |
| `infra` | sensores, modelo, SQLite, traço, simulação | implementa as interfaces do `domain` |
| `presentation` | QML, view-model, itens de desenho | traduz o estado em texto e tons; não decide regra |

`src/main.cpp` é a raiz de composição: escolhe as implementações (sensor real ou simulado),
carrega o modelo, abre o SQLite e entrega tudo ao `MonitorController`.

## Threads

As threads dizem onde o código roda, não a que camada ele pertence:

```mermaid
flowchart TB
    subgraph T1["thread max30102"]
        A["PpgAcquisition: lê a FIFO a cada 40 ms,<br/>calcula FC, SpO₂, FR e as curvas"]
    end
    subgraph T2["thread ds18b20"]
        B["Ds18b20Thermometer: leitura a cada 10 s<br/>(bloqueia ~750 ms)"]
    end
    subgraph T3["thread principal (Qt)"]
        C["MonitorController + MonitoringSession:<br/>NEWS2, alarmes, plantão, predição, SQLite"]
        D["QML"]
    end
    subgraph T4["thread de render do Qt"]
        E["scene graph"]
    end
    A -- "sinais (fila do Qt)" --> C
    A -- "LiveSignalBuffer (mutex)" --> D
    B -- "sinais (fila do Qt)" --> C
    C --> D --> E
```

- A FIFO do MAX30102 guarda só 320 ms de amostras: a leitura fica longe da thread da tela, que
  pode travar ao carregar uma tela ou tirar uma captura.
- O NEWS2 e a predição custam microssegundos (756 árvores de profundidade 4) e rodam na thread
  principal, sem thread própria.
- As curvas passam da aquisição para a tela pelo `LiveSignalBuffer`, com mutex.

## Fluxo da predição

```mermaid
flowchart LR
    R["leituras: FC, SpO₂, FR (1/s),<br/>temperatura (10 s), PA/O₂ (manual)"]
    H["HourlyVitalsAggregator:<br/>mediana de cada hora do plantão"]
    F["PredictionFeatureBuilder:<br/>forward-fill, faixa plausível,<br/>t e t-1 → 21 features"]
    M["XgboostJsonPredictor:<br/>probabilidade de NEWS2 ≥ 5 em 6 h"]
    S["SqliteForecastRepository:<br/>horas e execuções do plantão"]
    UI["tela e log do plantão"]
    R --> H --> F --> M --> UI
    H --> S
    M --> S
```

O modelo é o XGBoost do `machine_learning` (`edge/model`), copiado para
`software/monitor-news2/model` e embutido no executável. A inferência e a montagem das
features são conferidas contra o próprio XGBoost 3.3.0 e o `news2Predictor.py` nos testes
(`tests/data`).

## Decisões

| Decisão | Motivo |
|---|---|
| Inferência do XGBoost em C++, lendo o JSON exportado | sem Python nem xgboost na imagem do Buildroot (não há pacote); um único código de pré-processamento no equipamento |
| Horas contadas a partir do início do plantão | as linhas do treino (PhysioNet 2019) são horas desde a internação |
| Persistir só o que a predição precisa (início, horas, execuções) | o modelo usa t e t-1: sem isso, um reinício atrasaria a predição em 2 h |
| Regra de NEWS2 do treino só nas features | o modelo aprendeu com ela; a tela segue a tabela oficial |
| FiO₂ 0,28 para "O₂ suplementar" | provisório: o registro manual não informa o fluxo |

## Pendências

- Temperatura na regra de NEWS2 do treino (≤ 35,0 °C vale 1; 35,1–36,0 °C vale 0), diferente
  da tabela oficial: a analisar no retreino.
- FiO₂ real: pedir o fluxo de O₂ ou a FiO₂ no registro manual.
- `AlarmIndicator` real (LED e buzzer por GPIO).
- Gravar o restante do plantão (log, evolução, PA/O₂), hoje só em memória.

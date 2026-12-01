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
        PRED["HourlyVitals · HourlyVitalsAggregator"]
        PORTS["interfaces: PpgSensor, VitalSignsSource,<br/>AlarmIndicator, DeteriorationPredictor,<br/>ForecastRepository"]
    end
    subgraph infra
        MAX["Max30102 (i2c-dev)"]
        DS["Ds18b20Thermometer (1-Wire)"]
        XGB["PythonProcessPredictor<br/>(QProcess → news2Predictor.py)"]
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
| `infra` | sensores, processo do modelo, SQLite, traço, simulação | implementa as interfaces do `domain` |
| `presentation` | QML, view-model, itens de desenho | traduz o estado em texto e tons; não decide regra |

`src/main.cpp` é a raiz de composição: escolhe as implementações (sensor real ou simulado),
aponta o preditor Python, abre o SQLite e entrega tudo ao `MonitorController`.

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
- O NEWS2 custa microssegundos e roda na thread principal. A predição roda num processo Python
  à parte, uma vez por hora; a thread principal só inicia o processo e recebe a resposta pelo
  laço de eventos, sem esperar.
- As curvas passam da aquisição para a tela pelo `LiveSignalBuffer`, com mutex.

## Fluxo da predição

```mermaid
flowchart LR
    R["leituras: FC, SpO₂, FR (1/s),<br/>temperatura (10 s), PA/O₂ (manual)"]
    H["HourlyVitalsAggregator:<br/>mediana de cada hora do plantão"]
    P["PythonProcessPredictor:<br/>python3 predict_shift.py<br/>(horas em JSON pelo stdin)"]
    M["news2Predictor.py do machine_learning:<br/>forward-fill, features, XGBoost"]
    S["SqliteForecastRepository:<br/>horas e execuções do plantão"]
    UI["tela e log do plantão"]
    R --> H --> P --> M
    M -- "JSON pelo stdout" --> P --> UI
    H --> S
    P --> S
```

O app não reimplementa o modelo: roda o preditor do `machine_learning`
(`edge/news2Predictor.py` e `edge/model/`, copiados sem alterações para
`software/monitor-news2/prediction`). Na imagem, numpy, scipy e xgboost 3.3.0 vêm das wheels
oficiais de aarch64 (pacote `python-prediction-wheels` do Buildroot).

## Decisões

| Decisão | Motivo |
|---|---|
| Preditor Python do `machine_learning` chamado por `QProcess`, um processo por hora | o código do modelo é o mesmo do treino, sem tradução; o app só agrega as horas e lê o resultado |
| numpy, scipy e xgboost pelas wheels oficiais de aarch64 | o Buildroot não tem pacote do xgboost, e o scipy exigiria um toolchain com Fortran |
| Horas contadas a partir do início do plantão | as linhas do treino (PhysioNet 2019) são horas desde a internação |
| Persistir só o que a predição precisa (início, horas, execuções) | o modelo usa t e t-1: sem isso, um reinício atrasaria a predição em 2 h |
| NEWS2 da tela pela tabela oficial | o preditor usa a regra do treino internamente; a tela segue o Royal College of Physicians |
| FiO₂ 0,28 para "O₂ suplementar" | provisório: o registro manual não informa o fluxo |

## Pendências

- Temperatura na regra de NEWS2 do treino (≤ 35,0 °C vale 1; 35,1–36,0 °C vale 0), diferente
  da tabela oficial: a analisar no retreino.
- FiO₂ real: pedir o fluxo de O₂ ou a FiO₂ no registro manual.
- `AlarmIndicator` real (LED e buzzer por GPIO).
- Gravar o restante do plantão (log, evolução, PA/O₂), hoje só em memória.

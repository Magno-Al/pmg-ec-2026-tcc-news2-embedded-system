# Monitor NEWS2 — interface de beira de leito

Aplicação Qt 6 (C++ + QML) da tela de 7" (1024 × 600, toque) do monitor do TCC. No PC roda
com dados simulados; no equipamento (imagem Buildroot em `../../buildroot`) lê o MAX30102.
Sensores, modelo preditivo e LED/buzzer estão atrás de interfaces.

## Compilar e rodar

```sh
export PATH=$HOME/Qt/Tools/CMake/bin:$HOME/Qt/Tools/Ninja:$PATH
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
cmake --build build
ctest --test-dir build
./build/monitor-news2                          # janela 1024 × 600
./build/monitor-news2 --deterioration-seconds 5  # FR sobe mais rápido → alarme urgente
./build/monitor-news2 --fullscreen             # como no equipamento
```

`--deterioration-seconds 0` desliga a subida da FR. O LED e o buzzer são escritos no console.

### Com o sensor real (Raspberry Pi)

`-DMONITOR_NEWS2_HARDWARE=ON` troca o mock pela `Max30102VitalSignsSource`, que lê o
MAX30102. O pacote do Buildroot (`buildroot/external/package/monitor-news2`) já liga a opção; no
PC o padrão continua sendo o mock.

O app configura o chip e lê a FIFO pela `/dev/i2c-1` (i2c-dev, em espaço de usuário) a cada
40 ms; o pino INT do sensor não é usado. Nenhum driver do kernel ocupa o endereço 0x57: a imagem
não declara o sensor no device tree e não tem o módulo `max30102`. O chip fica em 400 Hz com
média de 4 na FIFO, ou seja, 100 amostras/s. O app entrega essas amostras sem alteração ao
ppg-pipeline (FC) e a média de cada 4 (25 Hz) ao `PpgProcessor`. As amostras que o
chip descarta com a FIFO cheia são contadas (aviso no log e coluna `amostras_perdidas` do
traço).

A leitura e o cálculo rodam na thread `max30102` (`PpgAcquisition`), separada da thread da
interface; a `Max30102VitalSignsSource` só repassa os sinais para o `MonitorController`. A FIFO
do chip guarda 320 ms de amostras, e travamentos da interface (carga do QML, captura de tela)
não atrasam mais a leitura. Na thread de aquisição, o pior atraso é uma janela da FC do pipeline
(~20 ms na Pi 3). As curvas passam da aquisição para a tela pelo `LiveSignalBuffer`, protegido por
mutex. Se a FIFO transbordar mesmo assim, ela é lida inteira na leitura seguinte
(`Max30102Fifo::availableSampleCount`).

A escolha do i2c-dev está registrada no estudo comparativo i2c-dev × driver IIO do kernel, em
`../bringup/max30102/estudo-comparativo`. O roteiro para validar a leitura a 100 Hz no
equipamento está em `../bringup/max30102/TESTE_I2CDEV_100HZ.md`.

Cada parâmetro vem do método que se saiu melhor na comparação na BIDMC e no sensor real
(`../../comparativo.md`, `../ppg-pipeline/scripts/comparison`):

- **FC**: começa pelo `PpgProcessor` (~5 s) e passa a vir do `../ppg-pipeline` (MSPTD) sobre as
  amostras de 100 Hz do sensor, sem a média de 4, assim que houver 30 s de sinal (~35 s). Na
  BIDMC a FC do pipeline erra 0,57 bpm a 125 Hz contra 1,49 bpm a 25 Hz e 3,21 bpm do
  `PpgProcessor`.
- **SpO₂, FR, contato do dedo e curvas**: `PpgProcessor`, a 25 Hz. Ele erra menos a FR e não
  confunde as ondas de Mayer (~6–7 irpm) com respiração no sensor real.

FC e FR são corrigidas pela taxa real do sensor, medida depois de 20 s de leitura (o oscilador
do MAX30102 fica ~1% abaixo da taxa nominal).

- Sem dedo, as linhas ficam em "AGUARDANDO DEDO", sem alarme.
- Cada contato do dedo começa com **1 min de medição** ("MEDINDO", com a contagem): os cálculos
  enchem as janelas (FC do pipeline em ~35 s, FR em ~40 s) e o DS18B20 chega à temperatura da
  pele. As leituras desse minuto são descartadas (não entram no NEWS2, na tendência nem na
  predição); ao fim dele curvas, FC, SpO₂, FR e temperatura aparecem juntas. Um valor que ainda
  não fechou depois do minuto (FR com perfusão baixa, por exemplo) fica "—". A temperatura,
  depois do primeiro minuto, continua valendo sem o dedo. O dedo saindo zera as medidas do PPG.
- Tirar o dedo depois de ter havido leitura gera o alarme técnico "sem contato".
- SpO₂ sem calibração clínica: curva empírica da Maxim (RD117).
- A temperatura vem do DS18B20 (1-Wire no GPIO 4, pull-up de 4,7 kΩ), lida a cada 10 s numa
  thread própria (`Ds18b20Thermometer`). Com ela o NEWS2 fecha completo; sem o sensor, a
  temperatura fica "—" e o NEWS2 incompleto.

### No equipamento

A imagem sobe o app no boot, em tela cheia (`/etc/init.d/S99monitor-news2`), com a saída em
`/var/log/monitor-news2.log`. Para parar, iniciar de novo ou reiniciar:
`/etc/init.d/S99monitor-news2 stop|start|restart`.

### Depuração no equipamento

- Com o app parado (`/etc/init.d/S99monitor-news2 stop`):
  `MONITOR_NEWS2_TRACE=/tmp/trace.csv /root/monitor-news2 --fullscreen` grava cada amostra de
  25 Hz (bruto, contato e valores das curvas) e cada publicação de FC/SpO₂/FR, com as fontes.
- `kill -USR1 $(pidof monitor-news2)` salva a tela em `/tmp/monitor-news2-<hora>.png`. O eglfs
  desenha direto no vídeo, então não há outro jeito de tirar print.

## Organização

O código segue camadas, com a dependência sempre apontando para dentro:
`presentation` → `application` → `domain` ← `infra`. O `domain` declara as interfaces
(`PpgSensor`, `VitalSignsSource`, `AlarmIndicator`, `DeteriorationPredictor`,
`ForecastRepository`) e a `infra` as implementa; `src/main.cpp` monta as peças. Os diagramas e
as decisões estão em `../../docs/arquitetura.md`.

| Pasta | Conteúdo |
|---|---|
| `src/domain/vital-signs` | `VitalSigns`, `TrendTracker` e a interface `VitalSignsSource` |
| `src/domain/ppg` | PPG: interface `PpgSensor`, contato do dedo, onda de pulso, estimadores de FC, SpO₂ e FR, `PipelineVitalsEstimator` |
| `src/domain/news2` | tabela e níveis de resposta do NEWS2 |
| `src/domain/alarm` | `AlarmPolicy` (silenciamento, LED e buzzer) e a interface `AlarmIndicator` |
| `src/domain/patient` | `PatientSession`: registros do plantão |
| `src/domain/prediction` | blocos de 5 min, horas corridas (`SlidingHours`) e as interfaces `DeteriorationPredictor` e `ForecastRepository` |
| `src/application/acquisition` | `PpgAcquisition`: leitura do sensor e cálculo, na thread própria |
| `src/application/monitoring` | `PpgProcessor` (liga as peças do PPG), curvas da tela, `LiveSignalBuffer` e `VitalSignsMonitor` (estado ao vivo) |
| `src/application/scoring` | `News2Assessment`: snapshot do NEWS2, alarme clínico e silenciamento |
| `src/application/shift` | `ShiftRecord`: plantão, log de eventos e registros manuais |
| `src/application/prediction` | `DeteriorationForecast`: blocos do plantão, execução do modelo a cada 5 min e retomada após reinício |
| `src/application/session` | `MonitoringSession`: liga os casos de uso às leituras, aos comandos e ao relógio |
| `src/application/formatting` | horários e durações em texto |
| `src/infra/max30102` | MAX30102 por i2c-dev (implementa `PpgSensor`) e a fonte real do equipamento |
| `src/infra/ds18b20` | `Ds18b20Thermometer` (1-Wire) |
| `src/infra/prediction` | `PythonProcessPredictor`: roda o preditor Python num processo |
| `src/infra/storage` | `SqliteForecastRepository`: plantão, blocos e execuções da predição em SQLite |
| `src/infra/trace` | traço de depuração da aquisição em CSV |
| `src/infra/simulation` | fonte simulada para o PC e os sinais de partida do leito 14-B |
| `src/infra/alarm` | `ConsoleAlarmIndicator` (LED/buzzer impressos no console) |
| `src/presentation/controllers` | `MonitorController` (view-model exposto ao QML como `Monitor`) e `PressureEntry` |
| `src/presentation/components` | itens C++ de desenho: curva, tendência, hachura, borda |
| `src/presentation/formatting` | números por extenso |
| `qml`, `fonts` | telas e fontes da interface (presentation) |
| `prediction` | o preditor do `machine_learning` (Python) e a entrada `predict_shift.py` |
| `tests` | Qt Test de cada camada |
| `tools` | exportação do `PpgProcessor` para a validação nas bases públicas |

## Plantão

O monitor abre sem plantão: sinais vitais e NEWS2 aparecem ao vivo, mas nada é registrado e
a Evolução fica desabilitada. **Iniciar plantão** (tela Plantão) começa o log de eventos, o
histórico do NEWS2, a evolução e a predição. **Finalizar plantão** (segurar 2 s) apaga tudo do
paciente — inclusive PA/O₂ registrada — para o próximo começar do zero.

## Predição de deterioração

O modelo é o XGBoost do `machine_learning`: probabilidade de o NEWS2 chegar a 5 ou mais em
alguma das próximas 6 h. O app não reimplementa o modelo: roda o próprio preditor Python
(`prediction/edge/news2Predictor.py`, cópia sem alterações) num processo por execução, com
`QProcess` (`PythonProcessPredictor`, ver `prediction/README.md`). O processo não bloqueia a
tela: a resposta chega pelo laço de eventos.

- **Blocos de 5 min:** contados a partir do início do plantão. Cada bloco fecha com a mediana
  de cada sinal vital medido nele (a PA é a registrada no bloco) e vai para o banco. Bloco sem
  nenhuma leitura não é gravado.
- **Horas corridas:** o modelo foi treinado com uma linha por hora (t e t-1). Em cada execução,
  a hora t é a última hora corrida até o bloco que fechou, e t-1 a hora antes dela; o valor de
  cada sinal vital na hora é a mediana das medianas dos seus blocos (`SlidingHours`).
- **Execução:** a cada bloco fechado, a partir de 1 h de plantão, o app manda ao preditor as
  horas completas do plantão que terminam ali; ele faz o forward-fill e monta as features como
  no treino (`StreamingNews2Predictor`). Com 1 h só existe t, e a execução devolve o que falta;
  a primeira probabilidade sai com 2 h (t e t-1), e só depois de a PA ter sido registrada ao
  menos uma vez. Depois disso, uma probabilidade nova a cada 5 min.
- **Alerta:** o do preditor (limiar do `metadata.json`, 0,451, escolhido para revocação de 0,8
  na validação).
- **Persistência:** o início do plantão, os blocos fechados e as execuções ficam em
  `forecast.sqlite` (`/root/.local/share/monitor-news2` no equipamento;
  `MONITOR_NEWS2_DATA_DIR` troca a pasta). Se o equipamento reinicia no meio do plantão, ele é
  retomado e a predição continua do bloco seguinte, sem esperar duas horas novas. Os demais
  registros do plantão (log, evolução, PA/O₂) não são gravados e recomeçam vazios.
- **No PC:** o app usa `prediction/` do código-fonte e o `python3` do sistema, que precisa de
  numpy, scipy e xgboost 3.3.0 (Python 3.12 ou mais novo). Sem eles, cada execução vira
  "Predição falhou" no log. `MONITOR_NEWS2_PYTHON` e `MONITOR_NEWS2_PREDICTION_DIR` trocam o
  interpretador e a pasta.

Pendências da predição:

- **FiO₂:** o registro manual só diz "ar ambiente" ou "O₂ suplementar"; O₂ suplementar entra
  como FiO₂ 0,28 (`DeteriorationForecast::SupplementalOxygenFraction`), valor provisório até o
  registro pedir o fluxo ou a FiO₂.
- **Temperatura no NEWS2 do treino:** a feature `news2` do modelo pontua a temperatura diferente
  da tabela do Royal College of Physicians (≤ 35,0 °C vale 1, e não 3; 35,1–36,0 °C vale 0, e
  não 1). O preditor do `machine_learning` usa a regra do treino; o NEWS2 da tela segue a tabela
  oficial. A correção fica para o retreino.

## Para integrar o restante do hardware

MAX30102, DS18B20 e a predição já estão integrados (ver acima). Falta a implementação real de
`AlarmIndicator` (LED e buzzer por GPIO); o ponto de troca está em `src/main.cpp`.

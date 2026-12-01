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

- Sem dedo, as linhas ficam em "AGUARDANDO DEDO", sem alarme. Com o dedo, a curva de
  pletismografia passa a mostrar o PPG real e a de FR a respiração extraída do PPG.
- Tempo até a primeira leitura com o dedo parado: FC em ~5 s (refinada pelo pipeline em ~35 s),
  SpO₂ em ~10 s e FR em ~30–40 s. Até lá, "—". O dedo saindo zera as medidas.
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
(`VitalSignsSource`, `AlarmIndicator`, `DeteriorationPredictor`) e a `infra` as implementa.

| Pasta | Conteúdo |
|---|---|
| `src/domain/vital-signs` | `VitalSigns`, `TrendTracker` e a interface `VitalSignsSource` |
| `src/domain/ppg` | PPG: interface `PpgSensor`, contato do dedo, onda de pulso, estimadores de FC, SpO₂ e FR, `PipelineVitalsEstimator` |
| `src/domain/news2` | tabela e níveis de resposta do NEWS2 |
| `src/domain/alarm` | `AlarmPolicy` e a interface `AlarmIndicator` (LED/buzzer) |
| `src/domain/patient` | `PatientSession`: registros do plantão |
| `src/domain/prediction` | interface `DeteriorationPredictor` (NEWS2 ≥ 5 em 6 h) |
| `src/application/acquisition` | `PpgAcquisition`: leitura do sensor e cálculo, na thread própria |
| `src/application/monitoring` | `PpgProcessor` (liga as peças do PPG), curvas da tela e `LiveSignalBuffer` |
| `src/infra/max30102` | MAX30102 por i2c-dev (implementa `PpgSensor`) e a fonte real do equipamento |
| `src/infra/trace` | traço de depuração da aquisição em CSV |
| `src/infra/ds18b20` | `Ds18b20Thermometer` (1-Wire) |
| `src/infra/simulation` | fontes simuladas para o PC e os sinais de partida do leito 14-B |
| `src/infra/alarm` | `ConsoleAlarmIndicator` (LED/buzzer impressos no console) |
| `src/presentation/controllers` | `MonitorController` (exposto ao QML como `Monitor`) e `PressureEntry` |
| `src/presentation/components` | itens C++ de desenho: curva, tendência, hachura, borda |
| `src/presentation/formatting` | horários, durações e números por extenso |
| `qml`, `fonts` | telas e fontes da interface (presentation) |
| `tests` | Qt Test do domínio, da aquisição e da infra |

## Plantão

O monitor abre sem plantão: sinais vitais e NEWS2 aparecem ao vivo, mas nada é registrado e
a Evolução fica desabilitada. **Iniciar plantão** (tela Plantão) começa o log de eventos, o
histórico do NEWS2, a evolução e a janela de 6 h da predição. **Finalizar plantão** (segurar
2 s) apaga tudo do paciente — inclusive PA/O₂ registrada — para o próximo começar do zero.

## Para integrar o restante do hardware

MAX30102 e DS18B20 já estão integrados (ver acima). Faltam as implementações reais de
`DeteriorationPredictor` (modelo XGBoost) e `AlarmIndicator` (LED e buzzer por GPIO); os pontos
de troca estão em `src/main.cpp`.

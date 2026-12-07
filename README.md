# Phylax

**Dispositivo de baixo custo para automatização do NEWS2 e predição de deterioração clínica na borda**

Trabalho de Conclusão de Curso em Engenharia de Computação, PUC Minas, 2026.

O Phylax é um protótipo de monitor de beira de leito para enfermarias. Ele mede os sinais vitais continuamente, calcula o escore de alerta precoce **NEWS2** (*National Early Warning Score 2*) e estima a probabilidade de o paciente atingir **NEWS2 ≥ 5 nas próximas 6 horas**. Todo o processamento é feito no próprio dispositivo, uma Raspberry Pi 3B+ com Linux customizado via Buildroot, sem depender de servidores externos.

> **Aviso:** protótipo acadêmico, sem validação clínica. Não deve ser usado para diagnóstico nem para decisões sobre pacientes.

## Como funciona

```mermaid
flowchart LR
    MAX["MAX30102<br/>(PPG)"] --> PROC["Processamento<br/>FC, SpO₂ e FR"]
    DS["DS18B20"] --> TEMP["Temperatura"]
    MAN["Registro manual<br/>PA sistólica e O₂ suplementar"] --> NEWS
    PROC --> NEWS["NEWS2 atual"]
    TEMP --> NEWS
    NEWS --> ML["XGBoost<br/>NEWS2 ≥ 5 em 6 h?"]
    NEWS --> UI["Interface Qt<br/>(display de 7 pol.)"]
    ML --> UI
```

| Parâmetro do NEWS2 | Origem no dispositivo |
|---|---|
| Frequência cardíaca, SpO₂ e frequência respiratória | MAX30102 (fotopletismografia) |
| Temperatura | DS18B20 |
| Pressão arterial sistólica e oxigênio suplementar | Registro manual na interface |
| Nível de consciência | Não contemplado |

## Organização do repositório

| Pasta | Conteúdo | Situação na `master` |
|---|---|---|
| [`machine_learning/`](machine_learning/) | Pré-processamento, treino e avaliação dos modelos, e preditor para a Raspberry Pi | Disponível |
| [`docs/`](docs/) | Fontes LaTeX do artigo e dos slides | Disponível |
| `buildroot/` | Imagem Linux do dispositivo | Em integração |
| `software/` | Aplicação Qt e processamento do PPG | Em integração |
| `firmware/`, `hardware/` | Reservadas | Vazias |

O sistema operacional e o software embarcado estão na branch [`feat/arquitetura-camadas-predicao`](https://github.com/Magno-Al/pmg-ec-2026-tcc-news2-embedded-system/tree/feat/arquitetura-camadas-predicao), ainda não mesclada na `master`.

## Modelo preditivo

**Pergunta:** em algum momento das próximas 6 horas, o paciente atingirá NEWS2 ≥ 5?

É uma classificação binária. O limiar 5 é o ponto de corte do NEWS2 para resposta clínica urgente.

### Dados

Os modelos usam a base pública [PhysioNet/CinC Challenge 2019](https://physionet.org/content/challenge-2019/1.0.0/), com registros horários de 40.336 pacientes de UTI de dois sistemas hospitalares. A base foi criada para predição de sepse, mas o rótulo de sepse **não é usado**: o alvo é calculado a partir do NEWS2 de cada hora.

### Pré-processamento

1. Valores fisiologicamente implausíveis são tratados como ausentes.
2. Os valores ausentes recebem a última medição anterior do mesmo paciente (*forward-fill* causal). A FiO₂ é propagada por até 4 h e, depois disso, assume-se ar ambiente (0,21).
3. O NEWS2 é calculado a cada hora, sem o nível de consciência, que não existe na base. FiO₂ > 0,21 conta como oxigênio suplementar.
4. São mantidas as horas com 1 h de histórico e 6 h de futuro, o que resulta em 1.126.517 exemplos.
5. Os dados são divididos **por paciente** em treino (27.069), validação (3.868) e teste (7.735).

As 21 variáveis de entrada são o valor atual, o valor de 1 h antes e a variação entre os dois, para seis sinais vitais (FR, SpO₂, PA sistólica, FC, temperatura e FiO₂) e para o próprio NEWS2. A descrição de cada uma está em [`features.json`](machine_learning/features.json).

### Resultados

Conjunto de teste com 226.655 registros de 7.735 pacientes e prevalência de 41,41%. O limiar de alarme foi escolhido na validação, para uma sensibilidade de 80%.

| Métrica | XGBoost | Random Forest | SVM |
|---|---|---|---|
| AUROC | **0,8732** | 0,8705 | 0,8698 |
| AUPRC | **0,8447** | 0,8406 | 0,8400 |
| Sensibilidade | 0,8128 | **0,8139** | 0,8134 |
| VPP | **0,7092** | 0,7040 | 0,7031 |
| VPN | **0,8525** | 0,8522 | 0,8517 |
| F1-score | **0,7575** | 0,7550 | 0,7542 |

Na validação cruzada por paciente (5 *folds*), o XGBoost obteve AUROC de 0,8689 ± 0,0011 e AUPRC de 0,8377 ± 0,0015.

Os três modelos têm desempenho muito próximo. O **XGBoost** foi escolhido para o dispositivo por ter o melhor resultado na maioria das métricas. As matrizes de confusão estão em [`machineLearningModels/results/`](machine_learning/machineLearningModels/results/).

### Testar o preditor

O modelo treinado está no repositório, então não é preciso baixar a base para fazer uma predição. Testado com Python 3.12; na Raspberry Pi, é necessário um sistema de 64 bits.

```sh
cd machine_learning/edge
pip install -r requirements.txt
python news2Predictor.py
```

O script roda um exemplo com as leituras da hora atual e da anterior:

```
{'probabilidade': 0.8539..., 'alerta': True, 'limiar': 0.4514..., 'news2_atual': 7, 'horizonte_horas': 6}
```

### Treinar e avaliar

Baixe a base e gere o CSV consolidado conforme o [README de `machine_learning`](machine_learning/README.md#dados). Depois, dentro de `machine_learning/`:

```sh
pip install -r requirements.txt
pip install matplotlib       # opcional, para gerar as figuras

python main.py               # treina e avalia XGBoost, Random Forest e SVM
python crossValidation.py    # validação cruzada por paciente
python correlacao.py         # correlação de Spearman entre as variáveis e o alvo
python exportModel.py        # treina o XGBoost final e exporta para edge/model/
```

## Hardware

| Componente | Função | Conexão |
|---|---|---|
| Raspberry Pi 3B+ | Processamento | |
| MAX30102 | Sinal PPG (vermelho e infravermelho) | I²C (GPIO2 e GPIO3) |
| DS18B20 | Temperatura | 1-Wire (GPIO4, *pull-up* de 4,7 kΩ) |
| Display de 7" com toque | Interface | HDMI e USB |
| Buzzer | Alerta sonoro | GPIO18 |
| Fonte de 5 V e 3 A | Alimentação | Micro-USB |
| Ventiladores e invólucro em PETG | Refrigeração e proteção | |

O custo aproximado do protótipo é de R$ 700,00.

## Software embarcado

Os links desta seção apontam para a branch de integração.

- **Sistema operacional:** imagem gerada com o Buildroot 2025.02, com kernel Linux 6.6 de 64 bits e BusyBox. A aplicação abre em tela cheia ao fim do boot. ([`buildroot/`](https://github.com/Magno-Al/pmg-ec-2026-tcc-news2-embedded-system/tree/feat/arquitetura-camadas-predicao/buildroot))
- **Aplicação:** C++ e Qt 6, organizada em camadas de domínio, aplicação, infraestrutura e apresentação. No PC, roda com sinais simulados. ([`software/monitor-news2/`](https://github.com/Magno-Al/pmg-ec-2026-tcc-news2-embedded-system/tree/feat/arquitetura-camadas-predicao/software/monitor-news2))
- **Processamento do PPG:** biblioteca em C++17, com validação em bases públicas. ([`software/ppg-pipeline/`](https://github.com/Magno-Al/pmg-ec-2026-tcc-news2-embedded-system/tree/feat/arquitetura-camadas-predicao/software/ppg-pipeline))
- **Predição:** a aplicação executa o mesmo preditor Python de `machine_learning/edge`. Depois de preenchida a janela de observação, a probabilidade é atualizada a cada 5 minutos, e o histórico da predição é salvo em SQLite.

O acionamento do buzzer pela aplicação ainda não está implementado no código; por enquanto, os alertas sonoros são apenas registrados no console.

Para gerar a imagem do cartão SD, em um ambiente Linux:

```sh
git clone --recurse-submodules -b feat/arquitetura-camadas-predicao https://github.com/Magno-Al/pmg-ec-2026-tcc-news2-embedded-system.git
cd pmg-ec-2026-tcc-news2-embedded-system/buildroot
make
make flash SD=/dev/sdX       # apaga o cartão: confira o dispositivo antes
```

### Resultados no dispositivo

| Recurso | Phylax | Raspberry Pi OS Lite |
|---|---|---|
| Armazenamento ocupado | 513 MB | 2.016 MB |
| RAM com a aplicação | 134 MB (14%) | 162 MB (17%) |
| CPU com a aplicação | 20% | 23% |

Em uma comparação de 10 minutos com o monitor multiparamétrico Dixtal DX 2020, as médias de FC, SpO₂, FR e temperatura diferiram menos de 1,3%.

## Limitações

- O nível de consciência não entra no escore do dispositivo nem no alvo do modelo.
- A PA sistólica e o uso de oxigênio suplementar dependem de registro manual.
- O modelo foi treinado com dados de UTI, enquanto o dispositivo é voltado a enfermarias.
- O dispositivo ainda não foi validado com pacientes em ambiente hospitalar.

## Autores

- Alberto Magno Machado
- Gabriel Luís Pinto Cecconello
- Paula Cristina Talim Gonçalves
- Pedro Henrique de Rezende Santos Caillaux
- Rafael Vicente de Souza e Paula

Orientador: Felipe Augusto Lara Soares

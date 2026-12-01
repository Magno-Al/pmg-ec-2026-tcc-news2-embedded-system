cmake_minimum_required(VERSION 3.21)

project(MonitorNews2 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ON no Buildroot: lê o MAX30102 (pela /dev/i2c-1, polling) em vez dos dados simulados
option(MONITOR_NEWS2_HARDWARE "Usa os sensores reais em vez dos mocks" OFF)

add_subdirectory(../ppg-pipeline ppg-pipeline)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick Sql Test)

qt_standard_project_setup(REQUIRES 6.5)

add_library(monitor_core STATIC
    src/domain/news2/News2Score.h
    src/domain/news2/News2Score.cpp
    src/domain/vital-signs/VitalSigns.h
    src/domain/patient/PatientSession.h
    src/domain/alarm/AlarmPolicy.h
    src/domain/alarm/AlarmPolicy.cpp
    src/application/formatting/TimeFormat.h
    src/application/formatting/TimeFormat.cpp
    src/presentation/formatting/SpokenNumber.h
    src/presentation/formatting/SpokenNumber.cpp
    src/domain/vital-signs/TrendTracker.h
    src/domain/vital-signs/TrendTracker.cpp
    src/domain/ppg/Biquad.h
    src/domain/ppg/PpgSample.h
    src/domain/ppg/Statistics.h
    src/domain/ppg/FingerContactDetector.h
    src/domain/ppg/FingerContactDetector.cpp
    src/domain/ppg/PulseWaveAnalyzer.h
    src/domain/ppg/PulseWaveAnalyzer.cpp
    src/domain/ppg/HeartRateEstimator.h
    src/domain/ppg/HeartRateEstimator.cpp
    src/domain/ppg/BeatRegularity.h
    src/domain/ppg/BeatRegularity.cpp
    src/domain/ppg/OxygenSaturationEstimator.h
    src/domain/ppg/OxygenSaturationEstimator.cpp
    src/domain/ppg/RespiratoryRateEstimator.h
    src/domain/ppg/RespiratoryRateEstimator.cpp
    src/application/monitoring/PlethysmographyDisplay.h
    src/application/monitoring/PlethysmographyDisplay.cpp
    src/application/monitoring/RespirationDisplay.h
    src/application/monitoring/RespirationDisplay.cpp
    src/application/monitoring/PpgProcessor.h
    src/application/monitoring/PpgProcessor.cpp
    src/domain/ppg/PpgSensor.h
    src/application/acquisition/AcquisitionTrace.h
    src/application/acquisition/PpgAcquisition.h
    src/application/acquisition/PpgAcquisition.cpp
    src/infra/trace/CsvAcquisitionTrace.h
    src/infra/trace/CsvAcquisitionTrace.cpp
    src/application/monitoring/LiveSignalBuffer.h
    src/application/monitoring/LiveSignalBuffer.cpp
    src/domain/ppg/PipelineVitalsEstimator.h
    src/domain/ppg/PipelineVitalsEstimator.cpp
    src/domain/ppg/PpgDecimator.h
    src/domain/ppg/PpgDecimator.cpp
    # lógica da FIFO do MAX30102 sem acesso ao barramento: entra também no PC, para os testes
    src/infra/max30102/Max30102Fifo.h
    src/infra/max30102/Max30102Fifo.cpp
    src/infra/ds18b20/Ds18b20Thermometer.h
    src/infra/ds18b20/Ds18b20Thermometer.cpp
    src/domain/vital-signs/VitalSignsSource.h
    src/domain/alarm/AlarmIndicator.h
    src/domain/prediction/HourlyVitals.h
    src/domain/prediction/VitalsBlockAggregator.h
    src/domain/prediction/VitalsBlockAggregator.cpp
    src/domain/prediction/SlidingHours.h
    src/domain/prediction/SlidingHours.cpp
    src/domain/prediction/DeteriorationPredictor.h
    src/domain/prediction/ForecastRepository.h
    src/application/monitoring/VitalSignsMonitor.h
    src/application/monitoring/VitalSignsMonitor.cpp
    src/application/scoring/News2Assessment.h
    src/application/scoring/News2Assessment.cpp
    src/application/shift/ShiftRecord.h
    src/application/shift/ShiftRecord.cpp
    src/application/prediction/DeteriorationForecast.h
    src/application/prediction/DeteriorationForecast.cpp
    src/application/session/MonitoringSession.h
    src/application/session/MonitoringSession.cpp
    src/infra/prediction/PythonProcessPredictor.h
    src/infra/prediction/PythonProcessPredictor.cpp
    src/infra/storage/SqliteForecastRepository.h
    src/infra/storage/SqliteForecastRepository.cpp
    src/infra/simulation/MockVitalSignsSource.h
    src/infra/simulation/MockVitalSignsSource.cpp
    src/infra/alarm/ConsoleAlarmIndicator.h
    src/infra/alarm/ConsoleAlarmIndicator.cpp
    src/infra/simulation/MockScenario.h
    src/infra/simulation/MockScenario.cpp
)
target_include_directories(monitor_core PUBLIC src)
target_link_libraries(monitor_core PUBLIC Qt6::Core Qt6::Sql ppg_pipeline)

if(MONITOR_NEWS2_HARDWARE)
    target_sources(monitor_core PRIVATE
        src/infra/max30102/Max30102.h
        src/infra/max30102/Max30102.cpp
        src/infra/max30102/Max30102VitalSignsSource.h
        src/infra/max30102/Max30102VitalSignsSource.cpp
    )
    target_compile_definitions(monitor_core PUBLIC MONITOR_NEWS2_HARDWARE)
endif()

qt_add_executable(monitor-news2 src/main.cpp)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(monitor-news2
    URI MonitorNews2
    VERSION 1.0
    SOURCES
        src/presentation/controllers/MonitorController.h
        src/presentation/controllers/MonitorController.cpp
        src/presentation/controllers/PressureEntry.h
        src/presentation/controllers/PressureEntry.cpp
        src/presentation/components/WaveformItem.h
        src/presentation/components/WaveformItem.cpp
        src/presentation/components/TrendPlotItem.h
        src/presentation/components/TrendPlotItem.cpp
        src/presentation/components/HatchItem.h
        src/presentation/components/HatchItem.cpp
        src/presentation/components/FrameItem.h
        src/presentation/components/FrameItem.cpp
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/Box.qml
        qml/ScoreBadge.qml
        qml/TouchButton.qml
        qml/SpeakerIcon.qml
        qml/MuteButton.qml
        qml/ProvenanceMark.qml
        qml/TopBar.qml
        qml/MonitorScreen.qml
        qml/WaveRow.qml
        qml/VitalValuePanel.qml
        qml/PulseOximetryRow.qml
        qml/NoSignalOverlay.qml
        qml/TemperatureTile.qml
        qml/PressureTile.qml
        qml/ScorePanel.qml
        qml/BottomBar.qml
        qml/PredictionHelpModal.qml
        qml/ScoreHistoryChart.qml
        qml/UiText.qml
        qml/ScreenHeader.qml
        qml/RegisterScreen.qml
        qml/TrendsScreen.qml
        qml/HandoffScreen.qml
        qml/HoldButton.qml
    RESOURCES
        fonts/IBMPlexSansCondensed-Regular.ttf
        fonts/IBMPlexSansCondensed-Medium.ttf
        fonts/IBMPlexSansCondensed-SemiBold.ttf
        fonts/IBMPlexSansCondensed-Bold.ttf
        fonts/IBMPlexMono-Regular.ttf
        fonts/IBMPlexMono-Medium.ttf
        fonts/IBMPlexMono-SemiBold.ttf
)

# Pasta do preditor em Python (prediction/): no equipamento o pacote do Buildroot a instala em
# /usr/share/monitor-news2/prediction; no PC o app usa a do código-fonte.
if(MONITOR_NEWS2_HARDWARE)
    set(MONITOR_NEWS2_PREDICTION_DIR "/usr/share/monitor-news2/prediction")
else()
    set(MONITOR_NEWS2_PREDICTION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/prediction")
endif()
target_compile_definitions(monitor-news2 PRIVATE
    MONITOR_NEWS2_PREDICTION_DIR="${MONITOR_NEWS2_PREDICTION_DIR}"
)

target_include_directories(monitor-news2 PRIVATE src/presentation/controllers src/presentation/components)
target_link_libraries(monitor-news2 PRIVATE monitor_core Qt6::Gui Qt6::Quick)

# exporta FC/FR do PpgProcessor no formato do ppg-pipeline, para a validação nas bases públicas
add_executable(ppg-processor-export tools/PpgProcessorExport.cpp)
target_link_libraries(ppg-processor-export PRIVATE monitor_core)

enable_testing()

function(add_monitor_test name)
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE monitor_core Qt6::Test)
    # tests/data e model/ são lidos direto do código-fonte
    target_compile_definitions(${name} PRIVATE
        MONITOR_NEWS2_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_monitor_test(tst_news2score)
add_monitor_test(tst_alarmpolicy)
add_monitor_test(tst_spokennumber)
add_monitor_test(tst_trendtracker)
add_monitor_test(tst_ppgprocessor)
add_monitor_test(tst_pipelinevitalsestimator)
add_monitor_test(tst_ds18b20thermometer)
add_monitor_test(tst_max30102fifo)
add_monitor_test(tst_ppgdecimator)
add_monitor_test(tst_livesignalbuffer)
add_monitor_test(tst_ppgacquisition)
add_monitor_test(tst_ppgestimators)
add_monitor_test(tst_pythonprocesspredictor)
add_monitor_test(tst_deteriorationforecast)
add_monitor_test(tst_sqliteforecastrepository)
add_monitor_test(tst_monitoringsession)
add_monitor_test(tst_slidinghours)
add_monitor_test(tst_vitalsignsmonitor)

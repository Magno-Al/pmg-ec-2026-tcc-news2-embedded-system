import QtQuick
import MonitorNews2

// Cobre a curva sem leitura válida: "AGUARDANDO DEDO" antes do primeiro contato, "MEDINDO" no
// primeiro minuto de cada contato e "SEM SINAL", com a hora da última leitura, sem o dedo.
Rectangle {
    id: overlay

    property string lastReadingText

    visible: !Monitor.vitals.hasFingerContact
    color: Theme.waveBackground

    HatchItem {
        anchors.fill: parent
        lineColor: Theme.offlineHatch
    }

    Row {
        anchors.centerIn: parent
        spacing: 14

        UiText {
            id: noSignal
            text: Monitor.vitals.isWaitingForFinger ? "AGUARDANDO DEDO"
                  : Monitor.vitals.isMeasuring ? "MEDINDO" : "SEM SINAL"
            font.pixelSize: 22
            font.bold: true
        }

        UiText {
            anchors.baseline: noSignal.baseline
            text: Monitor.vitals.isWaitingForFinger ? "posicione o dedo no sensor"
                  : Monitor.vitals.isMeasuring ? Monitor.vitals.measuringText
                  : overlay.lastReadingText
            font.pixelSize: 17
            color: Theme.soft
        }
    }
}

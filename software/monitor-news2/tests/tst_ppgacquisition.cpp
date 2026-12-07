#include "SyntheticPpg.h"
#include "application/acquisition/PpgAcquisition.h"
#include "domain/ppg/PpgSensor.h"

#include <QSignalSpy>
#include <QTest>

namespace
{

// Sensor de 100 Hz que entrega PPG sintético. Cada leitura devolve um bloco de 1 s de sinal,
// para o teste não esperar o tempo real do batimento; failNextRead simula o sensor
// desconectando.
class FakePpgSensor : public PpgSensor
{
public:
    FakePpgSensor()
    {
        signal.sampleRateHz = 100.0;
    }

    QString name() const override { return QStringLiteral("sensor falso"); }
    int sampleRateHz() const override { return 100; }

    bool open() override
    {
        ++openCount;
        m_isOpen = true;
        return true;
    }

    void close() override { m_isOpen = false; }
    bool isOpen() const override { return m_isOpen; }
    QString errorString() const override { return QStringLiteral("falha simulada"); }

    bool readAvailableSamples(std::vector<PpgSample>& samples) override
    {
        if(failNextRead)
        {
            failNextRead = false;
            return false;
        }
        for(int index = 0; index < 100; ++index)
        {
            samples.push_back(isFingerOnSensor ? signal.next() : PpgSample{900, 640});
        }
        return true;
    }

    uint64_t lostSampleCount() const override { return 0; }

    SyntheticPpg signal;
    bool isFingerOnSensor = true;
    bool failNextRead = false;
    int openCount = 0;

private:
    bool m_isOpen = false;
};

}

class PpgAcquisitionTest : public QObject
{
    Q_OBJECT

private slots:
    void test_reportsFingerContactFromTheSensorSamples();
    void test_publishesHeartRateOfTheSensorSignal();
    void test_withoutFingerReportsNoContactAndPublishesNothing();
    void test_reopensTheSensorAfterACommunicationFailure();
    void test_closesTheSensorWhenDestroyed();
};

void PpgAcquisitionTest::test_reportsFingerContactFromTheSensorSamples()
{
    FakePpgSensor sensor;
    PpgAcquisition acquisition(sensor, nullptr);
    QSignalSpy contact(&acquisition, &PpgAcquisition::fingerContactChanged);

    acquisition.start();

    QTRY_VERIFY_WITH_TIMEOUT(
        std::any_of(contact.cbegin(), contact.cend(),
                    [](const QList<QVariant>& arguments) { return arguments[0].toBool(); }),
        2000
    );
}

void PpgAcquisitionTest::test_publishesHeartRateOfTheSensorSignal()
{
    FakePpgSensor sensor;
    sensor.signal.heartRate = 84.0;
    PpgAcquisition acquisition(sensor, nullptr);
    QSignalSpy readings(&acquisition, &PpgAcquisition::pulseOximetryMeasured);

    acquisition.start();

    QTRY_VERIFY_WITH_TIMEOUT(
        !readings.isEmpty() && readings.last()[0].toInt() > 0, 5000
    );
    const int heartRate = readings.last()[0].toInt();
    QVERIFY2(std::abs(heartRate - 84) <= 3, qPrintable(QString::number(heartRate)));
}

void PpgAcquisitionTest::test_withoutFingerReportsNoContactAndPublishesNothing()
{
    FakePpgSensor sensor;
    sensor.isFingerOnSensor = false;
    PpgAcquisition acquisition(sensor, nullptr);
    QSignalSpy contact(&acquisition, &PpgAcquisition::fingerContactChanged);
    QSignalSpy readings(&acquisition, &PpgAcquisition::pulseOximetryMeasured);

    acquisition.start();
    QTest::qWait(1500);

    QCOMPARE(contact.count(), 1);
    QCOMPARE(contact.first()[0].toBool(), false);
    QVERIFY(readings.isEmpty());
}

void PpgAcquisitionTest::test_reopensTheSensorAfterACommunicationFailure()
{
    FakePpgSensor sensor;
    PpgAcquisition acquisition(sensor, nullptr);
    acquisition.start();
    QCOMPARE(sensor.openCount, 1);

    sensor.failNextRead = true;

    QTRY_COMPARE_WITH_TIMEOUT(sensor.openCount, 2, 3000);
    QVERIFY(sensor.isOpen());
}

void PpgAcquisitionTest::test_closesTheSensorWhenDestroyed()
{
    FakePpgSensor sensor;
    {
        PpgAcquisition acquisition(sensor, nullptr);
        acquisition.start();
        QVERIFY(sensor.isOpen());
    }

    QVERIFY(!sensor.isOpen());
}

QTEST_GUILESS_MAIN(PpgAcquisitionTest)
#include "tst_ppgacquisition.moc"
